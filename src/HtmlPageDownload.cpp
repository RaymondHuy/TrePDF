#include "HtmlToPdfRenderer.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>

namespace {
class PageDownload final : public QObject
{
public:
    PageDownload(QObject *owner, std::function<void(DownloadedHtml)> done)
        : QObject(owner), m_done(std::move(done))
    {
    }

    void fetch(const QUrl &url)
    {
        QNetworkRequest request(url);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
        request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
        request.setRawHeader("Accept", "text/html, application/xhtml+xml");
        request.setTransferTimeout(15000);
        auto *reply = m_network.get(request);
        reply->setReadBufferSize(128 * 1024);
        connect(reply, &QNetworkReply::metaDataChanged, this, [reply] {
            if (reply->header(QNetworkRequest::ContentLengthHeader).toLongLong() > HtmlPrintJob::maxFileBytes)
                reply->abort();
        });
        connect(reply, &QIODevice::readyRead, this, [this, reply] {
            if (!read(reply))
                reply->abort();
        });
        connect(reply, &QNetworkReply::finished, this, [this, reply] {
            reply->deleteLater();
            const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (reply->error() != QNetworkReply::NoError || !read(reply)) {
                m_done({});
                return;
            }
            if (status >= 300 && status < 400) {
                const auto location = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
                const auto next = reply->url().resolved(location);
                if (location.isEmpty() || ++m_redirects > HtmlPrintJob::maxRedirects
                    || !HtmlPrintJob::acceptsWebsite(next)
                    || (reply->url().scheme() == QStringLiteral("https") && next.scheme() != reply->url().scheme())) {
                    m_done({});
                    return;
                }
                m_bytes.clear();
                fetch(next);
                return;
            }
            const auto type = reply->header(QNetworkRequest::ContentTypeHeader).toString();
            const auto mime = type.section(';', 0, 0).trimmed().toLower();
            if (status != 200 || m_bytes.isEmpty()
                || (mime != QStringLiteral("text/html") && mime != QStringLiteral("application/xhtml+xml"))
                || reply->rawHeader("Content-Disposition").trimmed().toLower().startsWith("attachment")) {
                m_done({});
                return;
            }
            static const QRegularExpression charset(
                QStringLiteral(R"(;\s*charset\s*=\s*["']?([\w.-]+))"), QRegularExpression::CaseInsensitiveOption);
            const auto encoding = charset.match(type).captured(1);
            m_done({reply->url(), std::move(m_bytes), mime, encoding.isEmpty() ? QStringLiteral("utf-8") : encoding});
        });
    }

private:
    bool read(QNetworkReply *reply)
    {
        const auto chunk = reply->readAll();
        m_total += chunk.size();
        if (m_total > HtmlPrintJob::maxFileBytes)
            return false;
        m_bytes += chunk;
        return true;
    }

    QNetworkAccessManager m_network;
    std::function<void(DownloadedHtml)> m_done;
    QByteArray m_bytes;
    qint64 m_total = 0;
    int m_redirects = 0;
};
} // namespace

void downloadHtmlPage(QObject *owner, const QUrl &url, std::function<void(DownloadedHtml)> done)
{
    auto *download = new PageDownload(owner, std::move(done));
    download->fetch(url);
}
