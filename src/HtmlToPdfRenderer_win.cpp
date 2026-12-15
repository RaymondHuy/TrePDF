#include "HtmlToPdfRenderer.h"
#include "HtmlPrintPreparation.h"

#include <qt_windows.h>
#include <WebView2.h>
#include <shlwapi.h>
#include <wrl/client.h>

#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeDatabase>
#include <QLoggingCategory>
#include <QPointer>
#include <QScopeGuard>
#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>
#include <atomic>
#include <utility>

namespace {
using Microsoft::WRL::ComPtr;
using Json = QJsonObject;
Q_LOGGING_CATEGORY(htmlLog, "trepdf.html.webview", QtWarningMsg)
const QUrl localDocument(QStringLiteral("http://trepdf-html.invalid/index.html"));

// Chromium supplies a root path and strips default ports when navigating.
// The fragment is part of navigation but never part of the HTTP request.
QUrl navigationUrl(QUrl url)
{
    if (url.path().isEmpty()) url.setPath(QStringLiteral("/"));
    if (url.port() == (url.scheme() == "https" ? 443 : 80)) url.setPort(-1);
    return url.adjusted(QUrl::NormalizePathSegments);
}

struct ComError {};
void check(HRESULT status)
{
    if (FAILED(status))
        throw ComError{};
}

struct Apartment {
    HRESULT status = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    ~Apartment() { if (SUCCEEDED(status)) CoUninitialize(); }
};

template<class T>
ComPtr<T> query(IUnknown *object, REFIID id)
{
    ComPtr<T> result;
    check(object->QueryInterface(id, reinterpret_cast<void **>(result.GetAddressOf())));
    return result;
}

// The SDK provides its interface IDs on both MSVC and MinGW. The latter
// doesn't ship WRL's Callback class or MSVC's __uuidof metadata.
template<class Interface, class Method, class Function> class Handler;
template<class I, class F, class... Args>
class Handler<I, HRESULT (STDMETHODCALLTYPE I::*)(Args...), F> final : public I {
public:
    Handler(REFIID id, F f) : m_id(id), m_function(std::move(f)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **out) override
    {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (id != IID_IUnknown && id != m_id) return E_NOINTERFACE;
        *out = static_cast<I *>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_refs; }
    ULONG STDMETHODCALLTYPE Release() override
    {
        const auto refs = --m_refs;
        if (!refs) delete this;
        return refs;
    }
    HRESULT STDMETHODCALLTYPE Invoke(Args... args) override { return m_function(args...); }
private:
    const IID m_id;
    F m_function;
    std::atomic<ULONG> m_refs{1};
};

template<class I, class F>
ComPtr<I> callback(REFIID id, F f)
{
    ComPtr<I> result;
    result.Attach(new Handler<I, decltype(&I::Invoke), F>(id, std::move(f)));
    return result;
}

template<class T>
QString stringProperty(T *object, HRESULT (STDMETHODCALLTYPE T::*getter)(LPWSTR *))
{
    LPWSTR value = nullptr;
    check((object->*getter)(&value));
    const auto release = qScopeGuard([&] { CoTaskMemFree(value); });
    return QString::fromWCharArray(value);
}

struct ResourceDeferral {
    ComPtr<ICoreWebView2Deferral> handle;
    ~ResourceDeferral() { if (handle) handle->Complete(); }
};

struct LocalResource {
    QByteArray data;
    QString mime;
};

LocalResource readLocal(const HtmlPrintJob &job, const QUrl &url, std::atomic<qint64> &remaining)
{
    const bool main = url == localDocument;
    const auto relative = url.path(QUrl::FullyDecoded).mid(1);
    QString path = job.source;
    QString mime = QStringLiteral("text/html");
    if (!main) {
        if (!job.allowAssets || relative.contains(u'\\') || relative.contains(u':')
            || relative.contains(QChar::Null) || !QDir::isRelativePath(relative))
            return {};
        for (const auto &part : relative.split(u'/')) {
            if (part.isEmpty() || part.startsWith(u'.') || part.endsWith(u'.') || part.endsWith(u' '))
                return {};
        }
        path = QFileInfo(job.source).dir().filePath(relative);
        mime = QMimeDatabase().mimeTypeForFile(path, QMimeDatabase::MatchExtension).name();
        if (mime != QStringLiteral("text/css") && !mime.startsWith(QStringLiteral("image/"))
            && !mime.startsWith(QStringLiteral("font/")))
            return {};
    }
    // Verify the opened handle, so a junction/symlink swap cannot redirect the read.
    const auto expected = QStringLiteral("\\\\?\\") + QDir::toNativeSeparators(path);
    const HANDLE file = CreateFileW(expected.toStdWString().c_str(), GENERIC_READ, FILE_SHARE_READ,
        nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (file == INVALID_HANDLE_VALUE) return {};
    const auto close = qScopeGuard([&] { CloseHandle(file); });
    BY_HANDLE_FILE_INFORMATION info{};
    if (GetFileType(file) != FILE_TYPE_DISK || !GetFileInformationByHandle(file, &info)
        || (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY))
        || info.nFileSizeHigh || !info.nFileSizeLow || info.nFileSizeLow > HtmlPrintJob::maxFileBytes)
        return {};
    std::wstring actual(32768, L'\0');
    const auto length = GetFinalPathNameByHandleW(file, actual.data(), DWORD(actual.size()), 0);
    if (!length || length >= actual.size()
        || QString::fromWCharArray(actual.data(), length) != expected)
        return {};
    qint64 budget = remaining.load();
    do {
        if (budget < info.nFileSizeLow) return {};
    } while (!remaining.compare_exchange_weak(budget, budget - info.nFileSizeLow));
    QByteArray bytes(info.nFileSizeLow, Qt::Uninitialized);
    DWORD read = 0;
    if (!ReadFile(file, bytes.data(), info.nFileSizeLow, &read, nullptr) || read != info.nFileSizeLow)
        return {};
    if (main && bytes.isValidUtf8()) mime += QStringLiteral("; charset=utf-8");
    return {std::move(bytes), mime};
}

struct BrowserFolder {
    std::shared_ptr<QTemporaryDir> directory = std::make_shared<QTemporaryDir>();
    HANDLE process = nullptr;
    ~BrowserFolder()
    {
        auto cleanup = [directory = std::move(directory), handle = process] {
            if (handle) {
                WaitForSingleObject(handle, 10000);
                CloseHandle(handle);
            }
        };
        // Qt can destroy its global pool before deleting qApp's last children.
        if (auto *pool = QThreadPool::globalInstance())
            pool->start(std::move(cleanup));
        else
            cleanup();
    }
};

#define EVENT(Type, ...) callback<ICoreWebView2##Type>(IID_ICoreWebView2##Type, guarded(__VA_ARGS__))

class EdgeRenderer final : public QObject {
    template<class F> auto guarded(F action)
    {
        return [this, context = QPointer(m_callbacks.get()), action = std::move(action)](auto... args) -> HRESULT {
            if (context && m_done) {
                try { action(args...); }
                catch (const ComError &) { finish(false); }
            }
            return S_OK;
        };
    }

public:
    EdgeRenderer(std::shared_ptr<const HtmlPrintJob> job, std::function<void(bool)> done)
        : m_job(std::move(job)), m_done(std::move(done)) {}

    ~EdgeRenderer() override
    {
        m_done = {};
        m_callbacks.reset();
        if (m_controller) m_controller->Close();
        if (m_window) DestroyWindow(m_window);
    }

    void start()
    {
        qCDebug(htmlLog) << "Creating print environment";
        // Pending creation/print callbacks may outlive the renderer that started them.
        // Keep the GUI thread's STA initialized until that thread exits.
        static thread_local const Apartment apartment;
        check(apartment.status);
        m_window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"STATIC", L"", WS_POPUP,
            0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!m_window || !m_folder->directory->isValid()) throw ComError{};
        const auto path = QDir::toNativeSeparators(m_folder->directory->path()).toStdWString();
        check(CreateCoreWebView2EnvironmentWithOptions(nullptr, path.c_str(), nullptr,
            EVENT(CreateCoreWebView2EnvironmentCompletedHandler,
                [this, folder = m_folder](HRESULT hr, ICoreWebView2Environment *env) {
                    check(hr);
                    m_env = query<ICoreWebView2Environment10>(env, IID_ICoreWebView2Environment10);
                    ComPtr<ICoreWebView2ControllerOptions> options;
                    check(m_env->CreateCoreWebView2ControllerOptions(&options));
                    check(options->put_IsInPrivateModeEnabled(TRUE));
                    check(m_env->CreateCoreWebView2ControllerWithOptions(m_window, options.Get(),
                        EVENT(CreateCoreWebView2ControllerCompletedHandler,
                            [this, folder](HRESULT result, ICoreWebView2Controller *controller) {
                                check(result);
                                m_controller = controller;
                                configure();
                            }).Get()));
                }).Get()));
    }

    void finish(bool success)
    {
        if (m_done) {
            qCDebug(htmlLog) << "Print finished" << success << "requests" << m_requests
                             << "skipped" << m_skipped
                             << "document bytes" << m_documentBytes << "total bytes" << m_receivedBytes;
            auto done = std::exchange(m_done, {});
            QTimer::singleShot(0, this, [done = std::move(done), success] { done(success); });
        }
    }

private:
    void configure()
    {
        ComPtr<ICoreWebView2> base;
        check(m_controller->get_CoreWebView2(&base));
        m_view = query<ICoreWebView2_22>(base.Get(), IID_ICoreWebView2_22);
        UINT32 pid = 0;
        check(m_view->get_BrowserProcessId(&pid));
        m_folder->process = OpenProcess(SYNCHRONIZE, FALSE, pid);
        ComPtr<ICoreWebView2Settings> settings;
        check(m_view->get_Settings(&settings));
        check(settings->put_IsScriptEnabled(m_job->allowScripts));
        check(settings->put_AreHostObjectsAllowed(FALSE));
        check(settings->put_IsWebMessageEnabled(FALSE));
        check(settings->put_AreDefaultScriptDialogsEnabled(FALSE));
        check(settings->put_AreDevToolsEnabled(FALSE));
        const auto content = (m_job->paperPoints - QSizeF(2*m_job->marginPoints, 2*m_job->marginPoints)) * (96.0/72);
        const double width = m_job->website.isEmpty() ? content.width() : qMax(1100.0, content.width());
        m_scale = content.width()/width;
        const int height = qRound(content.height()/m_scale);
        check(m_controller->put_Bounds({0, 0, qRound(width), height}));
        // Use CSS pixels independent of the monitor on which TrePDF is running.
        installPolicies();
        protocol(L"Emulation.setDeviceMetricsOverride", {{"width", qRound(width)}, {"height", height},
            {"deviceScaleFactor", 1}, {"mobile", false}}, [this](const Json &) { monitorTransfers(); });
    }

    void installPolicies();
    void monitorTransfers();
    void load();
    void resource(ICoreWebView2WebResourceRequestedEventArgs *args);
    void respond(ICoreWebView2WebResourceRequestedEventArgs *args, const LocalResource &resource,
                 const QString &headers = {});
    void prepare();
    void print();

    void protocol(PCWSTR method, const Json &params, std::function<void(const Json &)> next)
    {
        qCDebug(htmlLog) << QString::fromWCharArray(method);
        auto json = QString::fromUtf8(QJsonDocument(params).toJson(QJsonDocument::Compact)).toStdWString();
        check(m_view->CallDevToolsProtocolMethod(method, json.c_str(),
            EVENT(CallDevToolsProtocolMethodCompletedHandler, [next = std::move(next)](HRESULT hr, PCWSTR result) {
                check(hr);
                const auto object = QJsonDocument::fromJson(QString::fromWCharArray(result).toUtf8()).object();
                if (object.contains("error") || object.contains("exceptionDetails")) {
                    const auto details = object["exceptionDetails"].toObject();
                    qCDebug(htmlLog) << "Protocol failure" << object["error"].toObject()["code"].toInt()
                                     << "script line" << details["lineNumber"].toInt(-1)
                                     << "column" << details["columnNumber"].toInt(-1);
                    throw ComError{};
                }
                next(object);
            }).Get()));
    }
    std::unique_ptr<QObject> m_callbacks = std::make_unique<QObject>();
    std::shared_ptr<const HtmlPrintJob> m_job;
    std::function<void(bool)> m_done;
    std::shared_ptr<BrowserFolder> m_folder = std::make_shared<BrowserFolder>();
    std::shared_ptr<std::atomic<qint64>> m_remaining =
        std::make_shared<std::atomic<qint64>>(HtmlPrintJob::maxTotalBytes);
    HWND m_window = nullptr;
    ComPtr<ICoreWebView2Environment10> m_env;
    ComPtr<ICoreWebView2Controller> m_controller;
    ComPtr<ICoreWebView2_22> m_view;
    DownloadedHtml m_static;
    QUrl m_page;
    int m_requests = 0;
    int m_backgroundRequests = 0;
    int m_skipped = 0;
    int m_delayedReplies = 0;
    int m_redirects = 0;
    QString m_documentRequest;
    qint64 m_documentBytes = 0;
    qint64 m_receivedBytes = 0;
    bool m_started = false;
    bool m_loaded = false;
    double m_scale = 1;
};

void EdgeRenderer::installPolicies()
{
    EventRegistrationToken token{};
    check(m_view->add_NavigationStarting(EVENT(NavigationStartingEventHandler,
        [this](auto *, ICoreWebView2NavigationStartingEventArgs *args) {
            const QUrl url(stringProperty(args, &ICoreWebView2NavigationStartingEventArgs::get_Uri));
            BOOL redirect = FALSE;
            check(args->get_IsRedirected(&redirect));
            const bool allowed = !m_loaded && (m_started
                ? redirect && m_job->allowScripts && HtmlPrintJob::acceptsWebsite(url)
                    && (m_page.scheme() != "https" || url.scheme() == "https")
                    && ++m_redirects <= HtmlPrintJob::maxRedirects
                : url.matches(m_page, QUrl::RemoveFragment));
            if (!allowed) {
                check(args->put_Cancel(TRUE));
                if (!m_loaded) finish(false);
                return;
            }
            m_started = true;
            m_page = url;
        }).Get(), &token));
    check(m_view->add_FrameNavigationStarting(EVENT(NavigationStartingEventHandler,
        [](auto *, auto *args) { check(args->put_Cancel(TRUE)); }).Get(), &token));
    check(m_view->add_NewWindowRequested(EVENT(NewWindowRequestedEventHandler,
        [](auto *, auto *args) { check(args->put_Handled(TRUE)); }).Get(), &token));
    check(m_view->add_PermissionRequested(EVENT(PermissionRequestedEventHandler,
        [](auto *, auto *args) { check(args->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY)); }).Get(), &token));
    check(m_view->add_LaunchingExternalUriScheme(EVENT(LaunchingExternalUriSchemeEventHandler,
        [](auto *, auto *args) { check(args->put_Cancel(TRUE)); }).Get(), &token));
    check(m_view->add_BasicAuthenticationRequested(EVENT(BasicAuthenticationRequestedEventHandler,
        [](auto *, auto *args) { check(args->put_Cancel(TRUE)); }).Get(), &token));
    check(m_view->add_DownloadStarting(EVENT(DownloadStartingEventHandler,
        [this](auto *, auto *args) { check(args->put_Cancel(TRUE)); finish(false); }).Get(), &token));
    check(m_view->add_ProcessFailed(EVENT(ProcessFailedEventHandler,
        [this](auto *, auto *) { finish(false); }).Get(), &token));
    check(m_view->AddWebResourceRequestedFilterWithRequestSourceKinds(L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL,
        COREWEBVIEW2_WEB_RESOURCE_REQUEST_SOURCE_KINDS_ALL));
    check(m_view->add_WebResourceRequested(EVENT(WebResourceRequestedEventHandler,
        [this](auto *, auto *args) { resource(args); }).Get(), &token));
    check(m_view->add_NavigationCompleted(EVENT(NavigationCompletedEventHandler,
        [this](auto *, ICoreWebView2NavigationCompletedEventArgs *args) {
            if (!m_started || m_loaded) return;
            BOOL success = FALSE;
            int status = 0;
            check(args->get_IsSuccess(&success));
            check(query<ICoreWebView2NavigationCompletedEventArgs2>(args,
                IID_ICoreWebView2NavigationCompletedEventArgs2)->get_HttpStatusCode(&status));
            qCDebug(htmlLog) << "Navigation completed" << success << status;
            if (!success || status != 200) throw ComError{};
            m_loaded = true;
            prepare();
        }).Get(), &token));
    // Reject an oversized declared length as soon as response headers arrive.
    check(m_view->add_WebResourceResponseReceived(EVENT(WebResourceResponseReceivedEventHandler,
        [this](auto *, ICoreWebView2WebResourceResponseReceivedEventArgs *args) {
            ComPtr<ICoreWebView2WebResourceRequest> request;
            check(args->get_Request(&request));
            const QUrl url(stringProperty(request.Get(), &ICoreWebView2WebResourceRequest::get_Uri));
            if (m_loaded || !url.matches(m_page, QUrl::RemoveFragment))
                return;
            ComPtr<ICoreWebView2WebResourceResponseView> response;
            check(args->get_Response(&response));
            int status = 0;
            check(response->get_StatusCode(&status));
            if (status >= 300 && status < 400) return;
            ComPtr<ICoreWebView2HttpResponseHeaders> headers;
            check(response->get_Headers(&headers));
            auto header = [&headers](PCWSTR name) {
                LPWSTR value = nullptr;
                headers->GetHeader(name, &value);
                const auto result = QString::fromWCharArray(value).trimmed().toLower();
                CoTaskMemFree(value);
                return result;
            };
            const auto mime = header(L"Content-Type").section(';', 0, 0).trimmed();
            if (status != 200 || (mime != "text/html" && mime != "application/xhtml+xml")
                || header(L"Content-Disposition").startsWith("attachment")
                || header(L"Content-Length").toLongLong() > HtmlPrintJob::maxFileBytes)
                finish(false);
        }).Get(), &token));
}

// Transfer counts from the browser also cover cross-origin responses whose
// decoded sizes are hidden from the page's Resource Timing API.
void EdgeRenderer::monitorTransfers()
{
    auto subscribe = [this](PCWSTR event, auto consume) {
        ComPtr<ICoreWebView2DevToolsProtocolEventReceiver> receiver;
        check(m_view->GetDevToolsProtocolEventReceiver(event, &receiver));
        EventRegistrationToken token{};
        check(receiver->add_DevToolsProtocolEventReceived(EVENT(DevToolsProtocolEventReceivedEventHandler,
            [consume](auto *, ICoreWebView2DevToolsProtocolEventReceivedEventArgs *args) {
                const auto json = stringProperty(args,
                    &ICoreWebView2DevToolsProtocolEventReceivedEventArgs::get_ParameterObjectAsJson);
                consume(QJsonDocument::fromJson(json.toUtf8()).object());
            }).Get(), &token));
    };
    subscribe(L"Network.responseReceived", [this](const Json &event) {
        if (event["type"] == "Document" && m_documentRequest.isEmpty()) {
            m_documentRequest = event["requestId"].toString();
            m_documentBytes = 0;
        }
    });
    subscribe(L"Network.dataReceived", [this](const Json &event) {
        const auto bytes = event["dataLength"].toInteger();
        m_receivedBytes += bytes;
        if (event["requestId"].toString() == m_documentRequest) m_documentBytes += bytes;
        if (m_documentBytes > HtmlPrintJob::maxFileBytes || m_receivedBytes > HtmlPrintJob::maxTotalBytes)
            finish(false);
    });
    protocol(L"Network.enable", {}, [this](const Json &) {
        protocol(L"Emulation.setFocusEmulationEnabled", {{"enabled", true}}, [this](const Json &) { load(); });
    });
}

void EdgeRenderer::load()
{
    if (m_job->allowScripts || m_job->website.isEmpty()) {
        m_page = m_job->website.isEmpty() ? localDocument : navigationUrl(m_job->website);
        check(m_view->Navigate(m_page.toString(QUrl::FullyEncoded).toStdWString().c_str()));
    } else {
        downloadHtmlPage(this, m_job->website, [this](DownloadedHtml page) {
            qCDebug(htmlLog) << "Downloaded HTML bytes" << page.data.size();
            if (page.data.isEmpty()) { finish(false); return; }
            m_page = navigationUrl(page.url);
            m_static = std::move(page);
            if (FAILED(m_view->Navigate(m_page.toString(QUrl::FullyEncoded).toStdWString().c_str())))
                finish(false);
        });
    }
}

void EdgeRenderer::respond(ICoreWebView2WebResourceRequestedEventArgs *args, const LocalResource &resource,
                           const QString &extra)
{
    ComPtr<IStream> stream;
    if (!resource.data.isEmpty()) {
        stream.Attach(SHCreateMemStream(reinterpret_cast<const BYTE *>(resource.data.constData()),
                                       UINT(resource.data.size())));
        if (!stream) throw ComError{};
    }
    const QString headers = "X-Content-Type-Options: nosniff\r\nCache-Control: no-store\r\nContent-Type: "
        + resource.mime + "\r\n" + extra;
    ComPtr<ICoreWebView2WebResourceResponse> response;
    check(m_env->CreateWebResourceResponse(stream.Get(), stream ? 200 : 403, stream ? L"OK" : L"Forbidden",
                                          headers.toStdWString().c_str(), &response));
    check(args->put_Response(response.Get()));
}

void EdgeRenderer::resource(ICoreWebView2WebResourceRequestedEventArgs *args)
{
    ComPtr<ICoreWebView2WebResourceRequest> request;
    check(args->get_Request(&request));
    const QUrl url(stringProperty(request.Get(), &ICoreWebView2WebResourceRequest::get_Uri));
    COREWEBVIEW2_WEB_RESOURCE_CONTEXT kind;
    check(args->get_ResourceContext(&kind));
    const bool document = kind == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_DOCUMENT;
    const bool asset = kind == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_IMAGE
        || kind == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_STYLESHEET || kind == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_FONT;
    // A live feed may keep polling while we scroll to trigger lazy images.
    // On busy pages prioritize print assets in the second half of the budget.
    // Leave room for late API calls even when the first load was image-heavy.
    const bool notPrinted = kind == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_MEDIA
        || kind == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_TEXT_TRACK
        || kind == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_PING
        || kind == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_CSP_VIOLATION_REPORT
        || kind == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_MANIFEST;
    const bool background = !document && !asset;
    const bool reserve = m_loaded && background && m_requests >= HtmlPrintJob::maxRequests / 2
        && m_backgroundRequests >= HtmlPrintJob::maxRequests / 8;
    if (m_requests >= HtmlPrintJob::maxRequests || (m_job->allowScripts && (notPrinted || reserve))) {
        ++m_skipped;
        respond(args, {});
        if (!m_job->allowScripts || (document && !m_loaded))
            finish(false);
        else if (m_loaded && m_delayedReplies < 32
                 && (kind == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_XML_HTTP_REQUEST
                     || kind == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_FETCH)) {
            // Avoid a tight retry loop on sites that immediately poll again
            // on error. Close also releases outstanding deferrals.
            auto delay = std::make_shared<ResourceDeferral>();
            check(args->GetDeferral(&delay->handle));
            ++m_delayedReplies;
            QTimer::singleShot(200, m_callbacks.get(), [this, delay] { --m_delayedReplies; });
        }
        return;
    }
    ++m_requests;
    if (background) ++m_backgroundRequests;
    if ((document || !m_job->allowScripts)
        && stringProperty(request.Get(), &ICoreWebView2WebResourceRequest::get_Method) != "GET") {
        respond(args, {});
        return;
    }
    if (!m_job->website.isEmpty()) {
        if (document && !m_job->allowScripts) {
            if (m_static.data.isEmpty() || !url.matches(m_page, QUrl::RemoveFragment)) {
                respond(args, {});
                return;
            }
            respond(args, {std::exchange(m_static.data, {}), m_static.mime + "; charset=" + m_static.encoding});
        } else if (!HtmlPrintJob::acceptsWebsite(url) && url.scheme() != "data" && url.scheme() != "blob") {
            respond(args, {});
        }
        return;
    }
    if (url.host() != localDocument.host()) {
        if (!asset || (url.scheme() != "data" && (!m_job->allowOnline || !HtmlPrintJob::acceptsWebsite(url))))
            respond(args, {});
        return;
    }
    if ((!asset && !(document && url == localDocument)) || url.authority() != localDocument.authority()
        || url.scheme() != localDocument.scheme()) {
        respond(args, {});
        return;
    }
    // Default deny also applies if Close cancels the read before the worker returns.
    respond(args, {});
    auto completion = std::make_shared<ResourceDeferral>();
    check(args->GetDeferral(&completion->handle));
    auto *watcher = new QFutureWatcher<LocalResource>(m_callbacks.get());
    connect(watcher, &QFutureWatcher<LocalResource>::finished, this,
        [this, watcher, args = ComPtr<ICoreWebView2WebResourceRequestedEventArgs>(args), completion, document] {
            watcher->deleteLater();
            const QString sources = m_job->allowOnline ? "'self' data: https: http:" : "'self' data:";
            const auto policy = "Content-Security-Policy: default-src 'none'; base-uri 'none'; form-action 'none'; "
                "style-src 'unsafe-inline' " + sources + "; img-src " + sources + "; font-src " + sources
                + "\r\nReferrer-Policy: no-referrer\r\nX-DNS-Prefetch-Control: off";
            try {
                const auto result = watcher->result();
                respond(args.Get(), result, policy);
                if (document && result.data.isEmpty()) finish(false);
            } catch (const ComError &) { finish(false); }
            // The watcher releases the deferral when deleted, including on cancellation.
        });
    watcher->setFuture(QtConcurrent::run([job = m_job, url, remaining = m_remaining] {
        return readLocal(*job, url, *remaining);
    }));
}

void EdgeRenderer::prepare()
{
    protocol(L"Page.getFrameTree", {}, [this](const Json &tree) {
        const auto frame = tree["frameTree"].toObject()["frame"].toObject();
        const auto mime = frame["mimeType"].toString();
        if (mime != "text/html" && mime != "application/xhtml+xml") throw ComError{};
        protocol(L"Page.createIsolatedWorld", {{"frameId", frame["id"]}, {"worldName", "TrePDF print"}},
            [this](const Json &world) {
                const auto expression = QStringLiteral(R"JS((async function(website,dynamicPage,countLimit,fileLimit,byteLimit){
                    const chromium = true;
                    // Trigger viewport-driven image loaders and entrance effects. Bound
                    // both traversal and time so infinite scrolling cannot extend the job.
                    if (dynamicPage) {
                        const root = document.scrollingElement;
                        const step = Math.max(1, Math.floor(innerHeight * 0.85));
                        const end = Math.min(root.scrollHeight - innerHeight, step * 48);
                        const deadline = performance.now() + 3500;
                        for (let y = 0; y < end && performance.now() < deadline; y += step) {
                            window.scrollTo({top: Math.min(y + step, end), behavior: 'instant'});
                            await new Promise(resolve => setTimeout(resolve, 40));
                        }
                        window.scrollTo({top: 0, behavior: 'instant'});
                    }
                    // Chromium can print a fixed, offscreen skip link at the end of each sheet.
                    if (website) {
                        for (const link of document.querySelectorAll('a[href^="#"]')) {
                            const bounds = link.getBoundingClientRect();
                            if (getComputedStyle(link).position === 'fixed' && (bounds.bottom <= 0 || bounds.right <= 0))
                                link.style.setProperty('display', 'none', 'important');
                        }
                    }
                )JS")
                    + QString::fromLatin1(htmlPrintPreparation)
                    + QStringLiteral("})(%1,%2,%3,%4,%5)").arg(!m_job->website.isEmpty()).arg(m_job->allowScripts)
                        .arg(HtmlPrintJob::maxRequests).arg(HtmlPrintJob::maxFileBytes).arg(HtmlPrintJob::maxTotalBytes);
                protocol(L"Runtime.evaluate", {{"expression", expression}, {"contextId", world["executionContextId"]},
                    {"awaitPromise", true}, {"returnByValue", true}}, [this](const Json &result) {
                        if (!result["result"].toObject()["value"].toBool()) {
                            qCDebug(htmlLog) << "Page preparation rejected";
                            throw ComError{};
                        }
                        print();
                    });
            });
    });
}

void EdgeRenderer::print()
{
    qCDebug(htmlLog) << "Printing prepared document";
    ComPtr<ICoreWebView2PrintSettings> settings;
    check(m_env->CreatePrintSettings(&settings));
    check(settings->put_PageWidth(m_job->paperPoints.width()/72));
    check(settings->put_PageHeight(m_job->paperPoints.height()/72));
    const auto margin = m_job->marginPoints/72;
    check(settings->put_MarginTop(margin));
    check(settings->put_MarginBottom(margin));
    check(settings->put_MarginLeft(margin));
    check(settings->put_MarginRight(margin));
    check(settings->put_ShouldPrintHeaderAndFooter(FALSE));
    check(settings->put_ShouldPrintBackgrounds(m_job->backgrounds));
    check(settings->put_ScaleFactor(m_scale));
    const auto path = QDir::toNativeSeparators(m_job->staging()).toStdWString();
    check(m_view->PrintToPdf(path.c_str(), settings.Get(),
        EVENT(PrintToPdfCompletedHandler, [this, job = m_job](HRESULT result, BOOL ok) {
            finish(SUCCEEDED(result) && ok);
        }).Get()));
}
} // namespace

bool htmlWebViewRuntimeAvailable()
{
    LPWSTR version = nullptr;
    const auto result = GetAvailableCoreWebView2BrowserVersionString(nullptr, &version);
    int comparison = -1;
    if (SUCCEEDED(result) && version)
        CompareBrowserVersions(version, L"122.0.2365.46", &comparison);
    CoTaskMemFree(version);
    return comparison >= 0;
}

std::unique_ptr<QObject> renderHtmlToPdf(std::shared_ptr<const HtmlPrintJob> job, std::function<void(bool)> done)
{
    auto renderer = std::make_unique<EdgeRenderer>(std::move(job), std::move(done));
    QTimer::singleShot(0, renderer.get(), [r = renderer.get()] {
        try { r->start(); } catch (const ComError &) { r->finish(false); }
    });
    return renderer;
}
