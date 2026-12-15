#include "HtmlToPdfController.h"

#include "HtmlToPdfRenderer.h"
#include "PDFAtomicSaveFile.h"
#include "PDFDocument.h"
#include "PDFiumDocument.h"
#include "PDFiumSynchronization.h"

#include <QDir>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QOperatingSystemVersion>
#include <QPageSize>

#include <atomic>
#include <filesystem>

namespace {
bool localFile(const QUrl &url)
{
    return url.isLocalFile() && url.authority().isEmpty() && !url.hasQuery()
        && !url.hasFragment() && QDir::isAbsolutePath(url.toLocalFile())
        && !url.toLocalFile().contains(QChar::Null);
}

QString conversionError()
{
    //% "Could not convert this HTML file. Check the file and try again."
    return qtTrId("HtmlConversionFailed");
}

QString pageSizeError()
{
    //% "This content cannot fit on one PDF page. Choose A4, US Letter or A3."
    return qtTrId("HtmlWebPageSizeError");
}
} // namespace

bool HtmlPrintJob::acceptsWebsite(const QUrl &url)
{
    return url.isValid() && !url.host().isEmpty() && url.userInfo().isEmpty()
        && (url.scheme() == QStringLiteral("https") || url.scheme() == QStringLiteral("http"))
        && url.port() != 0 && url.toEncoded().size() <= 8192;
}

QString HtmlPrintJob::localContentPolicy(const QString &origin) const
{
    // The online grant covers images, styles and fonts only. Script sources
    // never inherit it, and workers must not fall back to script-src.
    QString assets = origin + QStringLiteral(" data:");
    if (allowOnline)
        assets += QStringLiteral(" https: http:");
    QString scripts = QStringLiteral("'none'");
    if (allowScripts) {
        scripts = QStringLiteral("'unsafe-inline'");
        if (allowAssets)
            scripts += QLatin1Char(' ') + origin;
    }
    return QStringLiteral("default-src 'none'; base-uri 'none'; form-action 'none'; "
                          "worker-src 'none'; script-src %1; style-src 'unsafe-inline' %2; "
                          "img-src %2; font-src %2").arg(scripts, assets);
}

QString HtmlPrintJob::localAssetMimeType(const QString &path) const
{
    if (!allowAssets)
        return {};
    const auto suffix = QFileInfo(path).suffix().toLower();
    if (allowScripts && (suffix == QStringLiteral("js") || suffix == QStringLiteral("mjs")))
        return QStringLiteral("text/javascript");
    const auto mime = QMimeDatabase().mimeTypeForFile(path, QMimeDatabase::MatchExtension).name();
    if (mime == QStringLiteral("text/css") || mime.startsWith(QStringLiteral("image/"))
        || mime.startsWith(QStringLiteral("font/")))
        return mime;
    return {};
}

QSizeF HtmlPrintJob::viewportPixels() const
{
    if (webPage)
        return {1440, 900};
    auto size = (paperPoints - QSizeF(2 * marginPoints, 2 * marginPoints)) / pointsPerPixel;
    // Keep desktop navigation visible even with narrow paper.
    if (!website.isEmpty() && size.width() < 1100)
        size *= 1100 / size.width();
    return size;
}

bool HtmlPrintJob::setWebPageSize(int width, int height)
{
    // Keep the media box within 14,400 PDF points per side and bound the drawing area.
    constexpr int maxSide = 19'200;
    constexpr int maxArea = 32'000'000;
    sizeError = width < 1 || height < 1 || width > maxSide || height > maxSide
        || width * height > maxArea;
    if (!sizeError)
        paperPoints = QSizeF(width, height) * pointsPerPixel;
    return !sizeError;
}

struct HtmlToPdfController::Job
{
    std::shared_ptr<HtmlPrintJob> request = std::make_shared<HtmlPrintJob>();
    QUrl target;
    enum State { Running, Cancelled, Committing };
    std::atomic<State> state{Running};

    bool publish()
    {
        QFile file(request->staging());
        if (!file.open(QIODevice::ReadOnly) || file.size() <= 0 || file.size() > HtmlPrintJob::maxOutputBytes)
            return false;
        {
            PDFDocument::ensurePdfiumRuntime();
            PDFiumProcessLock lock;
            const auto document = PDFiumDocument::open(file.fileName());
            const int pages = document ? FPDF_GetPageCount(document) : 0;
            if (pages < 1 || pages > HtmlPrintJob::maxPages)
                return false;
            FPDF_PAGE page = FPDF_LoadPage(document, 0);
            if (!page)
                return false;
            if (request->webPage) {
                // Reject pagination, clipping or a fallback to the printer's default paper.
                const auto size = request->paperPoints;
                request->sizeError = pages != 1 || qAbs(FPDF_GetPageWidthF(page) - size.width()) > 2
                    || qAbs(FPDF_GetPageHeightF(page) - size.height()) > 2;
            }
            FPDF_ClosePage(page);
            if (request->sizeError)
                return false;
        }
        PDFAtomicSaveFile output(target.toLocalFile());
        if (state != Running || QFileInfo(target.toLocalFile()).isSymLink()
            || !output.open(QIODevice::WriteOnly))
            return false;
        while (!file.atEnd()) {
            const auto bytes = file.read(256 * 1024);
            if (state != Running || bytes.isEmpty() || output.write(bytes) != bytes.size())
                return false;
        }
        State expected = Running;
        return file.error() == QFile::NoError && file.pos() == file.size()
            && state.compare_exchange_strong(expected, Committing) && output.commit();
    }
};

HtmlToPdfController::HtmlToPdfController(QObject *parent) : QObject(parent)
{
    m_timeout.setSingleShot(true);
    connect(&m_timeout, &QTimer::timeout, this, [this] {
        if (!m_renderer)
            return;
        m_renderer.reset();
        //% "Conversion timed out. Try again or choose a smaller page."
        finish(qtTrId("HtmlTimeout"));
    });
}

HtmlToPdfController::~HtmlToPdfController()
{
    if (m_job) {
        Job::State expected = Job::Running;
        m_job->state.compare_exchange_strong(expected, Job::Cancelled);
    }
    m_pool.waitForDone();
}

bool HtmlToPdfController::busy() const { return bool(m_job); }

bool HtmlToPdfController::backgroundsAvailable() const
{
#ifdef Q_OS_MACOS
    return QOperatingSystemVersion::current() >= QOperatingSystemVersion(
        QOperatingSystemVersion::MacOS, 13, 3);
#elif defined(Q_OS_WIN)
    return true;
#else
    return false;
#endif
}

bool HtmlToPdfController::validWebsite(const QString &address) const
{
    return HtmlPrintJob::acceptsWebsite(QUrl(address.trimmed(), QUrl::StrictMode));
}

void HtmlToPdfController::convertWebsite(const QString &address, const QUrl &target,
                                        int paper, bool landscape, int marginMm, bool backgrounds,
                                        bool allowScripts)
{
    if (busy())
        return;
    const QUrl website(address.trimmed(), QUrl::StrictMode);
    if (!HtmlPrintJob::acceptsWebsite(website)) {
        //% "Enter an HTTP or HTTPS URL without a username or password."
        emit failed(qtTrId("HtmlInvalidAddress"));
        return;
    }
    auto job = std::make_shared<Job>();
    job->request->website = website;
    job->request->allowScripts = allowScripts;
    start(std::move(job), target, paper, landscape, marginMm, backgrounds);
}

void HtmlToPdfController::convert(const QUrl &source, const QUrl &folder, const QUrl &target,
                                  int paper, bool landscape, int marginMm, bool backgrounds,
                                  bool allowOnline, bool allowScripts)
{
    if (busy())
        return;
    const QFileInfo input(source.toLocalFile());
    const auto extension = input.suffix().toLower();
    if (!localFile(source) || (extension != QStringLiteral("html") && extension != QStringLiteral("htm"))
        || !input.isFile() || !input.isReadable() || input.size() <= 0
        || input.size() > HtmlPrintJob::maxFileBytes || input.canonicalFilePath().isEmpty()) {
        emit failed(conversionError());
        return;
    }
    if (!folder.isEmpty() && (!localFile(folder) || !QFileInfo(folder.toLocalFile()).isDir()
        || QFileInfo(folder.toLocalFile()).canonicalFilePath() != input.canonicalPath())) {
        //% "Choose the folder containing the HTML file."
        emit failed(qtTrId("HtmlFolderMismatch"));
        return;
    }
    auto job = std::make_shared<Job>();
    job->request->source = input.canonicalFilePath();
    job->request->allowAssets = !folder.isEmpty();
    job->request->allowOnline = allowOnline;
    job->request->allowScripts = allowScripts;
    start(std::move(job), target, paper, landscape, marginMm, backgrounds);
}

void HtmlToPdfController::start(std::shared_ptr<Job> job, const QUrl &target, int paper,
                                bool landscape, int marginMm, bool backgrounds)
{
    if (paper < A4 || paper > WebPageAuto || marginMm < 0 || marginMm > 50) {
        emit failed(conversionError());
        return;
    }
    auto &request = *job->request;
    const QFileInfo output(target.toLocalFile());
    std::error_code error;
    if (!localFile(target) || output.suffix().compare(QStringLiteral("pdf"), Qt::CaseInsensitive)
        || output.isSymLink() || (output.exists() && (!output.isFile() || !output.isWritable()
            || (!request.source.isEmpty() && std::filesystem::equivalent(
                QFileInfo(request.source).filesystemFilePath(), output.filesystemFilePath(), error))
            || error))) {
        //% "Choose a PDF destination different from the source file."
        emit failed(qtTrId("OCRInvalidDestination"));
        return;
    }
#ifdef Q_OS_WIN
    if (!htmlWebViewRuntimeAvailable()) {
        //% "Install or update Microsoft Edge WebView2 Runtime to convert HTML to PDF."
        emit failed(qtTrId("HtmlWebViewRuntimeRequired"));
        return;
    }
#endif
    request.webPage = paper == WebPageAuto;
    if (!request.webPage) {
        const QPageSize::PageSizeId sizes[] = {QPageSize::A4, QPageSize::Letter, QPageSize::A3};
        request.paperPoints = QPageSize(sizes[paper]).size(QPageSize::Point);
        if (landscape)
            request.paperPoints.transpose();
        request.marginPoints = marginMm * 72.0 / 25.4;
    }
    m_job = std::move(job);
    m_job->target = target;
    request.backgrounds = backgrounds;
    if (request.directory.isValid()) {
        m_renderer = renderHtmlToPdf(m_job->request, [this](bool ok) { rendered(ok); });
    }
    if (!m_renderer) {
        m_job.reset();
        emit failed(conversionError());
        return;
    }
    m_timeout.start(HtmlPrintJob::timeoutMs);
    emit busyChanged();
}

void HtmlToPdfController::rendered(bool success)
{
    if (!m_renderer)
        return;
    m_timeout.stop();
    m_renderer.reset();
    if (m_job->request->sizeError) {
        finish(pageSizeError());
        return;
    }
    if (!success) {
        //% "Could not load this website. Check the URL and connection, then try again."
        finish(m_job->request->website.isEmpty() ? conversionError() : qtTrId("HtmlWebsiteFailed"));
        return;
    }
    // Validation may wait on PDFium. Copy and commit outside the PDFium lock.
    m_pool.start([this, job = m_job] {
        const bool saved = job->publish();
        QMetaObject::invokeMethod(this, [this, saved] {
            //% "The PDF could not be saved."
            finish(m_job->request->sizeError ? pageSizeError() : saved ? QString() : qtTrId("PdfSaveFailed"));
        }, Qt::QueuedConnection);
    });
}

void HtmlToPdfController::cancel()
{
    Job::State expected = Job::Running;
    if (!m_job || !m_job->state.compare_exchange_strong(expected, Job::Cancelled))
        return;
    if (m_renderer) {
        m_timeout.stop();
        m_renderer.reset();
        finish({});
    }
}

void HtmlToPdfController::finish(const QString &error)
{
    const auto job = std::move(m_job);
    emit busyChanged();
    if (job->state == Job::Cancelled)
        return;
    if (error.isEmpty())
        emit completed(job->target);
    else
        emit failed(error);
}

#if !defined(Q_OS_MACOS) && !defined(Q_OS_WIN)
std::unique_ptr<QObject> renderHtmlToPdf(std::shared_ptr<HtmlPrintJob>, std::function<void(bool)>)
{
    return {};
}
#endif
