#include "HtmlToPdfController.h"
#include "HtmlToPdfRenderer.h"
#include "PDFDocument.h"
#include "PDFiumSynchronization.h"

#include <QImage>
#include <QProcess>
#include <QScopeGuard>
#include <QSet>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>

#include <fpdf_text.h>
#include <fpdf_doc.h>
#ifdef Q_OS_WIN
#include <filesystem>
#endif

namespace {
class TestWebsite : public QTcpServer
{
public:
    QSet<QByteArray> paths;
    int rootRequests = 0;

    QString address(const QString &path) const
    {
        return QStringLiteral("http://127.0.0.1:%1").arg(serverPort()) + path;
    }

    TestWebsite()
    {
        connect(this, &QTcpServer::newConnection, this, [this] {
            auto *socket = nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
                if (!socket->canReadLine())
                    return;
                const auto path = socket->readLine().split(' ').value(1);
                socket->readAll();
                paths.insert(path);
                if (path == "/wait")
                    return;
                QByteArray status = "200 OK";
                QByteArray type = "text/html; charset=utf-8";
                QByteArray body;
                if (path == "/") {
                    ++rootRequests;
                    body = "<p id='part'>Root page</p>";
                } else if (path == "/start") {
                    status = "302 Found\r\nLocation: /site/index.html";
                } else if (path == "/site/index.html") {
                    body = "<!doctype html><link rel='stylesheet' href='style.css'>"
                           "<header id='top'>Brand<nav><a href='/'>Home</a><a hidden href='/'>HiddenLink</a></nav></header>"
                           "<nav hidden>HiddenMenu</nav><p id='content'>Static</p><p id='next'>After break</p>"
                           "<article><header>ArticleTitle</header><footer>ArticleOnly</footer></article>"
                           "<footer hidden>HiddenFooter</footer><footer id='contact'>SiteContact</footer>"
                           "<script>setTimeout(()=>{document.getElementById('content').textContent='Dynamic';"
                           "document.getElementById('top').outerHTML="
                           "'<div role=banner>Brand<div role=navigation><a href=/>Home</a></div></div>';"
                           "document.getElementById('contact').outerHTML="
                           "'<div role=contentinfo>SiteContact</div>';},100);</script>";
                } else if (path == "/site/style.css") {
                    type = "text/css";
                    body = "@font-face { font-family: TreTest; src: url('../font.ttf'); }"
                           "body { font-family: TreTest; } #next { page-break-before: always; }"
                           "#top {position:fixed; top:0; width:100%} [role=banner] {position:sticky; top:0}"
                           "@media (max-width:960px) {nav, [role=navigation] {display:none}}"
                           "@media print { header, nav, a, footer, [role=banner], [role=navigation],"
                           " [role=contentinfo] { display: none !important; } }"
                           "@keyframes reveal { from {opacity:0; transform:translateY(15px)}"
                           " to {opacity:1; transform:translateY(0)} }"
                           "#content, img { animation: reveal 1s 5s ease both; }";
                } else if (path == "/font.ttf") {
                    type = "font/ttf";
                    QFile font(QFINDTESTDATA("fixtures/fonts/liberation/LiberationSans-Regular.ttf"));
                    QVERIFY(font.open(QIODevice::ReadOnly));
                    body = font.readAll();
                } else if (path == "/image.svg") {
                    type = "image/svg+xml";
                    body = "<svg xmlns='http://www.w3.org/2000/svg' width='20' height='20'>"
                           "<circle cx='10' cy='10' r='9' fill='red'/></svg>";
                } else if (path == "/continuous") {
                    body = R"(<!doctype html><style>
                        body {margin:0} header,footer {height:50px}
                        header {position:sticky; top:0} main {height:calc(100vh + 4800px); break-before:page}
                        @media (max-width:1350px) {nav {display:none}}
                        @media print {header,footer {display:none !important}}
                        </style>
                        <header>Brand<nav>DesktopMenu</nav></header>
                        <main id="items">StaticList<img loading="lazy" src="/image.svg"></main>
                        <footer>SiteContact</footer>
                        <script>setTimeout(() => {
                            items.style.height='6100px'; items.firstChild.data='UpdatedList';
                        }, 120)</script>)";
                } else if (path == "/lazy") {
                    body = "<!doctype html><p>First</p><div style='height:2850px'></div>"
                           "<img id='photo' width='80' height='80'><p id='caption'>Waiting</p>"
                           "<script>new IntersectionObserver(([e], observer) => { if(e.isIntersecting) {"
                           "photo.src='/image.svg'; caption.textContent='Lazy fruit'; observer.disconnect();"
                           "}}).observe(photo);</script>";
                } else if (path == "/session") {
                    body = "<!doctype html><p id='result'>Waiting</p><script>"
                           "result.textContent=(document.cookie || localStorage.length)?'Shared':'Fresh';"
                           "document.cookie='test=1';localStorage.setItem('test','1');</script>";
                } else if (path == "/news") {
                    body = "<!doctype html><h1>News</h1><p id='summary'>Initial</p>"
                           "<script>summary.textContent='Top stories';</script>";
                    for (int i = 0; i < HtmlPrintJob::maxRequests + 8; ++i)
                        body += "<img width='1' height='1' src='/pixel?" + QByteArray::number(i) + "'>";
                    body += "<footer id='end'>Contact</footer>"
                            "<script>addEventListener('load',()=>setTimeout(async()=>{"
                            "const response=await fetch('/poll');"
                            "if (response.status===403) end.textContent='Contact offline';"
                            "},50))</script>";
                } else if (path.startsWith("/pixel?")) {
                    type = "image/svg+xml";
                    body = "<svg xmlns='http://www.w3.org/2000/svg' width='1' height='1'/>";
                } else if (path == "/loop") {
                    status = "302 Found\r\nLocation: /loop";
                } else if (path == "/file") {
                    status = "302 Found\r\nLocation: file:///index.html";
                } else if (path == "/large") {
                    socket->write("HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nContent-Length: 20000000\r\n\r\n");
                    return;
                } else {
                    status = "404 Not Found";
                    body = "<p>Error page</p>";
                }
                socket->write("HTTP/1.1 " + status + "\r\nContent-Type: " + type
                    + "\r\nContent-Length: " + QByteArray::number(body.size())
                    + "\r\nAccess-Control-Allow-Origin: *\r\nConnection: close\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        });
    }
};

bool writeFile(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

QString pageText(FPDF_DOCUMENT document, int index)
{
    const auto page = FPDF_LoadPage(document, index);
    if (!page)
        return {};
    const auto text = FPDFText_LoadPage(page);
    QString result;
    if (text) {
        for (int i = 0; i < FPDFText_CountChars(text); ++i)
            result += QChar(ushort(FPDFText_GetUnicode(text, i)));
        FPDFText_ClosePage(text);
    }
    FPDF_ClosePage(page);
    return result;
}
} // namespace

class HtmlToPdfTest : public QObject
{
    Q_OBJECT

private slots:
    void continuousWebsite_data()
    {
        QTest::addColumn<bool>("scripts");
        QTest::newRow("static") << false;
        QTest::newRow("dynamic") << true;
    }

    void continuousWebsite()
    {
        QFETCH(bool, scripts);
        PDFDocument document;
        QTemporaryDir dir;
        TestWebsite site;
        QVERIFY(site.listen(QHostAddress::LocalHost));
        HtmlToPdfController controller;
        QSignalSpy completed(&controller, &HtmlToPdfController::completed);
        QSignalSpy failed(&controller, &HtmlToPdfController::failed);
        const auto target = QUrl::fromLocalFile(dir.filePath(QStringLiteral("site.pdf")));
        controller.convertWebsite(site.address(QStringLiteral("/continuous")), target,
                                  HtmlToPdfController::WebPageAuto, true, 50, true, scripts);
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 20000);
        QVERIFY2(failed.isEmpty(), qPrintable(failed.value(0).value(0).toString()));
        QCOMPARE(completed.size(), 1);
        QVERIFY(site.paths.contains("/image.svg"));
        QVERIFY(document.open(target));
        QCOMPARE(document.pageCount(), 1);
        const auto size = document.pageSize(0);
        QVERIFY(qAbs(size.width() - 1080) < 2);
        QVERIFY(qAbs(size.height() - (scripts ? 4650 : 4350)) < 2);
        PDFiumProcessLock lock;
        const auto pdf = PDFiumDocument::open(target.toLocalFile());
        QVERIFY(pdf);
        const auto text = pageText(pdf, 0);
        QVERIFY2(text.contains(QStringLiteral("DesktopMenu")), qPrintable(text));
        QCOMPARE(text.count(QStringLiteral("Brand")), 1);
        QVERIFY(text.contains(scripts ? QStringLiteral("UpdatedList") : QStringLiteral("StaticList")));
        QVERIFY2(text.contains(QStringLiteral("SiteContact")), qPrintable(text));
    }

    void continuousLazyWebsite()
    {
        PDFDocument document;
        QTemporaryDir dir;
        TestWebsite site;
        QVERIFY(site.listen(QHostAddress::LocalHost));
        HtmlToPdfController controller;
        QSignalSpy failed(&controller, &HtmlToPdfController::failed);
        const auto target = QUrl::fromLocalFile(dir.filePath(QStringLiteral("lazy.pdf")));
        controller.convertWebsite(site.address(QStringLiteral("/lazy")), target,
                                  HtmlToPdfController::WebPageAuto, false, 0, true, true);
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 20000);
        QVERIFY2(failed.isEmpty(), qPrintable(failed.value(0).value(0).toString()));
        QVERIFY(site.paths.contains("/image.svg"));
        PDFiumProcessLock lock;
        const auto pdf = PDFiumDocument::open(target.toLocalFile());
        QVERIFY(pdf);
        QCOMPARE(FPDF_GetPageCount(pdf), 1);
        QVERIFY(pageText(pdf, 0).contains(QStringLiteral("Lazy fruit")));
    }

    void continuousLocalPage()
    {
        PDFDocument document;
        QTemporaryDir dir;
        const auto html = dir.filePath(QStringLiteral("wide.html"));
        const auto target = QUrl::fromLocalFile(dir.filePath(QStringLiteral("wide.pdf")));
        QVERIFY(writeFile(html, R"(<!doctype html><style>body { margin:0; width:1700px; height:400px }
            div { float:right }</style><div>RightEdge</div>LocalText
            <script>document.body.innerText = 'SCRIPT'</script>)"));
        HtmlToPdfController controller;
        QSignalSpy failed(&controller, &HtmlToPdfController::failed);
        controller.convert(QUrl::fromLocalFile(html), {}, target, HtmlToPdfController::WebPageAuto,
                           false, 15, false);
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 15000);
        QVERIFY2(failed.isEmpty(), qPrintable(failed.value(0).value(0).toString()));
        QVERIFY(document.open(target));
        QCOMPARE(document.pageCount(), 1);
        const auto size = document.pageSize(0);
        QVERIFY2(qAbs(size.width() - 1275) < 2, qPrintable(QString::number(size.width())));
        QVERIFY2(qAbs(size.height() - 300) < 2, qPrintable(QString::number(size.height())));
        PDFiumProcessLock lock;
        const auto pdf = PDFiumDocument::open(target.toLocalFile());
        QVERIFY(pdf);
        const auto text = pageText(pdf, 0);
        QVERIFY2(text.contains(QStringLiteral("RightEdge")), qPrintable(text));
        QVERIFY(text.contains(QStringLiteral("LocalText")));
        QVERIFY(!text.contains(QStringLiteral("SCRIPT")));
    }

    void continuousPageTooLarge()
    {
        QTemporaryDir dir;
        const auto html = dir.filePath(QStringLiteral("long.html"));
        const auto target = QUrl::fromLocalFile(dir.filePath(QStringLiteral("existing.pdf")));
        QVERIFY(writeFile(target.toLocalFile(), "original"));
        HtmlToPdfController controller;
        QSignalSpy failed(&controller, &HtmlToPdfController::failed);
        QSignalSpy completed(&controller, &HtmlToPdfController::completed);
        for (const auto &css : {"height:20000px", "height:8000px;width:5000px"}) {
            QVERIFY(writeFile(html, QByteArray("<!doctype html><div style='") + css + "'>Too large</div>"));
            controller.convert(QUrl::fromLocalFile(html), {}, target, HtmlToPdfController::WebPageAuto,
                               false, 15, true);
            QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 15000);
            QCOMPARE(failed.size(), 1);
            QCOMPARE(failed.takeFirst().first().toString(), QStringLiteral("HtmlWebPageSizeError"));
            QVERIFY(completed.isEmpty());
        }
        QFile kept(target.toLocalFile());
        QVERIFY(kept.open(QIODevice::ReadOnly));
        QCOMPARE(kept.readAll(), "original");
    }

    void productRows_data()
    {
        QTest::addColumn<int>("leadingHeight");
        QTest::addColumn<int>("firstPageRows");
        QTest::newRow("all fit") << 0 << 3;
        QTest::newRow("partial last row moves") << 300 << 2;
        QTest::newRow("uneven second row moves") << 600 << 1;
        QTest::newRow("whole grid moves") << 900 << 0;
    }

    void productRows()
    {
        QFETCH(int, leadingHeight);
        QFETCH(int, firstPageRows);
        PDFDocument document;
        QTemporaryDir dir;
        const auto html = dir.filePath(QStringLiteral("catalog.html"));
        const auto target = QUrl::fromLocalFile(dir.filePath(QStringLiteral("catalog.pdf")));
        // About 1009 CSS pixels fit between the A4 margins. Each row needs
        // 258 pixels plus its gap, even when the left card is much shorter.
        QByteArray page = R"(<style>
            body {margin:0}
            main {display:grid;grid-template-columns:repeat(2,1fr);gap:20px}
            img {display:block;width:100%;height:194px}
            #short img {height:24px}
            p {margin:0;line-height:32px}
            </style>)";
        page += "<div style='height:" + QByteArray::number(leadingHeight) + "px'></div><main>";
        for (int i = 1; i <= 5; ++i) {
            const auto id = QByteArray::number(i);
            page += i == 3 ? "<article id='short'>" : "<article>";
            page += "<p>Start" + id + "</p>"
                    "<img src=\"data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='40' height='40'%3E"
                    "%3Crect width='40' height='40' fill='red'/%3E%3C/svg%3E\">"
                    "<p>Caption" + id + "</p></article>";
        }
        QVERIFY(writeFile(html, page + "</main>"));
        HtmlToPdfController controller;
        QSignalSpy completed(&controller, &HtmlToPdfController::completed);
        controller.convert(QUrl::fromLocalFile(html), {}, target, 0, false, 15, true);
        QTRY_COMPARE_WITH_TIMEOUT(completed.size(), 1, 15000);
        PDFiumProcessLock lock;
        const auto pdf = PDFiumDocument::open(target.toLocalFile());
        QVERIFY(pdf);
        QCOMPARE(FPDF_GetPageCount(pdf), firstPageRows == 3 ? 1 : 2);
        const auto first = pageText(pdf, 0);
        const auto second = firstPageRows == 3 ? QString() : pageText(pdf, 1);
        for (int i = 1; i <= 5; ++i) {
            for (const auto &label : {QStringLiteral("Start"), QStringLiteral("Caption")}) {
                const auto marker = label + QString::number(i);
                QCOMPARE(first.count(marker), i <= 2 * firstPageRows ? 1 : 0);
                QCOMPARE(second.count(marker), i <= 2 * firstPageRows ? 0 : 1);
            }
        }
    }

    void localPages()
    {
        PDFDocument document;
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto html = dir.filePath(QStringLiteral("Tiếng Việt.html"));
        const auto pdf = dir.filePath(QStringLiteral("report.pdf"));
        QVERIFY(writeFile(html, R"(<html><head>
            <link rel="stylesheet" href="print.css"></head>
            <body><p>Tiếng Việt</p><p id="second">Second page</p>
            <script>document.body.innerText = 'SCRIPT';</script></body></html>)"));
        QVERIFY(writeFile(dir.filePath(QStringLiteral("print.css")),
                          "@media print { #second { page-break-before: always; } }"));
        HtmlToPdfController controller;
        QSignalSpy completed(&controller, &HtmlToPdfController::completed);
        QSignalSpy failed(&controller, &HtmlToPdfController::failed);
        controller.convert(QUrl::fromLocalFile(html), QUrl::fromLocalFile(dir.path()),
                           QUrl::fromLocalFile(pdf), 0, false, 15, true);
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 30000);
        QVERIFY2(failed.isEmpty(), failed.isEmpty() ? "" : qPrintable(failed.first().first().toString()));
        QCOMPARE(completed.size(), 1);
        QVERIFY(document.open(QUrl::fromLocalFile(pdf)));
        QCOMPARE(document.pageCount(), 2);
        QVERIFY(qAbs(document.pageSize(0).width() - 595) < 2);
        QVERIFY(qAbs(document.pageSize(0).height() - 842) < 2);
        PDFiumProcessLock lock;
        const auto output = PDFiumDocument::open(pdf);
        QVERIFY(output);
        const QString first = pageText(output, 0).normalized(QString::NormalizationForm_C);
        QVERIFY2(first.contains(QStringLiteral("Tiếng Việt")), qPrintable(first));
        QVERIFY(pageText(output, 1).contains(QStringLiteral("Second page")));
    }

    void localJavaScript_data()
    {
        QTest::addColumn<bool>("scripts");
        QTest::addColumn<bool>("folder");
        QTest::addColumn<bool>("online");
        QTest::addColumn<int>("paper");
        QTest::newRow("off with assets") << false << true << true << int(HtmlToPdfController::A4);
        QTest::newRow("inline only") << true << false << false << int(HtmlToPdfController::A4);
        QTest::newRow("offline with folder") << true << true << false << int(HtmlToPdfController::WebPageAuto);
        QTest::newRow("online assets only") << true << false << true << int(HtmlToPdfController::WebPageAuto);
        QTest::newRow("all local options") << true << true << true << int(HtmlToPdfController::A4);
    }

    void localJavaScript()
    {
        QFETCH(bool, scripts);
        QFETCH(bool, folder);
        QFETCH(bool, online);
        QFETCH(int, paper);
        PDFDocument document;
        QTemporaryDir dir;
        TestWebsite site;
        QVERIFY(site.listen(QHostAddress::LocalHost));
        const auto html = dir.filePath(QStringLiteral("scripted.html"));
        const auto target = QUrl::fromLocalFile(dir.filePath(QStringLiteral("scripted.pdf")));
        const auto base = site.address({}).toUtf8();
        QVERIFY(QDir(dir.path()).mkdir(QStringLiteral("assets")));
        QVERIFY(writeFile(dir.filePath(QStringLiteral("assets/app.js")),
                          "document.getElementById('local').textContent='FolderScript';"));
        QVERIFY(writeFile(dir.filePath(QStringLiteral("helper.mjs")),
                          "document.getElementById('module').textContent='ModuleScript';"));
        QVERIFY(writeFile(html, "<!doctype html><p id='inline'>Static</p>"
            "<p id='local'>LocalOff</p><p id='module'>ModuleOff</p>"
            "<script>setTimeout(()=>document.getElementById('inline').textContent='InlineScript',120);"
            "fetch('" + base + "/data').catch(()=>{});</script>"
            "<script src='assets/app.js'></script><script type='module' src='helper.mjs'></script>"
            "<script src='" + base + "/remote.js'></script><img src='" + base + "/image.svg'>"));
        HtmlToPdfController controller;
        QSignalSpy failed(&controller, &HtmlToPdfController::failed);
        controller.convert(QUrl::fromLocalFile(html), folder ? QUrl::fromLocalFile(dir.path()) : QUrl(),
                           target, paper, false, 15, true, online, scripts);
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 20000);
        QVERIFY2(failed.isEmpty(), qPrintable(failed.value(0).value(0).toString()));
        QVERIFY(!site.paths.contains("/remote.js"));
        QVERIFY(!site.paths.contains("/data"));
        QCOMPARE(site.paths.contains("/image.svg"), online);
        PDFiumProcessLock lock;
        const auto pdf = PDFiumDocument::open(target.toLocalFile());
        QVERIFY(pdf);
        const auto text = pageText(pdf, 0);
        QVERIFY2(text.contains(scripts ? QStringLiteral("InlineScript") : QStringLiteral("Static")), qPrintable(text));
        QVERIFY2(text.contains(scripts && folder ? QStringLiteral("FolderScript") : QStringLiteral("LocalOff")),
                 qPrintable(text));
        QVERIFY2(text.contains(scripts && folder ? QStringLiteral("ModuleScript") : QStringLiteral("ModuleOff")),
                 qPrintable(text));
    }

    void localAssetsAndPrivacy_data()
    {
        QTest::addColumn<bool>("grant");
        QTest::newRow("embedded only") << false;
        QTest::newRow("local folder") << true;
    }

    void localAssetsAndPrivacy()
    {
        QFETCH(bool, grant);
        PDFDocument document;
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkdir(QStringLiteral("assets")));
        const auto html = dir.filePath(QStringLiteral("source.htm"));
        const auto pdf = dir.filePath(QStringLiteral("landscape.pdf"));
        QImage image(80, 80, QImage::Format_RGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(dir.filePath(QStringLiteral("assets/red.png"))));
        QVERIFY(writeFile(dir.filePath(QStringLiteral("bad.css")), "p { display: none; }"));
        QVERIFY(QFile::link(dir.filePath(QStringLiteral("bad.css")), dir.filePath(QStringLiteral("link.css"))));
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QSignalSpy connections(&server, &QTcpServer::newConnection);
        connect(&server, &QTcpServer::newConnection, this, [&] {
            if (auto *socket = server.nextPendingConnection())
                socket->close();
        });
        const auto content = QByteArrayLiteral(
            "<!doctype html><link rel='stylesheet' href='link.css'>"
            "<style>@keyframes fade { from {opacity:0} to {opacity:1} }"
            "img, aside { animation: fade 1s 5s both; }"
            ".paused { animation-play-state: paused; }"
            ".loop { animation-iteration-count: infinite; }</style>"
            "<body style='margin:0'><img width='80' height='80' src='assets/red.png'>"
            "<aside class='paused'>Paused</aside><aside class='loop'>Loop</aside>"
            "<p>Visible</p><img src='http://127.0.0.1:") + QByteArray::number(server.serverPort())
            + QByteArrayLiteral("/remote.png'>");
        QVERIFY(writeFile(html, content));
        HtmlToPdfController controller;
        QSignalSpy completed(&controller, &HtmlToPdfController::completed);
        controller.convert(QUrl::fromLocalFile(html), grant ? QUrl::fromLocalFile(dir.path()) : QUrl(),
                           QUrl::fromLocalFile(pdf), 1, true, 10, false);
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 15000);
        QCOMPARE(connections.size(), 0);
        QCOMPARE(completed.size(), 1);
        QVERIFY(document.open(QUrl::fromLocalFile(pdf)));
        QCOMPARE(document.pageCount(), 1);
        QVERIFY(qAbs(document.pageSize(0).width() - 792) < 2);
        QVERIFY(qAbs(document.pageSize(0).height() - 612) < 2);
        QImage raster(792, 612, QImage::Format_RGB32);
        raster.fill(Qt::white);
        {
            PDFiumProcessLock lock;
            const auto output = PDFiumDocument::open(pdf);
            QVERIFY(output);
            const auto text = pageText(output, 0);
            QVERIFY(text.contains(QStringLiteral("Visible")));
            QVERIFY(!text.contains(QStringLiteral("Paused")));
            QVERIFY(!text.contains(QStringLiteral("Loop")));
            const auto page = FPDF_LoadPage(output, 0);
            auto bitmap = FPDFBitmap_CreateEx(792, 612, FPDFBitmap_BGRx, raster.bits(), raster.bytesPerLine());
            FPDF_RenderPageBitmap(bitmap, page, 0, 0, 792, 612, 0, 0);
            FPDFBitmap_Destroy(bitmap);
            FPDF_ClosePage(page);
        }
        const auto pixel = raster.pixelColor(50, 50);
        QCOMPARE(pixel.red() > 200 && pixel.green() < 80 && pixel.blue() < 80, grant);
        QCOMPARE(raster.pixelColor(10, 10), QColor(Qt::white));
    }

    void onlineSources_data()
    {
        QTest::addColumn<bool>("local");
        QTest::addColumn<bool>("scripts");
        QTest::newRow("local opt-in") << true << false;
        QTest::newRow("website") << false << false;
        QTest::newRow("dynamic website") << false << true;
    }

    void onlineSources()
    {
        QFETCH(bool, local);
        QFETCH(bool, scripts);
        PDFDocument document;
        QTemporaryDir dir;
        TestWebsite site;
        QVERIFY(site.listen(QHostAddress::LocalHost));
        const auto target = QUrl::fromLocalFile(dir.filePath(QStringLiteral("page.pdf")));
        HtmlToPdfController controller;
        QSignalSpy completed(&controller, &HtmlToPdfController::completed);
        QSignalSpy failed(&controller, &HtmlToPdfController::failed);
        if (local) {
            const auto html = dir.filePath(QStringLiteral("input.html"));
            const auto base = site.address({}).toUtf8();
            QVERIFY(writeFile(html, "<link rel='stylesheet' href='" + base + "/site/style.css'>"
                "<header>Brand<nav>Home</nav></header><p id='content'>Static</p><img src='" + base
                + "/image.svg'><p id='next'>After break</p><footer>SiteContact</footer>"
                "<script>document.body.innerText='Dynamic'</script>"));
            controller.convert(QUrl::fromLocalFile(html), {}, target, 0, false, 12, true, true);
        } else {
            controller.convertWebsite(site.address(QStringLiteral("/start")), target, 0, false, 12, true, scripts);
        }
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 15000);
        QVERIFY2(failed.isEmpty(), failed.isEmpty() ? "" : qPrintable(failed.first().first().toString()));
        QCOMPARE(completed.size(), 1);
        QVERIFY(site.paths.contains("/site/style.css"));
        QVERIFY(site.paths.contains("/font.ttf"));
        QVERIFY(site.paths.contains(local ? "/image.svg" : "/site/index.html"));
        QVERIFY(document.open(target));
        QCOMPARE(document.pageCount(), 2);
        PDFiumProcessLock lock;
        const auto pdf = PDFiumDocument::open(target.toLocalFile());
        QVERIFY(pdf);
        const auto text = pageText(pdf, 0);
        if (!local) {
            const auto page = FPDF_LoadPage(pdf, 0);
            QVERIFY(page);
            FPDF_LINK link = nullptr;
            int position = 0;
            QByteArray uri;
            while (FPDFLink_Enumerate(page, &position, &link)) {
                const auto action = FPDFLink_GetAction(link);
                if (!action || FPDFAction_GetType(action) != PDFACTION_URI) continue;
                const auto length = FPDFAction_GetURIPath(pdf, action, nullptr, 0);
                if (length < 2 || length > 8192) continue;
                uri.resize(length);
                FPDFAction_GetURIPath(pdf, action, uri.data(), length);
                uri.chop(1);
                if (uri == site.address(QStringLiteral("/")).toUtf8()) break;
            }
            FPDF_ClosePage(page);
            QCOMPARE(uri, site.address(QStringLiteral("/")).toUtf8());
        }
        QCOMPARE(text.count(QStringLiteral("Brand")), local ? 0 : 1);
        QCOMPARE(text.count(QStringLiteral("Home")), local ? 0 : 1);
        QVERIFY(!text.contains(QStringLiteral("HiddenMenu")));
        QVERIFY(!text.contains(QStringLiteral("HiddenLink")));
        QVERIFY2(text.contains(scripts ? QStringLiteral("Dynamic") : QStringLiteral("Static")), qPrintable(text));
        const auto last = pageText(pdf, 1);
        QVERIFY(last.contains(QStringLiteral("After break")));
        QVERIFY(!last.contains(QStringLiteral("Brand")));
        QVERIFY(!last.contains(QStringLiteral("Home")));
        QVERIFY(!last.contains(QStringLiteral("ArticleTitle")));
        QCOMPARE(last.count(QStringLiteral("SiteContact")), local ? 0 : 1);
        QVERIFY(!last.contains(QStringLiteral("HiddenFooter")));
        QVERIFY(!last.contains(QStringLiteral("ArticleOnly")));
    }

    void rejectsInvalidWebsiteAndCancels()
    {
        QTemporaryDir dir;
        TestWebsite site;
        QVERIFY(site.listen(QHostAddress::LocalHost));
        HtmlToPdfController controller;
        QSignalSpy failed(&controller, &HtmlToPdfController::failed);
        QSignalSpy completed(&controller, &HtmlToPdfController::completed);
        const auto target = QUrl::fromLocalFile(dir.filePath(QStringLiteral("kept.pdf")));
        QVERIFY(writeFile(target.toLocalFile(), "original"));
        for (const auto &address : {"file:///private/tmp/example.html", "javascript:alert(1)",
                                    "http://user:pass@example.com", "data:text/html,hello", "https://"}) {
            QVERIFY(!controller.validWebsite(QString::fromLatin1(address)));
            controller.convertWebsite(QString::fromLatin1(address), target, 0, false, 10, true, true);
            QVERIFY(!controller.busy());
        }
        QCOMPARE(failed.count(), 5);
        for (const bool scripts : {false, true}) {
            for (const auto &path : {"/missing", "/file", "/loop", "/image.svg", "/large"}) {
                failed.clear();
                controller.convertWebsite(site.address(QString::fromLatin1(path)), target, 0, false, 10, true, scripts);
                QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 5000);
                QCOMPARE(failed.size(), 1);
            }
            failed.clear();
            site.paths.clear();
            controller.convertWebsite(site.address(QStringLiteral("/wait")), target, 0, false, 10, true, scripts);
            QTRY_VERIFY(site.paths.contains("/wait"));
            controller.cancel();
            QVERIFY(!controller.busy());
            QVERIFY(failed.isEmpty());
            QVERIFY(completed.isEmpty());
        }
        QFile kept(target.toLocalFile());
        QVERIFY(kept.open(QIODevice::ReadOnly));
        QCOMPARE(kept.readAll(), "original");
    }

#ifdef Q_OS_WIN
    void busyWebsiteRequestBudget()
    {
        QTemporaryDir dir;
        TestWebsite site;
        QVERIFY(site.listen(QHostAddress::LocalHost));
        const auto target = QUrl::fromLocalFile(dir.filePath(QStringLiteral("news.pdf")));
        HtmlToPdfController controller;
        QSignalSpy completed(&controller, &HtmlToPdfController::completed);
        controller.convertWebsite(site.address(QStringLiteral("/news")), target, 0, false, 15, true, true);
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 30000);
        QCOMPARE(completed.size(), 1);
        QVERIFY(site.paths.contains("/news"));
        QVERIFY(site.paths.contains("/pixel?0"));
        QVERIFY(!site.paths.contains("/poll"));
        QVERIFY(site.paths.size() <= HtmlPrintJob::maxRequests);
        PDFiumProcessLock lock;
        const auto pdf = PDFiumDocument::open(target.toLocalFile());
        QVERIFY(pdf);
        const auto text = pageText(pdf, 0);
        QVERIFY(text.contains(QStringLiteral("Top stories")));
        QVERIFY2(text.contains(QStringLiteral("Contact offline")), qPrintable(text));
    }

    void separateWebsiteSessions()
    {
        QTemporaryDir dir;
        TestWebsite site;
        QVERIFY(site.listen(QHostAddress::LocalHost));
        HtmlToPdfController controller;
        for (int i = 0; i < 2; ++i) {
            QSignalSpy completed(&controller, &HtmlToPdfController::completed);
            const auto target = QUrl::fromLocalFile(dir.filePath(QStringLiteral("session%1.pdf").arg(i)));
            controller.convertWebsite(site.address(QStringLiteral("/session")), target, 0, false, 15, true, true);
            QTRY_COMPARE_WITH_TIMEOUT(completed.size(), 1, 15000);
            PDFiumProcessLock lock;
            const auto pdf = PDFiumDocument::open(target.toLocalFile());
            QVERIFY(pdf);
            QVERIFY(pageText(pdf, 0).contains(QStringLiteral("Fresh")));
        }
    }

    void oversizedGridRow()
    {
        QTemporaryDir dir;
        const auto html = dir.filePath(QStringLiteral("tall.html"));
        const auto target = QUrl::fromLocalFile(dir.filePath(QStringLiteral("tall.pdf")));
        QVERIFY(writeFile(html, R"(<style>
            body { margin:0 } main { display:grid;grid-template-columns:1fr 1fr }
            </style><div style='height:200px'>Heading</div>
            <main><article><img alt=''>First<div style='height:1190px'></div>Last</article>
            <article><img alt=''>Short</article><article><img alt=''>Next</article></main>)"));
        HtmlToPdfController controller;
        QSignalSpy completed(&controller, &HtmlToPdfController::completed);
        controller.convert(QUrl::fromLocalFile(html), {}, target, 0, false, 15, true);
        QTRY_COMPARE_WITH_TIMEOUT(completed.size(), 1, 15000);
        PDFiumProcessLock lock;
        const auto pdf = PDFiumDocument::open(target.toLocalFile());
        QVERIFY(pdf);
        QCOMPARE(FPDF_GetPageCount(pdf), 2);
        QVERIFY(pageText(pdf, 0).contains(QStringLiteral("First")));
        QVERIFY(pageText(pdf, 0).contains(QStringLiteral("Short")));
        QVERIFY(pageText(pdf, 1).contains(QStringLiteral("Last")));
        QVERIFY(pageText(pdf, 1).contains(QStringLiteral("Next")));
    }

    void missingWebViewRuntime()
    {
        QTemporaryDir dir;
        const auto name = "WEBVIEW2_BROWSER_EXECUTABLE_FOLDER";
        const auto previous = qgetenv(name);
        const auto restore = qScopeGuard([&] {
            if (previous.isNull()) qunsetenv(name);
            else qputenv(name, previous);
        });
        QVERIFY(qputenv(name, dir.path().toLocal8Bit()));
        HtmlToPdfController controller;
        QSignalSpy failed(&controller, &HtmlToPdfController::failed);
        const auto target = QUrl::fromLocalFile(dir.filePath(QStringLiteral("missing.pdf")));
        controller.convertWebsite(QStringLiteral("https://example.invalid/"), target, 0, false, 15, true, false);
        QVERIFY(!controller.busy());
        QCOMPARE(failed.size(), 1);
        QCOMPARE(failed.first().first().toString(), QStringLiteral("HtmlWebViewRuntimeRequired"));
        QVERIFY(!QFileInfo::exists(target.toLocalFile()));
    }

    void websiteRootWithFragment()
    {
        QTemporaryDir dir;
        TestWebsite site;
        QVERIFY(site.listen(QHostAddress::LocalHost));
        HtmlToPdfController controller;
        QSignalSpy completed(&controller, &HtmlToPdfController::completed);
        for (const bool scripts : {false, true}) {
            const auto target = QUrl::fromLocalFile(dir.filePath(QStringLiteral("root.pdf")));
            controller.convertWebsite(site.address(QStringLiteral("#part")), target, 0, false, 15, true, scripts);
            QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 15000);
            QCOMPARE(completed.size(), 1);
            QCOMPARE(site.rootRequests, 1);
            PDFiumProcessLock lock;
            const auto pdf = PDFiumDocument::open(target.toLocalFile());
            QVERIFY(pdf);
            QVERIFY(pageText(pdf, 0).contains(QStringLiteral("Root page")));
            completed.clear();
            site.rootRequests = 0;
        }
    }

    void lazyWebsite()
    {
        QTemporaryDir dir;
        TestWebsite site;
        QVERIFY(site.listen(QHostAddress::LocalHost));
        HtmlToPdfController controller;
        QSignalSpy completed(&controller, &HtmlToPdfController::completed);
        const auto target = QUrl::fromLocalFile(dir.filePath(QStringLiteral("lazy.pdf")));
        controller.convertWebsite(site.address(QStringLiteral("/lazy")), target, 2, false, 15, true, true);
        QTRY_COMPARE_WITH_TIMEOUT(completed.size(), 1, 20000);
        QVERIFY(site.paths.contains("/image.svg"));
        PDFiumProcessLock lock;
        const auto pdf = PDFiumDocument::open(target.toLocalFile());
        QVERIFY(pdf);
        QVERIFY(pageText(pdf, FPDF_GetPageCount(pdf) - 1).contains(QStringLiteral("Lazy fruit")));
    }

    void applicationExitDuringLoad()
    {
        const QString target = qEnvironmentVariable("TREPDF_HTML_TEST_SHUTDOWN_TARGET");
        if (!target.isEmpty()) {
            // This child exits via QTEST_MAIN with a live browser and pending request.
            auto *site = new TestWebsite;
            site->setParent(qApp);
            QVERIFY(site->listen(QHostAddress::LocalHost));
            auto *controller = new HtmlToPdfController(qApp);
            controller->convertWebsite(site->address(QStringLiteral("/wait")), QUrl::fromLocalFile(target),
                                       0, false, 15, true, true);
            QTRY_VERIFY_WITH_TIMEOUT(site->paths.contains("/wait"), 15000);
            QVERIFY(controller->busy());
            return;
        }
        QTemporaryDir dir;
        const auto kept = dir.filePath(QStringLiteral("kept.pdf"));
        QVERIFY(writeFile(kept, "existing"));
        QProcess child;
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("TREPDF_HTML_TEST_SHUTDOWN_TARGET"), kept);
        child.setProcessEnvironment(env);
        child.start(QCoreApplication::applicationFilePath(), {QStringLiteral("applicationExitDuringLoad")});
        QVERIFY(child.waitForFinished(30000));
        QCOMPARE(child.exitStatus(), QProcess::NormalExit);
        QVERIFY2(child.exitCode() == 0, child.readAllStandardOutput().constData());
        QFile file(kept);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), "existing");
    }
#endif

    // Optional visual acceptance run. The automated suite uses TestWebsite.
    void websiteSamples()
    {
        const auto address = qEnvironmentVariable("TREPDF_HTML_SAMPLE_URL");
        const QDir output(qEnvironmentVariable("TREPDF_HTML_SAMPLE_DIR"));
        if (address.isEmpty() || !qEnvironmentVariableIsSet("TREPDF_HTML_SAMPLE_DIR"))
            QSKIP("Set the sample URL and an empty output directory to export visual samples.");
        QVERIFY(output.exists());
        HtmlToPdfController controller;
        for (const auto paper : {HtmlToPdfController::A4, HtmlToPdfController::A3, HtmlToPdfController::WebPageAuto}) {
            for (const bool scripts : {false, true}) {
                const QString name = QStringLiteral("%1-js-%2.pdf")
                    .arg(paper == HtmlToPdfController::A4 ? "A4" : paper == HtmlToPdfController::A3 ? "A3" : "Auto",
                         scripts ? "on" : "off");
                const auto file = output.filePath(name);
                QVERIFY(!QFileInfo::exists(file));
                QSignalSpy completed(&controller, &HtmlToPdfController::completed);
                QSignalSpy failed(&controller, &HtmlToPdfController::failed);
                controller.convertWebsite(address, QUrl::fromLocalFile(file), paper, false, 15, true, scripts);
                QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), HtmlPrintJob::timeoutMs + 5000);
                QVERIFY2(failed.isEmpty(), qPrintable(failed.value(0).value(0).toString()));
                QCOMPARE(completed.size(), 1);
            }
        }
    }

    void cancelOnDestruction()
    {
        QTemporaryDir dir;
        TestWebsite site;
        QVERIFY(site.listen(QHostAddress::LocalHost));
        const auto target = QUrl::fromLocalFile(dir.filePath(QStringLiteral("existing.pdf")));
        QVERIFY(writeFile(target.toLocalFile(), "existing"));
        {
            HtmlToPdfController controller;
            controller.convertWebsite(site.address(QStringLiteral("/wait")), target, 0, false, 15, true, true);
            QTRY_VERIFY_WITH_TIMEOUT(site.paths.contains("/wait"), 15000);
        }
        QCoreApplication::processEvents();
        QFile saved(target.toLocalFile());
        QVERIFY(saved.open(QIODevice::ReadOnly));
        QCOMPARE(saved.readAll(), "existing");
    }

    void invalidAndCancelled()
    {
        QTemporaryDir dir;
        const auto input = QUrl::fromLocalFile(dir.filePath(QStringLiteral("cancel.htm")));
        const auto output = QUrl::fromLocalFile(dir.filePath(QStringLiteral("kept.pdf")));
        QVERIFY(writeFile(input.toLocalFile(), "<h1>hello</h1>"));
        QVERIFY(writeFile(output.toLocalFile(), "original"));
        HtmlToPdfController controller;
        QSignalSpy failed(&controller, &HtmlToPdfController::failed);
        QSignalSpy completed(&controller, &HtmlToPdfController::completed);
        controller.convert(input, {}, input, 0, false, 10, false);
        controller.convert(QUrl(QStringLiteral("https://example.com/")), {}, output, 0, false, 10, false);
        controller.convert(input, QUrl::fromLocalFile(QDir::tempPath()), output, 0, false, 10, false);
        const auto alias = QUrl::fromLocalFile(dir.filePath(QStringLiteral("alias.pdf")));
#ifdef Q_OS_WIN
        // QFile::link creates a shell shortcut on Windows, not a filesystem alias.
        std::error_code error;
        std::filesystem::create_hard_link(QFileInfo(input.toLocalFile()).filesystemFilePath(),
                                          QFileInfo(alias.toLocalFile()).filesystemFilePath(), error);
        QVERIFY2(!error, error.message().c_str());
#else
        QVERIFY(QFile::link(input.toLocalFile(), alias.toLocalFile()));
#endif
        controller.convert(input, {}, alias, 0, false, 10, false);
        controller.convert(input, {}, output, 0, false, -1, false);
        QCOMPARE(failed.size(), 5);
        controller.convert(input, {}, output, 1, true, 10, false);
        QVERIFY(controller.busy());
        controller.cancel();
        QVERIFY(!controller.busy());
        QVERIFY(completed.isEmpty());
        QFile file(output.toLocalFile());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), "original");
    }
};

QTEST_MAIN(HtmlToPdfTest)
#include "tst_HtmlToPdf.moc"
