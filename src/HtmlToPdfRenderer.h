#pragma once

#include <QObject>
#include <QSizeF>
#include <QTemporaryDir>
#include <QUrl>

#include <functional>
#include <memory>

struct HtmlPrintJob
{
#ifdef Q_OS_WIN
    static constexpr int timeoutMs = 90'000;
#else
    static constexpr int timeoutMs = 60'000;
#endif
    static constexpr int maxPages = 10000;
    static constexpr qint64 maxOutputBytes = 256 * 1024 * 1024;
    static constexpr double pointsPerPixel = 72.0 / 96.0;
    static constexpr qint64 maxFileBytes = 16 * 1024 * 1024;
    static constexpr qint64 maxTotalBytes = 64 * 1024 * 1024;
    static constexpr int maxRequests = 512;
    static constexpr int maxRedirects = 5;

    QTemporaryDir directory;
    QString source;
    QUrl website;
    bool allowAssets = false;
    bool allowOnline = false;
    bool allowScripts = false;
    bool webPage = false;
    bool sizeError = false;
    QSizeF paperPoints;
    double marginPoints = 0;
    bool backgrounds = false;

    QString staging() const { return directory.filePath(QStringLiteral("print.pdf")); }
    static bool acceptsWebsite(const QUrl &url);
    QString localContentPolicy(const QString &origin) const;
    QString localAssetMimeType(const QString &path) const;
    QSizeF viewportPixels() const;
    // Set on the GUI thread after layout and before printing or starting validation.
    bool setWebPageSize(int width, int height);
};

struct DownloadedHtml
{
    QUrl url;
    QByteArray data;
    QString mime;
    QString encoding;
};

// Only for static website input. The renderer owns and cancels the network session.
void downloadHtmlPage(QObject *owner, const QUrl &url, std::function<void(DownloadedHtml)> done);

#ifdef Q_OS_WIN
bool htmlWebViewRuntimeAvailable();
#endif

// Owned on the GUI thread. Destroying the renderer detaches pending callbacks.
std::unique_ptr<QObject> renderHtmlToPdf(std::shared_ptr<HtmlPrintJob> request,
                                        std::function<void(bool)> done);
