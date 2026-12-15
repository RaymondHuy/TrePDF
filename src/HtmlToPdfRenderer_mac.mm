#import <AppKit/AppKit.h>
#import <WebKit/WebKit.h>

#include "HtmlToPdfRenderer.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QTimer>
#include <QUrl>

#include <utility>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {
constexpr qint64 maxTotalBytes = 64 * 1024 * 1024;
constexpr int maxRequests = 512;
NSString *const documentUrl = @"trepdf-html://local/index.html";

NSString *assetPolicy(bool online)
{
    NSString *network = online ? @" https: http:" : @"";
    return [NSString stringWithFormat:@"default-src 'none'; base-uri 'none'; form-action 'none'; "
        "style-src 'unsafe-inline' trepdf-html: data:%@; img-src trepdf-html: data:%@; "
        "font-src trepdf-html: data:%@", network, network, network];
}

QByteArray readResource(const QString &path, qint64 limit)
{
    // Refuse symlinks in every component, including ones swapped after selection.
    const int fd = ::open(QFile::encodeName(path).constData(),
                          O_RDONLY | O_NOFOLLOW_ANY | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0)
        return {};
    QFile file;
    if (!file.open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) {
        ::close(fd);
        return {};
    }
    struct stat info {};
    if (::fstat(fd, &info) || !S_ISREG(info.st_mode) || info.st_size <= 0 || info.st_size > limit)
        return {};
    const auto bytes = file.read(info.st_size);
    return bytes.size() == info.st_size ? bytes : QByteArray();
}

QString assetMimeType(const QString &path)
{
    const auto mime = QMimeDatabase().mimeTypeForFile(path, QMimeDatabase::MatchExtension).name();
    if (mime == QStringLiteral("text/css") || mime.startsWith(QStringLiteral("image/"))
        || mime.startsWith(QStringLiteral("font/")))
        return mime;
    return {};
}
} // namespace

// A private scheme keeps file:// URLs out of the web process. Only the selected
// document and (with a folder grant) its relative styles, fonts and images exist.
@interface TreHtmlDelegate : NSObject <WKNavigationDelegate, WKURLSchemeHandler> {
@public
    std::weak_ptr<const HtmlPrintJob> request;
    std::function<void(bool)> completion;
@private
    // AppKit may finish spooling after Cancel. Keep staging alive only
    // through its callback, independent of the lifetime of the WebKit process.
    std::shared_ptr<const HtmlPrintJob> _spooling;
    NSWindow *_printWindow;
    BOOL _started;
    BOOL _committed;
    BOOL _secure;
    int _redirects;
    int _requests;
    dispatch_queue_t _reader;
    qint64 _remaining;
    NSMutableSet<id<WKURLSchemeTask>> *_pending;
}
@end

@implementation TreHtmlDelegate
- (instancetype)init
{
    if ((self = [super init])) {
        _reader = dispatch_queue_create("com.trebase.trepdf.html", DISPATCH_QUEUE_SERIAL);
        _pending = [NSMutableSet set];
        _remaining = maxTotalBytes;
    }
    return self;
}

- (void)webView:(WKWebView *)view startURLSchemeTask:(id<WKURLSchemeTask>)task
{
    NSURL *url = task.request.URL;
    const bool main = [url.absoluteString isEqualToString:documentUrl];
    const auto relative = QUrl::fromNSURL(url).path().mid(1);
    const auto job = request.lock();
    if (!job || !completion) {
        [task didFailWithError:[NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorCancelled userInfo:nil]];
        return;
    }
    QString path;
    QString mime;
    if (main) {
        path = job->source;
        mime = QStringLiteral("text/html");
    } else if (job->allowAssets && [url.host isEqualToString:@"local"]
               && !relative.isEmpty() && QDir::isRelativePath(relative)
               && !relative.contains(QChar::Null) && !relative.startsWith('.')
               && !relative.contains(QStringLiteral("/."))) {
        path = QFileInfo(job->source).dir().filePath(relative);
        mime = assetMimeType(path);
    }
    if (mime.isEmpty() || ++_requests > maxRequests) {
        [task didFailWithError:[NSError errorWithDomain:NSURLErrorDomain
                                                 code:NSURLErrorNoPermissionsToReadFile userInfo:nil]];
        return;
    }
    [_pending addObject:task];
    NSString *policy = assetPolicy(job->allowOnline);
    dispatch_async(_reader, ^{
        const auto bytes = readResource(path, qMin(HtmlPrintJob::maxFileBytes, self->_remaining));
        self->_remaining -= bytes.size();
        const auto type = main && bytes.isValidUtf8() ? QStringLiteral("text/html; charset=utf-8") : mime;
        dispatch_async(dispatch_get_main_queue(), ^{
            if (![self->_pending containsObject:task])
                return;
            [self->_pending removeObject:task];
            if (bytes.isEmpty()) {
                [task didFailWithError:[NSError errorWithDomain:NSURLErrorDomain
                                                         code:NSURLErrorCannotOpenFile userInfo:nil]];
                return;
            }
            NSDictionary *headers = @{
                @"Content-Type": type.toNSString(),
                @"Content-Security-Policy": policy,
                @"X-DNS-Prefetch-Control": @"off",
                @"Referrer-Policy": @"no-referrer",
                @"Access-Control-Allow-Origin": @"*"
            };
            [task didReceiveResponse:[[NSHTTPURLResponse alloc] initWithURL:url statusCode:200
                                                               HTTPVersion:@"HTTP/1.1" headerFields:headers]];
            [task didReceiveData:bytes.toNSData()];
            [task didFinish];
        });
    });
}

- (void)webView:(WKWebView *)view stopURLSchemeTask:(id<WKURLSchemeTask>)task
{
    [_pending removeObject:task];
}

- (void)webView:(WKWebView *)view decidePolicyForNavigationAction:(WKNavigationAction *)action
    decisionHandler:(void (^)(WKNavigationActionPolicy))decide
{
    const auto job = request.lock();
    bool allow = job && completion && action.targetFrame.mainFrame && !_committed
        && !action.shouldPerformDownload;
    if (allow && job->website.isEmpty()) {
        allow = !_started && [action.request.URL.absoluteString isEqualToString:documentUrl];
    } else if (allow) {
        const auto url = QUrl::fromNSURL(action.request.URL);
        if (job->allowScripts) {
            allow = HtmlPrintJob::acceptsWebsite(url) && [action.request.HTTPMethod isEqualToString:@"GET"]
                && (!_secure || url.scheme() == QStringLiteral("https"));
            if (allow)
                _secure = url.scheme() == QStringLiteral("https");
        } else {
            // loadData has already followed validated redirects through Qt.
            allow = !_started && (HtmlPrintJob::acceptsWebsite(url) || url == QUrl("about:blank"));
        }
    }
    if (allow)
        _started = YES;
    decide(allow ? WKNavigationActionPolicyAllow : WKNavigationActionPolicyCancel);
    if (!allow && !_committed && action.targetFrame.mainFrame)
        [self finish:NO];
}

- (void)webView:(WKWebView *)view didReceiveServerRedirectForProvisionalNavigation:(WKNavigation *)navigation
{
    if (++_redirects > HtmlPrintJob::maxRedirects) {
        [view stopLoading];
        [self finish:NO];
    }
}

- (void)webView:(WKWebView *)view decidePolicyForNavigationResponse:(WKNavigationResponse *)response
    decisionHandler:(void (^)(WKNavigationResponsePolicy))decide
{
    const auto job = request.lock();
    bool allow = job && completion && response.isForMainFrame && response.canShowMIMEType;
    if (allow && job->allowScripts) {
        auto *http = [response.response isKindOfClass:NSHTTPURLResponse.class]
            ? static_cast<NSHTTPURLResponse *>(response.response) : nil;
        const auto url = QUrl::fromNSURL(http.URL);
        NSString *mime = http.MIMEType.lowercaseString;
        allow = http && http.statusCode == 200 && HtmlPrintJob::acceptsWebsite(url)
            && (!_secure || url.scheme() == QStringLiteral("https"))
            && http.expectedContentLength <= HtmlPrintJob::maxFileBytes
            && ![[http valueForHTTPHeaderField:@"Content-Disposition"].lowercaseString hasPrefix:@"attachment"]
            && ([mime isEqualToString:@"text/html"] || [mime isEqualToString:@"application/xhtml+xml"]);
    }
    decide(allow ? WKNavigationResponsePolicyAllow : WKNavigationResponsePolicyCancel);
    if (!allow && response.isForMainFrame)
        [self finish:NO];
}

- (void)webView:(WKWebView *)view didCommitNavigation:(WKNavigation *)navigation
{
    _committed = YES;
}

- (void)webView:(WKWebView *)view didReceiveAuthenticationChallenge:(NSURLAuthenticationChallenge *)challenge
    completionHandler:(void (^)(NSURLSessionAuthChallengeDisposition, NSURLCredential *))handler
{
    const BOOL tls = [challenge.protectionSpace.authenticationMethod isEqualToString:NSURLAuthenticationMethodServerTrust];
    handler(tls ? NSURLSessionAuthChallengePerformDefaultHandling : NSURLSessionAuthChallengeCancelAuthenticationChallenge, nil);
}

- (void)finish:(BOOL)ok
{
    if (completion)
        std::exchange(completion, {})(ok);
}

- (void)webView:(WKWebView *)view didFailNavigation:(WKNavigation *)navigation withError:(NSError *)error
{
    [self finish:NO];
}

- (void)webView:(WKWebView *)view didFailProvisionalNavigation:(WKNavigation *)navigation
    withError:(NSError *)error
{
    [self finish:NO];
}

- (void)webViewWebContentProcessDidTerminate:(WKWebView *)view
{
    [self finish:NO];
}

- (void)printView:(WKWebView *)view
{
    const auto job = request.lock();
    if (!job || !completion)
        return;
    const auto &options = *job;
    NSPrintInfo *info = [[NSPrintInfo alloc] init];
    info.paperSize = NSMakeSize(options.paperPoints.width(), options.paperPoints.height());
    info.orientation = options.paperPoints.width() > options.paperPoints.height()
        ? NSPaperOrientationLandscape : NSPaperOrientationPortrait;
    info.topMargin = info.bottomMargin = info.leftMargin = info.rightMargin = options.marginPoints;
    info.horizontalPagination = NSPrintingPaginationModeFit;
    info.verticalPagination = NSPrintingPaginationModeAutomatic;
    info.horizontallyCentered = NO;
    info.verticallyCentered = NO;
    info.jobDisposition = NSPrintSaveJob;
    info.dictionary[NSPrintJobSavingURL] = QUrl::fromLocalFile(options.staging()).toNSURL();
    info.dictionary[NSPrintAllPages] = @NO;
    info.dictionary[NSPrintFirstPage] = @1;
    // An extra page makes oversized documents fail validation instead of truncating silently.
    info.dictionary[NSPrintLastPage] = @(HtmlPrintJob::maxPages + 1);
    // Use WebKit's paged print layout, including CSS page breaks and selectable text.
    NSPrintOperation *operation = [view printOperationWithPrintInfo:info];
    if (!operation) {
        [self finish:NO];
        return;
    }
    operation.showsPrintPanel = NO;
    operation.showsProgressPanel = NO;
    // WebKit resolves its real page range on the secondary printing thread.
    // Synchronous runOperation can observe the unbounded preview page range.
    operation.canSpawnSeparateThread = YES;
    _printWindow = [[NSWindow alloc] initWithContentRect:view.frame
        styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:YES];
    _printWindow.releasedWhenClosed = NO;
    _printWindow.contentView = view;
    _spooling = job;
    [operation runOperationModalForWindow:_printWindow delegate:self
        didRunSelector:@selector(printOperationDidRun:success:contextInfo:)
        contextInfo:(__bridge_retained void *)self];
}

- (void)printOperationDidRun:(NSPrintOperation *)operation success:(BOOL)success contextInfo:(void *)context
{
    // AppKit can deliver this selector on the printing thread. All WebKit
    // teardown and access to the cancellable callback belong on the GUI thread.
    dispatch_async(dispatch_get_main_queue(), ^{
        self->_printWindow.contentView = nil;
        [self->_printWindow close];
        self->_printWindow = nil;
        self->_spooling.reset();
        [self finish:success];
        CFBridgingRelease(context);
    });
}

- (void)webView:(WKWebView *)view didFinishNavigation:(WKNavigation *)navigation
{
    const auto job = request.lock();
    if (!job || !completion)
        return;
    // Avoid keeping a cancelled view alive if an image or font never finishes.
    __weak WKWebView *weakView = view;
    // Prepare the isolated rendering copy even when page scripts are disabled.
    [view callAsyncJavaScript:@R"JS(
        if (dynamicPage) {
            await new Promise(resolve => {
                let idle, limit;
                const done = () => {
                    observer.disconnect();
                    clearTimeout(idle);
                    clearTimeout(limit);
                    resolve();
                };
                const changed = () => { clearTimeout(idle); idle = setTimeout(done, 650); };
                const observer = new MutationObserver(changed);
                observer.observe(document, {childList: true, subtree: true, characterData: true});
                limit = setTimeout(done, 3000);
                changed();
            });
        }

        await Promise.all(Array.from(document.images, image => {
            image.loading = 'eager';
            return image.decode().catch(() => {});
        }));
        await document.fonts.ready;

        // Offscreen WebKit can leave entrance effects at opacity zero indefinitely.
        for (const animation of document.getAnimations()) {
            if (!(animation instanceof CSSAnimation || animation instanceof CSSTransition)) continue;
            if (animation.playState !== 'running' || animation.playbackRate === 0) continue;
            if (Number.isFinite(animation.effect?.getComputedTiming().endTime)) animation.finish();
        }

        if (website) {
            // Keep only visible site landmarks. Do not reveal collapsed menus or article headers.
            const top = 'header, [role=banner], nav, [role=navigation]';
            const bottom = 'footer, [role=contentinfo]';
            const links = new Set();
            for (const item of document.querySelectorAll(top + ', ' + bottom)) {
                if (item.closest('article, aside, main, section, [hidden]')) continue;
                const style = getComputedStyle(item);
                if (!item.getClientRects().length || style.visibility !== 'visible' || style.opacity === '0') continue;
                const footer = item.matches(bottom);
                if (footer && style.position === 'fixed') continue;
                item.style.setProperty('display', style.display, 'important');
                item.style.setProperty('break-inside', 'avoid');
                if (footer) continue;

                // Keep pinned navigation in the flow once, above the first page's content.
                if (style.position === 'fixed' || style.position === 'sticky') {
                    item.style.setProperty('position', 'relative', 'important');
                    item.style.setProperty('inset', 'auto', 'important');
                }
                for (const link of item.querySelectorAll('a[href]')) links.add(link);
            }
            for (const link of links) {
                if (!link.getClientRects().length) continue;
                const style = getComputedStyle(link);
                link.style.setProperty('display', style.display, 'important');
                link.style.setProperty('text-decoration-line', style.textDecorationLine, 'important');
            }
        }

        // WebKit can slice a CSS grid through its cells even when every card
        // requests break-inside:avoid. Give the print engine one block per row.
        const candidates = new Set();
        for (const image of document.images) {
            for (let p = image.parentElement; p && p !== document.body && !candidates.has(p); p = p.parentElement)
                candidates.add(p);
        }
        for (const section of document.querySelectorAll('section')) candidates.add(section);
        for (const grid of candidates) {
            const style = getComputedStyle(grid);
            if (style.display !== 'grid' || style.gridAutoFlow !== 'row'
                || style.gridTemplateAreas !== 'none' || style.breakInside !== 'auto') continue;
            const tracks = style.gridTemplateColumns.split(' ');
            if (tracks.length < 2 || !tracks.every(track => track.endsWith('px'))) continue;
            const cards = Array.from(grid.children);
            if (cards.length < 2) continue;
            if (cards.length <= tracks.length) {
                // Keep adjacent image/text sections together when the preceding rows move.
                grid.style.breakInside = 'avoid';
                continue;
            }

            // Only reorganize regular auto-placed image cards. Preserve explicit
            // placement, spanning cells, author page breaks and mixed content.
            if (Array.from(grid.childNodes).some(n => n.nodeType === Node.TEXT_NODE && n.data.trim())) continue;
            if (!cards.every(card => {
                if (!card.querySelector('img') || !card.getClientRects().length) return false;
                const cell = getComputedStyle(card);
                return cell.order === '0' && cell.gridRow === 'auto' && cell.gridColumn === 'auto'
                    && cell.position !== 'absolute' && cell.position !== 'fixed'
                    && cell.breakBefore === 'auto' && cell.breakAfter === 'auto';
            })) continue;

            const gap = style.rowGap;
            const rows = document.createDocumentFragment();
            for (let i = 0; i < cards.length; i += tracks.length) {
                const row = document.createElement('div');
                row.style.cssText = 'display:grid;grid-template-columns:inherit;column-gap:inherit;'
                    + 'align-items:inherit;justify-items:inherit;break-inside:avoid';
                if (i) row.style.marginBlockStart = gap;
                row.append(...cards.slice(i, i + tracks.length));
                rows.append(row);
            }
            grid.style.setProperty('display', 'block', 'important');
            grid.append(rows);
        }

        const resources = performance.getEntriesByType('resource');
        const navigation = performance.getEntriesByType('navigation')[0];
        return resources.length <= countLimit && (navigation?.decodedBodySize || 0) <= fileLimit
            && resources.reduce((total, item) => total + (item.decodedBodySize || 0), 0) <= byteLimit;
    )JS"
          arguments:@{@"website": @(!job->website.isEmpty()), @"dynamicPage": @(job->allowScripts),
                      @"countLimit": @(maxRequests),
                      @"fileLimit": @(HtmlPrintJob::maxFileBytes), @"byteLimit": @(maxTotalBytes)}
          inFrame:nil inContentWorld:WKContentWorld.defaultClientWorld
          completionHandler:^(id result, NSError *error) {
              WKWebView *readyView = weakView;
              if (!readyView || error || ![result boolValue])
                  [self finish:NO];
              else
                  [self printView:readyView];
          }];
}
@end

namespace {
class WebKitRenderer final : public QObject
{
public:
    TreHtmlDelegate *delegate = [[TreHtmlDelegate alloc] init];
    WKWebView *view = nil;

    ~WebKitRenderer() override
    {
        delegate->completion = {};
        view.navigationDelegate = nil;
        [view stopLoading];
    }
};
} // namespace

std::unique_ptr<QObject> renderHtmlToPdf(std::shared_ptr<const HtmlPrintJob> request,
                                        std::function<void(bool)> done)
{
    auto renderer = std::make_unique<WebKitRenderer>();
    TreHtmlDelegate *delegate = renderer->delegate;
    delegate->request = request;
    const auto &options = *request;
    delegate->completion = [context = renderer.get(), done = std::move(done)](bool ok) {
        QTimer::singleShot(0, context, [done, ok] { done(ok); });
    };
    WKWebViewConfiguration *config = [[WKWebViewConfiguration alloc] init];
    config.websiteDataStore = WKWebsiteDataStore.nonPersistentDataStore;
    config.defaultWebpagePreferences.allowsContentJavaScript = options.allowScripts;
    config.preferences.javaScriptCanOpenWindowsAutomatically = NO;
    if (@available(macOS 13.3, *))
        config.preferences.shouldPrintBackgrounds = options.backgrounds;
    if (options.website.isEmpty())
        [config setURLSchemeHandler:delegate forURLScheme:@"trepdf-html"];
    if (!options.website.isEmpty() || options.allowOnline) {
        // Leave room for an overflow entry. Cross-origin sizes may be hidden by WebKit.
        NSString *limits = [NSString stringWithFormat:@"performance.setResourceTimingBufferSize(%d);",
                                                       maxRequests + 1];
        [config.userContentController addUserScript:[[WKUserScript alloc]
            initWithSource:limits injectionTime:WKUserScriptInjectionTimeAtDocumentStart
            forMainFrameOnly:YES inContentWorld:WKContentWorld.defaultClientWorld]];
    }
    const auto content = options.paperPoints - QSizeF(2 * options.marginPoints, 2 * options.marginPoints);
    NSRect frame = NSMakeRect(0, 0, content.width() * 96 / 72, content.height() * 96 / 72);
    // Let responsive sites render desktop navigation before WebKit paginates to the paper size.
    constexpr CGFloat desktopWidth = 1100;
    if (!options.website.isEmpty() && frame.size.width < desktopWidth) {
        frame.size.height *= desktopWidth / frame.size.width;
        frame.size.width = desktopWidth;
    }
    WKWebView *view = [[WKWebView alloc] initWithFrame:frame configuration:config];
    renderer->view = view;
    view.navigationDelegate = delegate;
    if (options.website.isEmpty()) {
        if (![view loadRequest:[NSURLRequest requestWithURL:[NSURL URLWithString:documentUrl]]])
            return {};
    } else if (options.allowScripts) {
        // Keep the real website origin, response security headers and session for scripts.
        NSURLRequest *page = [NSURLRequest requestWithURL:options.website.toNSURL()
            cachePolicy:NSURLRequestReloadIgnoringLocalCacheData timeoutInterval:15];
        if (![view loadRequest:page])
            return {};
    } else {
        downloadHtmlPage(renderer.get(), options.website, [view, delegate](DownloadedHtml page) {
            if (page.data.isEmpty() || ![view loadData:page.data.toNSData() MIMEType:page.mime.toNSString()
                characterEncodingName:page.encoding.toNSString() baseURL:page.url.toNSURL()])
                [delegate finish:NO];
        });
    }
    return renderer;
}
