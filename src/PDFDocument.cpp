#include "PDFDocument.h"
#include "PDFiumSynchronization.h"

#include <QFile>
#include <QtTranslation>

#include <utility>

namespace {

constexpr unsigned long kModifyContentsPermission = 1UL << 3;
constexpr unsigned long kCopyTextPermission = 1UL << 4;
constexpr unsigned long kModifyAnnotationsPermission = 1UL << 5;
constexpr unsigned long kFillFormsPermission = 1UL << 8;
constexpr unsigned long kAssembleDocumentPermission = 1UL << 10;

class PdfiumRuntime
{
public:
    PdfiumRuntime()
    {
        PDFiumProcessLock pdfiumLock;
        FPDF_LIBRARY_CONFIG config = {};
        config.version = 2;
        config.m_pUserFontPaths = nullptr;
        config.m_pIsolate = nullptr;
        config.m_v8EmbedderSlot = 0;
        FPDF_InitLibraryWithConfig(&config);
    }

    ~PdfiumRuntime()
    {
        PDFiumProcessLock pdfiumLock;
        FPDF_DestroyLibrary();
    }
};

} // namespace

void PDFDocument::ensurePdfiumRuntime()
{
    static PdfiumRuntime runtime;
}

namespace {
QString pdfiumErrorText(unsigned long error)
{
    switch (error) {
    case FPDF_ERR_SUCCESS:
        //% "No error"
        return qtTrId("NoError");
    case FPDF_ERR_UNKNOWN:
        //% "Unknown PDFium error"
        return qtTrId("UnknownPdfiumError");
    case FPDF_ERR_FILE:
        //% "The file could not be opened or read"
        return qtTrId("FileOpenOrReadFailed");
    case FPDF_ERR_FORMAT:
        //% "The file is not a valid PDF"
        return qtTrId("InvalidPdfFile");
    case FPDF_ERR_PASSWORD:
        //% "The PDF requires a password"
        return qtTrId("PdfPasswordRequired");
    case FPDF_ERR_SECURITY:
        //% "The PDF security handler is unsupported"
        return qtTrId("UnsupportedPdfSecurity");
    case FPDF_ERR_PAGE:
        //% "The requested PDF page could not be loaded"
        return qtTrId("PdfPageLoadFailed");
    default:
        //% "PDFium failed with an unknown status"
        return qtTrId("UnknownPdfiumStatus");
    }
}

} // namespace

PDFDocument::PDFDocument(QObject *parent)
    : QObject(parent)
{
    ensurePdfiumRuntime();
    //% "No document open"
    setStatusText(qtTrId("NoDocumentOpen"));
}

PDFDocument::~PDFDocument()
{
    PDFiumProcessLock pdfiumLock;
    closeDocumentLocked();
}

QUrl PDFDocument::source() const
{
    return m_source;
}

int PDFDocument::pageCount() const
{
    return m_pageCount;
}

int PDFDocument::currentPage() const
{
    return m_currentPage;
}

bool PDFDocument::isLoaded() const
{
    return m_document != nullptr;
}

QString PDFDocument::statusText() const
{
    return m_statusText;
}

qreal PDFDocument::currentPageWidth() const
{
    return pageSize(m_currentPage).width();
}

qreal PDFDocument::currentPageHeight() const
{
    return pageSize(m_currentPage).height();
}

qreal PDFDocument::maximumPageWidth() const
{
    return m_maximumPageWidth;
}

qreal PDFDocument::maximumPageHeight() const
{
    return m_maximumPageHeight;
}

bool PDFDocument::open(const QUrl &source, const QString &password)
{
    m_passwordRequired = false;
    if (!source.isLocalFile()) {
        //% "Only local PDF files are supported"
        setStatusText(qtTrId("LocalPdfFilesOnly"));
        return false;
    }

    const QString filePath = source.toLocalFile();
    const QByteArray encodedPassword = password.toUtf8();
    unsigned long error = FPDF_ERR_SUCCESS;
    bool opened = false;
    {
        // This is the sole owner of the PDFium open/metadata/old-document-close
        // transaction. QObject signals are emitted only after the lock is gone.
        PDFiumProcessLock pdfiumLock;
        PDFiumDocument document = PDFiumDocument::open(filePath, encodedPassword);
        if (!document) {
            error = document.error();
        } else {
            const int pageCount = FPDF_GetPageCount(document);
            QVector<QSizeF> pageSizes;
            pageSizes.reserve(pageCount);
            qreal maximumPageWidth = 0.0;
            qreal maximumPageHeight = 0.0;
            for (int page = 0; page < pageCount; ++page) {
                double width = 0.0;
                double height = 0.0;
                const QSizeF size = FPDF_GetPageSizeByIndex(
                                        document,
                                        page,
                                        &width,
                                        &height)
                    ? QSizeF(width, height)
                    : QSizeF();
                pageSizes.append(size);
                maximumPageWidth = qMax(maximumPageWidth, size.width());
                maximumPageHeight = qMax(maximumPageHeight, size.height());
            }
            const unsigned long permissions = FPDF_GetDocPermissions(document);
            const int securityRevision = FPDF_GetSecurityHandlerRevision(document);
            const unsigned long userPermissions = FPDF_GetDocUserPermissions(document);

            closeDocumentLocked();
            m_document = std::move(document);
            m_source = source;
            m_filePath = filePath;
            m_documentPassword = encodedPassword;
            m_passwordProtected = securityRevision >= 0;
            // Replacing opening protection must not remove separate owner restrictions.
            const unsigned long permissionMask = securityRevision < 3 ? 0x3CUL : 0xF3CUL;
            m_allowsPasswordChange = !m_passwordProtected
                || (userPermissions & permissionMask) == permissionMask;
            m_sourcePageCount = pageCount;
            m_pageCount = pageCount;
            m_currentPage = 0;
            m_sourcePageSizes = std::move(pageSizes);
            m_pageSizes = m_sourcePageSizes;
            m_displaySourcePages.clear();
            m_displaySourcePages.reserve(pageCount);
            for (int page = 0; page < pageCount; ++page) {
                m_displaySourcePages.append(page);
            }
            m_pageInsertions.clear();
            m_maximumPageWidth = maximumPageWidth;
            m_maximumPageHeight = maximumPageHeight;
            m_allowsContentEditing = permissions == 0xffffffffUL
                || (permissions & kModifyContentsPermission) != 0;
            m_allowsTextCopy = permissions == 0xffffffffUL
                || (permissions & kCopyTextPermission) != 0;
            m_allowsAnnotations = permissions == 0xffffffffUL
                || (permissions & kModifyAnnotationsPermission) != 0;
            m_allowsPageAssembly = permissions == 0xffffffffUL
                || (securityRevision >= 3
                        ? (permissions & kAssembleDocumentPermission) != 0
                        : (permissions & kModifyContentsPermission) != 0);
            m_allowsFormFilling = permissions == 0xffffffffUL
                || (securityRevision >= 3
                        ? (permissions & kFillFormsPermission) != 0
                        : (permissions & kModifyAnnotationsPermission) != 0);
            ++m_revision;
            opened = true;
        }
    }

    if (!opened) {
        m_passwordRequired = error == FPDF_ERR_PASSWORD;
        setStatusText(pdfiumErrorText(error));
        return false;
    }
    //% "Loaded %n page(s)"
    setStatusText(qtTrId("LoadedPageCount", m_pageCount));
    emitDocumentStateChanged();

    return true;
}

void PDFDocument::close()
{
    m_passwordRequired = false;
    if (!m_document && m_source.isEmpty() && m_filePath.isEmpty()) {
        return;
    }

    {
        PDFiumProcessLock pdfiumLock;
        closeDocumentLocked();
    }
    //% "No document open"
    setStatusText(qtTrId("NoDocumentOpen"));
    emitDocumentStateChanged();
}

void PDFDocument::setCurrentPage(int page)
{
    if (!m_document || m_pageCount <= 0) {
        return;
    }

    const int clampedPage = qBound(0, page, m_pageCount - 1);
    if (m_currentPage == clampedPage) {
        return;
    }

    m_currentPage = clampedPage;
    emit currentPageChanged();
    emit currentPageSizeChanged();
}

void PDFDocument::nextPage()
{
    setCurrentPage(m_currentPage + 1);
}

void PDFDocument::previousPage()
{
    setCurrentPage(m_currentPage - 1);
}

QSizeF PDFDocument::pageSize(int page) const
{
    if (!m_document || page < 0 || page >= m_pageSizes.size()) {
        return {};
    }

    return m_pageSizes.at(page);
}

QString PDFDocument::renderFilePath() const
{
    return m_filePath;
}

QByteArray PDFDocument::documentPassword() const
{
    return m_documentPassword;
}

bool PDFDocument::passwordRequired() const
{
    return m_passwordRequired;
}

bool PDFDocument::passwordProtected() const
{
    return m_passwordProtected;
}

bool PDFDocument::allowsPasswordChange() const
{
    return m_document && m_allowsPasswordChange;
}

bool PDFDocument::allowsTextCopy() const
{
    return m_document && m_allowsTextCopy;
}

int PDFDocument::renderRevision() const
{
    return m_revision;
}

int PDFDocument::sourcePageCount() const
{
    return m_sourcePageCount;
}

int PDFDocument::sourcePageIndex(int page) const
{
    if (!m_document
        || page < 0
        || page >= m_displaySourcePages.size()) {
        return -1;
    }
    return m_displaySourcePages.at(page);
}

int PDFDocument::displayPageIndexForSourcePage(int sourcePage) const
{
    if (!m_document
        || sourcePage < 0
        || sourcePage >= m_sourcePageCount) {
        return -1;
    }
    return m_displaySourcePages.indexOf(sourcePage);
}

bool PDFDocument::isTransientBlankPage(int page) const
{
    return m_document
        && page >= 0
        && page < m_displaySourcePages.size()
        && m_displaySourcePages.at(page) < 0;
}

bool PDFDocument::allowsFormFilling() const
{
    return m_document && m_allowsFormFilling;
}

void PDFDocument::closeDocumentLocked()
{
    assertPDFiumProcessLockHeld();
    m_document.reset();
    m_source = QUrl();
    m_filePath.clear();
    m_documentPassword.clear();
    m_passwordRequired = false;
    m_passwordProtected = false;
    m_allowsPasswordChange = false;
    m_allowsTextCopy = false;
    m_sourcePageSizes.clear();
    m_pageSizes.clear();
    m_displaySourcePages.clear();
    m_pageInsertions.clear();
    m_maximumPageWidth = 0.0;
    m_maximumPageHeight = 0.0;
    m_sourcePageCount = 0;
    m_pageCount = 0;
    m_currentPage = 0;
    m_allowsContentEditing = false;
    m_allowsAnnotations = false;
    m_allowsPageAssembly = false;
    m_allowsFormFilling = false;
    ++m_revision;
}

void PDFDocument::setStatusText(const QString &statusText)
{
    if (m_statusText == statusText) {
        return;
    }

    m_statusText = statusText;
    emit statusTextChanged();
}

void PDFDocument::emitDocumentStateChanged()
{
    emit sourceChanged();
    emit pageCountChanged();
    emit currentPageChanged();
    emit loadedChanged();
    emit currentPageSizeChanged();
}

void PDFDocument::setTransientPageStructure(
    const QSet<int> &deletedSourcePages,
    const QVector<PDFPageInsertion> &pageInsertions,
    int currentPage)
{
    if (!m_document) {
        return;
    }

    QVector<int> displaySourcePages;
    QVector<QSizeF> pageSizes;
    displaySourcePages.reserve(m_sourcePageCount + pageInsertions.size());
    pageSizes.reserve(m_sourcePageCount + pageInsertions.size());
    for (int sourcePage = 0; sourcePage < m_sourcePageCount; ++sourcePage) {
        if (deletedSourcePages.contains(sourcePage)) {
            continue;
        }
        displaySourcePages.append(sourcePage);
        pageSizes.append(m_sourcePageSizes.value(sourcePage));
    }

    int previousInsertionPage = -1;
    for (const PDFPageInsertion &insertion : pageInsertions) {
        const bool insertionValid
            = insertion.page > previousInsertionPage
            && insertion.page >= 0
            && insertion.page <= displaySourcePages.size()
            && !insertion.size.isEmpty();
        Q_ASSERT_X(
            insertionValid,
            "PDFDocument::setTransientPageStructure",
            "Page insertions must have sorted, unique, valid display indexes");
        if (!insertionValid) {
            return;
        }
        displaySourcePages.insert(insertion.page, -1);
        pageSizes.insert(insertion.page, insertion.size);
        previousInsertionPage = insertion.page;
    }

    const int nextCurrentPage = pageSizes.isEmpty()
        ? 0
        : qBound(
            0,
            currentPage >= 0 ? currentPage : m_currentPage,
            static_cast<int>(pageSizes.size()) - 1);
    const bool structureChanged
        = m_displaySourcePages != displaySourcePages
        || m_pageInsertions != pageInsertions
        || m_pageSizes != pageSizes;
    if (!structureChanged) {
        if (m_currentPage == nextCurrentPage) {
            return;
        }
        m_currentPage = nextCurrentPage;
        emit currentPageChanged();
        emit currentPageSizeChanged();
        return;
    }
    const int previousCurrentPage = m_currentPage;
    const int previousCurrentSourcePage
        = sourcePageIndex(previousCurrentPage);
    const bool previousCurrentPageWasTransient
        = isTransientBlankPage(previousCurrentPage);
    m_displaySourcePages = std::move(displaySourcePages);
    m_pageInsertions = pageInsertions;
    m_pageSizes = std::move(pageSizes);
    m_pageCount = static_cast<int>(m_pageSizes.size());
    m_currentPage = nextCurrentPage;
    updatePageMetrics();

    emit pageCountChanged();
    if (m_currentPage != previousCurrentPage) {
        emit currentPageChanged();
    }
    emit currentPageSizeChanged();
    const bool currentPageMappingChanged
        = m_currentPage == previousCurrentPage
        && (sourcePageIndex(m_currentPage)
                != previousCurrentSourcePage
            || isTransientBlankPage(m_currentPage)
                != previousCurrentPageWasTransient);
    emit pageStructureChanged(currentPageMappingChanged);
}

void PDFDocument::updatePageMetrics()
{
    m_maximumPageWidth = 0.0;
    m_maximumPageHeight = 0.0;
    for (const QSizeF &size : std::as_const(m_pageSizes)) {
        m_maximumPageWidth = qMax(m_maximumPageWidth, size.width());
        m_maximumPageHeight = qMax(m_maximumPageHeight, size.height());
    }
}
