cmake_minimum_required(VERSION 3.21)

set(TREPDF_VERSION "0.1.0" CACHE STRING "TrePDF application version (major.minor.patch)")
if(NOT TREPDF_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
    message(FATAL_ERROR "TREPDF_VERSION must use the numeric major.minor.patch format")
endif()

project(TrePDF
    VERSION ${TREPDF_VERSION}
    LANGUAGES C CXX
)

option(TREPDF_DEPLOY_RUNTIME "Install Qt, QML and PDF runtime dependencies for distribution" OFF)
option(TREPDF_WINDOWS_SOFTWARE_RENDERING "Use the Qt Quick software renderer on Windows" OFF)
option(TREPDF_MACOS_SOFTWARE_RENDERING "Use the Qt Quick software renderer on macOS" OFF)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(APPLE)
    set(CMAKE_OBJCXX_STANDARD ${CMAKE_CXX_STANDARD})
    set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
    set(CMAKE_OBJCXX_EXTENSIONS OFF)
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

option(TREPDF_BUILD_WEB "Build the isolated browser preview" OFF)
if(TREPDF_BUILD_WEB)
    add_subdirectory(src/web)
    return()
endif()

set(TREPDF_LOCAL_QT_PREFIX "/Users/luongvanhuy/Qt/6.12.0/macos")
set(TREPDF_LOCAL_QT6_DIR "${TREPDF_LOCAL_QT_PREFIX}/lib/cmake/Qt6")
if(NOT IOS AND (NOT Qt6_DIR OR Qt6_DIR MATCHES "-NOTFOUND$") AND EXISTS "${TREPDF_LOCAL_QT6_DIR}/Qt6Config.cmake")
    set(Qt6_DIR "${TREPDF_LOCAL_QT6_DIR}" CACHE PATH "Qt6 package configuration directory" FORCE)
    list(PREPEND CMAKE_PREFIX_PATH "${TREPDF_LOCAL_QT_PREFIX}")
endif()

set(TREPDF_LOCAL_PDFIUM_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/pdfium")
if(NOT IOS AND (NOT PDFium_ROOT OR PDFium_ROOT MATCHES "-NOTFOUND$") AND EXISTS "${TREPDF_LOCAL_PDFIUM_ROOT}/include/fpdfview.h")
    set(PDFium_ROOT "${TREPDF_LOCAL_PDFIUM_ROOT}" CACHE PATH "PDFium installation prefix" FORCE)
endif()

set(TREPDF_LOCAL_QPDF_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/qpdf")
if(NOT QPDF_ROOT OR QPDF_ROOT MATCHES "-NOTFOUND$")
    if(DEFINED ENV{QPDF_ROOT} AND NOT "$ENV{QPDF_ROOT}" STREQUAL "")
        set(QPDF_ROOT "$ENV{QPDF_ROOT}" CACHE PATH "Prebuilt qpdf installation prefix" FORCE)
    elseif(NOT IOS)
        set(QPDF_ROOT "${TREPDF_LOCAL_QPDF_ROOT}" CACHE PATH "Prebuilt qpdf installation prefix" FORCE)
    endif()
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS
    LinguistTools
    Network
    Qml
    Quick
    QuickControls2
)
qt_standard_project_setup(
    REQUIRES 6.8
    I18N_SOURCE_LANGUAGE en
    I18N_TRANSLATED_LANGUAGES vi en hr th fr de es pt_BR ja zh_CN ko id
)

set(TREPDF_ATOMIC_SAVE_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/src/PDFAtomicSaveFile.cpp")
if(APPLE AND NOT IOS)
    enable_language(OBJCXX)
    find_library(TREPDF_WEBKIT WebKit REQUIRED)
    find_library(TREPDF_APPKIT AppKit REQUIRED)
    set(TREPDF_HTML_RENDERER "${CMAKE_CURRENT_SOURCE_DIR}/src/HtmlToPdfRenderer_mac.mm")
    set_source_files_properties(${TREPDF_HTML_RENDERER} PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    find_library(TREPDF_ATOMIC_SAVE_FRAMEWORK Foundation REQUIRED)
    set(TREPDF_ATOMIC_SAVE_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/src/PDFAtomicSaveFile_mac.mm")
elseif(WIN32)
    include(TrePDFWebView2)
    find_package(Qt6 REQUIRED COMPONENTS Concurrent)
    add_library(trepdf_html_renderer STATIC src/HtmlToPdfRenderer_win.cpp)
    target_compile_definitions(trepdf_html_renderer PRIVATE NOMINMAX)
    target_link_libraries(trepdf_html_renderer PRIVATE WebView2::Loader Qt6::Concurrent ole32 shlwapi)
    set(TREPDF_HTML_LIBRARIES trepdf_html_renderer)
endif()
if(WIN32 OR (APPLE AND NOT IOS))
    set(TREPDF_HTML_DOWNLOAD "${CMAKE_CURRENT_SOURCE_DIR}/src/HtmlPageDownload.cpp")
endif()

# Share the Qt-specific implementation between the application and its tests.
set(TREPDF_ACROFORM_CANONICALIZER_SOURCE
    "${CMAKE_CURRENT_SOURCE_DIR}/src/PDFAcroFormCanonicalizer.cpp"
)
if(Qt6_VERSION VERSION_LESS "6.9.0")
    set(TREPDF_ACROFORM_CANONICALIZER_SOURCE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/6.8/PDFAcroFormCanonicalizer.cpp"
    )
endif()

if(IOS AND (NOT PDFium_ROOT OR NOT QPDF_ROOT))
    message(FATAL_ERROR "iOS needs its own PDFium_ROOT and QPDF_ROOT; run scripts/ci/prepare_ios_dependencies.py")
endif()
find_package(PDFium REQUIRED)
find_package(QPDF REQUIRED)
if(NOT IOS)
    find_package(TrePDFOCR REQUIRED)
endif()

# Keep third-party build options local and the backend free of extra runtime
# libraries. The vendored 1.2.4 source makes first-time/offline builds identical.
function(trepdf_add_spreadsheet_backend)
    set(BUILD_SHARED_LIBS OFF)
    set(BUILD_TESTS OFF)
    set(BUILD_EXAMPLES OFF)
    set(BUILD_FUZZERS OFF)
    set(USE_SYSTEM_MINIZIP OFF)
    set(USE_STANDARD_TMPFILE OFF)
    set(USE_OPENSSL_MD5 OFF)
    set(USE_MEM_FILE OFF)
    set(USE_FMEMOPEN OFF)
    set(USE_DTOA_LIBRARY ON)
    add_subdirectory(third_party/libxlsxwriter EXCLUDE_FROM_ALL)
    set_target_properties(xlsxwriter PROPERTIES
        AUTOMOC OFF
        AUTOUIC OFF
    )
    add_library(Libxlsxwriter::Libxlsxwriter ALIAS xlsxwriter)
endfunction()
trepdf_add_spreadsheet_backend()

file(GLOB_RECURSE TREPDF_BUNDLED_FONT_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/assets/fonts/*.otf"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/assets/fonts/*.OTF"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/assets/fonts/*.ttc"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/assets/fonts/*.TTC"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/assets/fonts/*.ttf"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/assets/fonts/*.TTF"
)

find_package(ZLIB REQUIRED)
qt_add_library(trepdf_password_writer STATIC
    src/PDFPasswordWriter.cpp
    src/PDFPasswordWriter.h
    src/PDFOpenTypeFontWriter.cpp
    src/PDFOpenTypeFontWriter.h
    src/PDFImageFormResources.cpp
    src/PDFImageFormResources.h
)
target_link_libraries(trepdf_password_writer PRIVATE QPDF::QPDF Qt6::Core ZLIB::ZLIB)

qt_add_library(trepdf_font_archive STATIC
    third_party/libxlsxwriter/third_party/minizip/unzip.c
    third_party/libxlsxwriter/third_party/minizip/ioapi.c
)
set_target_properties(trepdf_font_archive PROPERTIES AUTOMOC OFF AUTOUIC OFF)
target_include_directories(trepdf_font_archive PUBLIC
    third_party/libxlsxwriter/third_party/minizip
)
# The public minizip headers include zlib.h, so consumers need its include path.
target_link_libraries(trepdf_font_archive PUBLIC ZLIB::ZLIB)

qt_add_library(trepdf_ocr_languages STATIC
    src/OCRLanguageManager.cpp
    src/OCRLanguageManager.h
)
target_include_directories(trepdf_ocr_languages PUBLIC src)
target_link_libraries(trepdf_ocr_languages PUBLIC Qt6::Core Qt6::QmlIntegration PRIVATE Qt6::Network)
if(NOT IOS)
    target_compile_definitions(trepdf_ocr_languages PRIVATE
        TREPDF_OCR_TESSDATA_DIR="${TREPDF_OCR_DATA_DIR}"
    )
endif()
qt_add_resources(trepdf_ocr_languages "trepdf_ocr_languages_catalog"
    PREFIX "/ocr"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/src"
    FILES src/ocr-languages.json
)

qt_add_library(trepdf_ocr_pipeline STATIC
    src/PDFOCRPipeline.cpp
    src/PDFOCRPipeline.h
)
target_link_libraries(trepdf_ocr_pipeline PRIVATE Qt6::Gui PDFium::PDFium QPDF::QPDF trepdf_ocr_languages)
if(NOT IOS)
    target_compile_definitions(trepdf_ocr_pipeline PUBLIC TREPDF_HAS_OCR=1)
    target_link_libraries(trepdf_ocr_pipeline PRIVATE Tesseract::Tesseract)
endif()
if(WIN32)
    target_compile_definitions(trepdf_ocr_pipeline PRIVATE NOMINMAX)
endif()

qt_add_executable(trepdf
    src/main.cpp
)
target_compile_definitions(trepdf PRIVATE TREPDF_VERSION="${PROJECT_VERSION}")
if(WIN32)
    # Windows min/max macros conflict with standard C++ calls, including in
    # generated QML type registration and MOC sources.
    target_compile_definitions(trepdf PRIVATE NOMINMAX)
    if(TREPDF_WINDOWS_SOFTWARE_RENDERING)
        set_property(SOURCE src/main.cpp APPEND PROPERTY COMPILE_DEFINITIONS TREPDF_WINDOWS_SOFTWARE_RENDERING)
    endif()
endif()

if(MINGW AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    # The save writer's debug build exceeds the standard COFF section limit.
    set_property(SOURCE src/PDFSaveWriter.cpp APPEND PROPERTY COMPILE_OPTIONS "-Wa,-mbig-obj")
endif()

qt_add_resources(trepdf "trepdf_app_icon"
    PREFIX "/trepdf/branding"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/src/assets/branding"
    FILES src/assets/branding/TrePDF-icon-512.png
)

if(WIN32 OR (APPLE AND NOT IOS))
    set(TREPDF_DESKTOP_APP_NAME "Tre PDF")
    set_target_properties(trepdf PROPERTIES OUTPUT_NAME "${TREPDF_DESKTOP_APP_NAME}")
endif()

set(TREPDF_DEFAULT_UI_LANGUAGE "vi")
if(APPLE AND NOT IOS)
    option(TREPDF_MAC_APP_STORE "Build TrePDF for the Mac App Store" OFF)
    if(TREPDF_MACOS_SOFTWARE_RENDERING)
        set_property(SOURCE src/main.cpp APPEND PROPERTY COMPILE_DEFINITIONS TREPDF_MACOS_SOFTWARE_RENDERING)
    endif()
    if(TREPDF_MAC_APP_STORE)
        set(TREPDF_DEFAULT_UI_LANGUAGE "en")
    endif()
    set(TREPDF_MACOS_BUNDLE_ID "com.trebase.trepdf")
    set(TREPDF_MACOS_ICON "${CMAKE_CURRENT_SOURCE_DIR}/src/assets/branding/TrePDF.icns")
    set_source_files_properties("${TREPDF_MACOS_ICON}" PROPERTIES
        MACOSX_PACKAGE_LOCATION "Resources"
    )
    target_sources(trepdf PRIVATE "${TREPDF_MACOS_ICON}")
    set_target_properties(trepdf PROPERTIES
        MACOSX_BUNDLE_GUI_IDENTIFIER "${TREPDF_MACOS_BUNDLE_ID}"
        XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${TREPDF_MACOS_BUNDLE_ID}"
        MACOSX_BUNDLE_BUNDLE_NAME "${TREPDF_DESKTOP_APP_NAME}"
        MACOSX_BUNDLE_ICON_FILE "TrePDF.icns"
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/cmake/TrePDFInfo.plist.in"
    )
elseif(WIN32)
    enable_language(RC)
    configure_file(
        src/assets/branding/TrePDF.rc.in
        "${CMAKE_CURRENT_BINARY_DIR}/TrePDF.rc"
        @ONLY
    )
    # Keep C++ dependency include paths/definitions away from windres: its
    # preprocessor can split include paths containing spaces even with temp files.
    add_library(trepdf_windows_resources OBJECT "${CMAKE_CURRENT_BINARY_DIR}/TrePDF.rc")
    set_target_properties(trepdf_windows_resources PROPERTIES AUTOMOC OFF AUTOUIC OFF)
    if(MINGW AND CMAKE_HOST_WIN32)
        # windres' default pipe invokes a shell that splits compiler paths
        # containing spaces (for example, CLion's bundled MinGW directory).
        set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/TrePDF.rc" PROPERTIES
            COMPILE_OPTIONS "--use-temp-file"
        )
    endif()
    target_sources(trepdf PRIVATE $<TARGET_OBJECTS:trepdf_windows_resources>)
endif()

set_property(SOURCE src/main.cpp APPEND PROPERTY COMPILE_DEFINITIONS
    TREPDF_DEFAULT_UI_LANGUAGE="${TREPDF_DEFAULT_UI_LANGUAGE}"
)

if(WIN32)
    set(TREPDF_EDIT_OVERLAY_QML src/Components/Windows/EditOverlay.qml)
else()
    set(TREPDF_EDIT_OVERLAY_QML src/Components/EditOverlay.qml)
endif()

set(TREPDF_PLATFORM_QML
    src/Components/ios/DialogMetrics.qml
    src/Components/ios/DocumentAccess.qml
    src/Components/ios/DocumentInput.qml
    src/Components/ios/HorizontalControlViewport.qml
    src/Components/ios/PlatformFileDialog.qml
    src/Components/ios/WindowMetrics.qml
)
set(TREPDF_IOS_QML)
foreach(TREPDF_PLATFORM_COMPONENT IN LISTS TREPDF_PLATFORM_QML)
    get_filename_component(TREPDF_COMPONENT_NAME "${TREPDF_PLATFORM_COMPONENT}" NAME)
    list(APPEND TREPDF_IOS_QML "src/Components/ios/+ios/${TREPDF_COMPONENT_NAME}")
endforeach()
# Selectors override these URLs at runtime, not by registering a second QML type.
set_source_files_properties(${TREPDF_IOS_QML} PROPERTIES QT_QML_SKIP_QMLDIR_ENTRY TRUE)
if(IOS)
    set(TREPDF_PLATFORM_SERVICE src/ios/PlatformService.cpp)
    target_compile_definitions(trepdf PRIVATE TREPDF_PDFIUM_NO_JAVASCRIPT)
else()
    set(TREPDF_PLATFORM_SERVICE src/platform/PlatformService.cpp)
endif()

qt_add_qml_module(trepdf
    URI TrePDF
    SOURCES
        src/platform/PlatformService.h
        ${TREPDF_PLATFORM_SERVICE}
        src/ApplicationFonts.cpp
        src/ApplicationFonts.h
        src/WindowsSystemFonts.cpp
        src/WindowsSystemFonts.h
        src/FontDownloadService.cpp
        src/FontDownloadService.h
        src/IFontProvider.h
        src/ReviewedCtanFonts.h
        src/PDFFontAliases.cpp
        src/PDFFontAliases.h
        src/PDFUnicodeFont.h
        src/GoogleFontsProvider.cpp
        src/GoogleFontsProvider.h
        src/CtanFontProvider.cpp
        src/CtanFontProvider.h
        src/FontSourceProvider.cpp
        src/FontSourceProvider.h
        src/DraftImageItem.cpp
        src/DraftImageItem.h
        src/ShearedTextSlices.cpp
        src/ShearedTextSlices.h
        src/FormFieldLayer.cpp
        src/FormFieldLayer.h
        src/LibxlsxwriterWorkbook.cpp
        ${TREPDF_ACROFORM_CANONICALIZER_SOURCE}
        src/PDFAcroFormCanonicalizer.h
        src/PDFAcroFormWriter.cpp
        src/PDFAcroFormWriter.h
        src/PDFAnnotationUtils.cpp
        src/PDFAnnotationUtils.h
        src/PDFCommentAnnotation.h
        src/PDFStampPresets.h
        src/PDFDocument.cpp
        src/PDFDocument.h
        src/PDFFileOpenHandler.cpp
        src/PDFFileOpenHandler.h
        src/PDFEditController.cpp
        src/PDFEditController.h
        src/PDFEditControllerCandidates.cpp
        src/PDFEditControllerAnnotationScan.cpp
        src/PDFEditControllerText.cpp
        src/PDFEditControllerVirtualSpaces.cpp
        src/PDFEditControllerComments.cpp
        src/PDFEditControllerClipboard.cpp
        src/PDFEditControllerGeometry.cpp
        src/PDFEditControllerTable.cpp
        src/PDFEditControllerTableEditor.cpp
        src/PDFTableCellFormat.h
        src/PDFTableCellLayout.h
        src/PDFTableCellMetadata.h
        src/PDFEditControllerHeaderText.cpp
        src/PDFEditControllerHeaderSync.cpp
        src/PDFHeaderMetadata.h
        src/PDFEditControllerDrafts.cpp
        src/PDFEditControllerSave.cpp
        src/PDFEditControllerWebLinks.cpp
        src/PDFEditControllerManualLinks.cpp
        src/PDFEditControllerWatermarks.cpp
        src/PDFWatermark.cpp
        src/PDFWatermark.h
        src/PDFWebLinkScanner.cpp
        src/PDFWebLinkScanner.h
        src/PDFEditControllerSupport.cpp
        src/PDFEditController_p.h
        src/PDFExcelExportController.cpp
        src/PDFExcelExportController.h
        src/PDFOCRController.cpp
        src/PDFOCRController.h
        src/PDFMergeController.cpp
        src/PDFMergeController.h
        src/HtmlToPdfController.cpp
        src/HtmlToPdfController.h
        src/HtmlPrintPreparation.h
        src/HtmlToPdfRenderer.h
        ${TREPDF_HTML_RENDERER}
        ${TREPDF_HTML_DOWNLOAD}
        src/PDFSplitController.cpp
        src/PDFSplitController.h
        src/PDFFormController.cpp
        src/PDFFormController.h
        src/PDFFormAppearance.h
        src/PDFFormDesignerController.cpp
        src/PDFFormDesignerController.h
        src/PDFFormView.cpp
        src/PDFFormView.h
        src/PDFFormWorker.cpp
        src/PDFFormWorker.h
        src/PDFSaveWriter.cpp
        src/PDFSaveWriter.h
        ${TREPDF_ATOMIC_SAVE_SOURCE}
        src/PDFAtomicSaveFile.h
        src/PDFShapeUtils.h
        src/PDFSourceImageGeometry.h
        src/PDFSourceTextGeometry.h
        src/PDFSearchController.cpp
        src/PDFSearchController.h
        src/PDFTextSelectionController.cpp
        src/PDFTextSelectionController.h
        src/PDFTextSelectionItem.cpp
        src/PDFTextSelectionItem.h
        src/PDFTabModel.cpp
        src/PDFTabModel.h
        src/PDFTableExtractor.cpp
        src/PDFTableExtractor.h
        src/PDFTableLayout.h
        src/PDFTableSymbolMapping.h
        src/PDFiumSynchronization.h
        src/PDFiumDocument.cpp
        src/PDFiumDocument.h
        src/PDFWidgetAnnotationSuppression.cpp
        src/PDFWidgetAnnotationSuppression.h
        src/PDFPageItem.cpp
        src/PDFPageItem.h
        src/PDFRasterBudget.cpp
        src/PDFRasterBudget.h
        src/PDFRasterPlan.h
        src/SpreadsheetWorkbook.h
        src/SignatureLibrary.cpp
        src/SignatureLibrary.h
        src/UserFontManager.cpp
        src/UserFontManager.h
        src/ApplicationLanguage.h
    QML_FILES
        src/Main.qml
        src/Components/AppRibbon.qml
        src/Components/LanguageMenuButton.qml
        src/Components/InformationRibbon.qml
        src/Components/AppTheme.qml
        src/Components/ShearedTextView.qml
        src/Components/platform/AppWindow.qml
        src/Components/DocumentTabs.qml
        src/Components/DocumentEmptyState.qml
        src/Components/ReaderModes.qml
        src/Components/RibbonTabStrip.qml
        src/Components/RibbonSurface.qml
        src/Components/ViewRibbonTools.qml
        ${TREPDF_PLATFORM_QML}
        ${TREPDF_IOS_QML}
        src/Components/CombFieldOptionsPanel.qml
        src/Components/CommentPanel.qml
        src/Components/CommentDrawingView.qml
        src/Components/CommentRibbon.qml
        src/Components/DocumentView.qml
        src/Components/DocumentTabBar.qml
        src/Components/DocumentWorkspace.qml
        src/Components/PageThumbnailPanel.qml
        src/Components/DrawingCommentPropertiesPanel.qml
        src/Components/ImagePropertiesPanel.qml
        src/Components/HeaderTextPanel.qml
        src/Components/HeaderSyncPanel.qml
        src/Components/HeaderTextPlacement.qml
        src/Components/HeaderTextOverlay.qml
        src/Components/HeaderImagePlacement.qml
        src/Components/HeaderImageOverlay.qml
        src/Components/HeaderImagePanel.qml
        src/Components/HeaderPageNumberPlacement.qml
        src/Components/HeaderPageNumberOverlay.qml
        src/Components/HeaderPageNumberPanel.qml
        src/Components/DropdownOptionsPanel.qml
        ${TREPDF_EDIT_OVERLAY_QML}
        src/Components/EditRibbon.qml
        src/Components/EditRibbonTools.qml
        src/Components/ExportRibbon.qml
        src/Components/OCRPanel.qml
        src/Components/OCRLanguageDialog.qml
        src/Components/FormChoiceOverlay.qml
        src/Components/FormRibbon.qml
        src/Components/FormTextFieldOverlay.qml
        src/Components/InkDrawingView.qml
        src/Components/OrangeButton.qml
        src/Components/HelpToolTip.qml
        src/Components/PageDisplayControl.qml
        src/Components/PageLayoutDelegate.qml
        src/Components/PageInteractionOverlay.qml
        src/Components/WebLinkDraftLayer.qml
        src/Components/ManualLinkLayer.qml
        src/Components/LinkPropertiesDialog.qml
        src/Components/PdfPageDelegate.qml
        src/Components/RadioButtonOptionsPanel.qml
        src/Components/ReaderControlBar.qml
        src/Components/RibbonButton.qml
        src/Components/RibbonGroup.qml
        src/Components/RibbonTabButton.qml
        src/Components/ShapeDraftView.qml
        src/Components/TableCellEditing.qml
        src/Components/TableCellEditor.qml
        src/Components/TableCellPanel.qml
        src/Components/SignRibbon.qml
        src/Components/ProtectRibbon.qml
        src/Components/SetPasswordDialog.qml
        src/Components/WatermarkDialog.qml
        src/Components/MergePdfDialog.qml
        src/Components/HtmlToPdfDialog.qml
        src/Components/SplitPdfDialog.qml
        src/Components/SignatureDialog.qml
        src/Components/FontSettingsDialog.qml
        src/Components/SearchHighlightLayer.qml
        src/Components/SearchRibbonControl.qml
        src/Components/SquigglyLine.qml
        src/Components/StampView.qml
        src/Components/TextFieldOptionsPanel.qml
        src/Components/TextFormatPanel.qml
        src/Components/ViewRibbon.qml
    RESOURCES
        src/assets/icons/add-page.svg
        src/assets/icons/add.svg
        src/assets/icons/align-center.svg
        src/assets/icons/align-justify.svg
        src/assets/icons/align-left.svg
        src/assets/icons/align-right.svg
        src/assets/icons/arrow.svg
        src/assets/icons/bold-text.svg
        src/assets/icons/cancel.svg
        src/assets/icons/copy-image.svg
        src/assets/icons/calendar-days.svg
        src/assets/icons/chevron-left.svg
        src/assets/icons/chevron-right.svg
        src/assets/icons/comb-field.svg
        src/assets/icons/comment.svg
        src/assets/icons/delete-page.svg
        src/assets/icons/merge-pdf.svg
        src/assets/icons/split-pdf.svg
        src/assets/icons/diamond.svg
        src/assets/icons/down.svg
        src/assets/icons/dropdown-menu.svg
        src/assets/icons/edit-text.svg
        src/assets/icons/folder-open.svg
        src/assets/icons/globe.svg
        src/assets/icons/highlight.svg
        src/assets/icons/image-plus.svg
        src/assets/icons/italic-font.svg
        src/assets/icons/line.svg
        src/assets/icons/link-2.svg
        src/assets/icons/list-box.svg
        src/assets/icons/maximize-2.svg
        src/assets/icons/mouse-pointer-2.svg
        src/assets/icons/mouse-pointer-filled-orange.svg
        src/assets/icons/oval.svg
        src/assets/icons/page-continuous-facing.svg
        src/assets/icons/page-continuous.svg
        src/assets/icons/page-facing.svg
        src/assets/icons/page-separate-cover.svg
        src/assets/icons/page-single.svg
        src/assets/icons/page-split-horizontal.svg
        src/assets/icons/page-split-vertical.svg
        src/assets/icons/panel-left.svg
        src/assets/icons/pen-line.svg
        src/assets/icons/pencil.svg
        src/assets/icons/polygon.svg
        src/assets/icons/polyline.svg
        src/assets/icons/radio.svg
        src/assets/icons/rectangle.svg
        src/assets/icons/redo-2.svg
        src/assets/icons/remove-text.svg
        src/assets/icons/rotate-ccw.svg
        src/assets/icons/rotate-cw.svg
        src/assets/icons/save.svg
        src/assets/icons/search.svg
        src/assets/icons/send.svg
        src/assets/icons/shapes.svg
        src/assets/icons/table.svg
        src/assets/icons/shield-check.svg
        src/assets/icons/signature.svg
        src/assets/icons/square-check-big.svg
        src/assets/icons/spreadsheet.svg
        src/assets/icons/squiggly.svg
        src/assets/icons/stamp.svg
        src/assets/icons/strikethrough.svg
        src/assets/icons/triangle.svg
        src/assets/icons/text-input.svg
        src/assets/icons/type.svg
        src/assets/icons/underline.svg
        src/assets/icons/underline-text.svg
        src/assets/icons/undo-2.svg
        src/assets/icons/zoom-in.svg
        src/assets/icons/zoom-out.svg
)

qt_add_resources(trepdf "trepdf_font_catalog"
    PREFIX "/trepdf/font-catalog"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/src/assets/fonts"
    FILES
        src/assets/fonts/ctan-catalog.json
        src/assets/fonts/fontsource-catalog.json
)

if(TREPDF_BUNDLED_FONT_FILES)
    qt_add_resources(trepdf "trepdf_fonts"
        PREFIX "/trepdf/fonts"
        BASE "${CMAKE_CURRENT_SOURCE_DIR}/src/assets/fonts"
        FILES ${TREPDF_BUNDLED_FONT_FILES}
    )
endif()

# Qt 6.8 and 6.9 require this flag for ID-based catalogs; Qt 6.10 deprecated it.
set(TREPDF_LRELEASE_OPTIONS)
if(Qt6_VERSION VERSION_LESS 6.10)
    set(TREPDF_LRELEASE_OPTIONS -idbased)
endif()

qt_generate_foreign_qml_types(trepdf_ocr_languages trepdf)

set_property(TARGET trepdf APPEND PROPERTY QT_EXCLUDE_SOURCES_FROM_TRANSLATION
    "*/HtmlToPdfRenderer_mac.mm")
qt_add_translations(trepdf
    SOURCE_TARGETS trepdf trepdf_ocr_pipeline trepdf_ocr_languages
    # Keep iPad-only messages when updating the shared catalog from macOS.
    SOURCES src/ios/IOSDocumentAccess.mm src/ios/PlatformService.cpp
    TS_FILE_BASE qml
    TS_FILE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/i18n"
    RESOURCE_PREFIX "/qt/qml/TrePDF/src/i18n"
    NO_GENERATE_PLURALS_TS_FILE
    LRELEASE_OPTIONS ${TREPDF_LRELEASE_OPTIONS}
)

target_include_directories(trepdf
    PRIVATE
        src
        src/platform
        "${CMAKE_CURRENT_BINARY_DIR}"
)

target_link_libraries(trepdf
    PRIVATE
        Qt6::Qml
        Qt6::Network
        trepdf_font_archive
        ${TREPDF_ATOMIC_SAVE_FRAMEWORK}
        ${TREPDF_HTML_LIBRARIES}
        ${TREPDF_WEBKIT}
        ${TREPDF_APPKIT}
        trepdf_password_writer
        trepdf_ocr_pipeline
        trepdf_ocr_languages
        Qt6::QmlIntegration
        Qt6::Quick
        Qt6::QuickControls2
        PDFium::PDFium
        QPDF::QPDF
        Libxlsxwriter::Libxlsxwriter
)

if(NOT IOS)
    if(APPLE)
        set(TREPDF_OCR_RUNTIME_DATA "$<TARGET_BUNDLE_DIR:trepdf>/Contents/Resources/tessdata")
        install(DIRECTORY "${TREPDF_OCR_DATA_DIR}/" DESTINATION "${TREPDF_DESKTOP_APP_NAME}.app/Contents/Resources/tessdata")
        install(DIRECTORY "${OCR_ROOT}/licenses/" DESTINATION "${TREPDF_DESKTOP_APP_NAME}.app/Contents/Resources/licenses/ocr")
    else()
        set(TREPDF_OCR_RUNTIME_DATA "$<TARGET_FILE_DIR:trepdf>/tessdata")
        install(DIRECTORY "${TREPDF_OCR_DATA_DIR}/" DESTINATION "${CMAKE_INSTALL_BINDIR}/tessdata")
        install(DIRECTORY "${OCR_ROOT}/licenses/" DESTINATION "${CMAKE_INSTALL_DATADIR}/trepdf/licenses/ocr")
    endif()
    add_custom_command(TARGET trepdf POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${TREPDF_OCR_DATA_DIR}" "${TREPDF_OCR_RUNTIME_DATA}"
        VERBATIM
    )
endif()

set_target_properties(trepdf PROPERTIES
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    WIN32_EXECUTABLE TRUE
)

if(WIN32)
    trepdf_copy_webview_loader(trepdf)
    target_link_libraries(trepdf PRIVATE dwrite)
endif()

if(APPLE)
    find_library(TREPDF_CORE_FOUNDATION_FRAMEWORK CoreFoundation REQUIRED)
    find_library(TREPDF_CORE_TEXT_FRAMEWORK CoreText REQUIRED)
    target_link_libraries(trepdf
        PRIVATE
            "${TREPDF_CORE_FOUNDATION_FRAMEWORK}"
            "${TREPDF_CORE_TEXT_FRAMEWORK}"
    )

endif()

if(APPLE AND NOT IOS)
    get_target_property(TREPDF_PDFIUM_LIBRARY PDFium::PDFium IMPORTED_LOCATION)
    get_target_property(TREPDF_QPDF_LIBRARY QPDF::QPDF IMPORTED_LOCATION)
    set_target_properties(trepdf PROPERTIES
        BUILD_RPATH "@executable_path/../Frameworks"
        INSTALL_RPATH "@executable_path/../Frameworks"
    )
    add_custom_command(TARGET trepdf POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_BUNDLE_DIR:trepdf>/Contents/Frameworks"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${TREPDF_PDFIUM_LIBRARY}"
            "$<TARGET_BUNDLE_DIR:trepdf>/Contents/Frameworks/libpdfium.dylib"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${TREPDF_QPDF_LIBRARY}"
            "$<TARGET_BUNDLE_DIR:trepdf>/Contents/Frameworks/libqpdf.dylib"
        COMMAND install_name_tool -change ./libpdfium.dylib @rpath/libpdfium.dylib "$<TARGET_FILE:trepdf>"
        VERBATIM
    )
endif()

if(IOS)
    if(NOT CMAKE_GENERATOR STREQUAL "Xcode")
        message(FATAL_ERROR "Use the Xcode generator for iOS framework embedding and signing")
    endif()
    enable_language(OBJCXX)
    set(TREPDF_IOS_BUNDLE_ID "com.treoffice.trepdf" CACHE STRING "iPad application bundle identifier")
    set(TREPDF_IOS_TEAM_ID "" CACHE STRING "Apple development team ID for device signing")
    set(TREPDF_IOS_LICENSE_DIR "" CACHE PATH "Third-party notices prepared for iPad")
    if(TREPDF_IOS_LICENSE_DIR)
        file(GLOB_RECURSE TREPDF_IOS_LICENSES CONFIGURE_DEPENDS "${TREPDF_IOS_LICENSE_DIR}/*")
        foreach(TREPDF_LICENSE IN LISTS TREPDF_IOS_LICENSES)
            file(RELATIVE_PATH TREPDF_LICENSE_RELATIVE "${TREPDF_IOS_LICENSE_DIR}" "${TREPDF_LICENSE}")
            get_filename_component(TREPDF_LICENSE_SUBDIR "${TREPDF_LICENSE_RELATIVE}" DIRECTORY)
            set_source_files_properties("${TREPDF_LICENSE}" PROPERTIES
                MACOSX_PACKAGE_LOCATION "Resources/licenses/${TREPDF_LICENSE_SUBDIR}")
        endforeach()
        target_sources(trepdf PRIVATE ${TREPDF_IOS_LICENSES})
    endif()
    set_source_files_properties(third_party/libxlsxwriter/License.txt PROPERTIES
        MACOSX_PACKAGE_LOCATION "Resources/licenses/libxlsxwriter")
    target_sources(trepdf PRIVATE third_party/libxlsxwriter/License.txt)
    target_sources(trepdf PRIVATE src/ios/IOSDocumentAccess.h src/ios/IOSDocumentAccess.mm)
    set_source_files_properties(src/ios/IOSDocumentAccess.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    find_library(TREPDF_UIKIT_FRAMEWORK UIKit REQUIRED)
    find_library(TREPDF_UTI_FRAMEWORK UniformTypeIdentifiers REQUIRED)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Svg)
    target_link_libraries(trepdf PRIVATE
        "${TREPDF_UIKIT_FRAMEWORK}" "${TREPDF_UTI_FRAMEWORK}" Qt6::Svg)
    set(TREPDF_IOS_ASSETS "${CMAKE_CURRENT_SOURCE_DIR}/platform/ios/Assets.xcassets")
    target_sources(trepdf PRIVATE "${TREPDF_IOS_ASSETS}")
    set_source_files_properties("${TREPDF_IOS_ASSETS}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(trepdf PROPERTIES
        MACOSX_BUNDLE_GUI_IDENTIFIER "${TREPDF_IOS_BUNDLE_ID}"
        MACOSX_BUNDLE_BUNDLE_NAME "TrePDF"
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/platform/ios/Info.plist.in"
        XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${TREPDF_IOS_BUNDLE_ID}"
        XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "2"
        XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME "AppIcon"
        XCODE_ATTRIBUTE_CODE_SIGN_STYLE "Automatic"
        XCODE_ATTRIBUTE_ENABLE_BITCODE "NO"
        XCODE_ATTRIBUTE_SUPPORTS_MACCATALYST "NO"
        XCODE_ATTRIBUTE_SUPPORTS_MAC_DESIGNED_FOR_IPHONE_IPAD "NO"
        XCODE_ATTRIBUTE_LD_RUNPATH_SEARCH_PATHS "@executable_path/Frameworks"
        BUILD_RPATH "@executable_path/Frameworks"
        INSTALL_RPATH "@executable_path/Frameworks"
        XCODE_EMBED_FRAMEWORKS "${PDFium_FRAMEWORK}"
        XCODE_EMBED_FRAMEWORKS_CODE_SIGN_ON_COPY YES
        XCODE_EMBED_FRAMEWORKS_REMOVE_HEADERS_ON_COPY YES
    )
    if(TREPDF_IOS_TEAM_ID)
        set_target_properties(trepdf PROPERTIES XCODE_ATTRIBUTE_DEVELOPMENT_TEAM "${TREPDF_IOS_TEAM_ID}")
    endif()
endif()

include(CTest)
if(WIN32 AND NOT TREPDF_DEPLOY_RUNTIME)
    include(TrePDFWindowsRuntime)
    trepdf_deploy_windows_runtime(trepdf)
endif()

if(BUILD_TESTING AND NOT IOS)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
    add_subdirectory(tests)
endif()

include(GNUInstallDirs)
if(WIN32)
    install(FILES "$<TARGET_FILE:WebView2::Loader>" DESTINATION "${CMAKE_INSTALL_BINDIR}")
    install(FILES "${webview2_SOURCE_DIR}/LICENSE.txt" "${webview2_SOURCE_DIR}/NOTICE.txt"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/trepdf/licenses/webview2")
endif()
install(TARGETS trepdf
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

if(TREPDF_DEPLOY_RUNTIME AND NOT IOS)
    # The QML ribbon uses SVG icons. Linking the module also makes macdeployqt
    # include its image-format plugin in the installed app bundle.
    find_package(Qt6 6.8 REQUIRED COMPONENTS Svg)
    target_link_libraries(trepdf PRIVATE Qt6::Svg)

    if(WIN32)
        # windeployqt only handles Qt dependencies. Copy the PDF packages' DLLs
        # alongside the executable, keeping Qt's matching compiler runtime.
        set(TREPDF_PDF_RUNTIME_LIBRARIES)
        foreach(TREPDF_PDF_DEPENDENCY IN ITEMS PDFium::PDFium QPDF::QPDF)
            get_target_property(TREPDF_PDF_RUNTIME_LIBRARY ${TREPDF_PDF_DEPENDENCY} IMPORTED_LOCATION)
            get_filename_component(TREPDF_PDF_RUNTIME_DIRECTORY "${TREPDF_PDF_RUNTIME_LIBRARY}" DIRECTORY)
            file(GLOB TREPDF_PDF_PACKAGE_LIBRARIES "${TREPDF_PDF_RUNTIME_DIRECTORY}/*.dll")
            list(APPEND TREPDF_PDF_RUNTIME_LIBRARIES
                "${TREPDF_PDF_RUNTIME_LIBRARY}" ${TREPDF_PDF_PACKAGE_LIBRARIES})
        endforeach()
        list(REMOVE_DUPLICATES TREPDF_PDF_RUNTIME_LIBRARIES)
        list(FILTER TREPDF_PDF_RUNTIME_LIBRARIES EXCLUDE REGEX
            "/(libgcc_s_[^/]+|libstdc\\+\\+-6|libwinpthread-1)\\.dll$")
        install(FILES ${TREPDF_PDF_RUNTIME_LIBRARIES} DESTINATION ${CMAKE_INSTALL_BINDIR})
    endif()

    set(TREPDF_DEPLOY_PLUGIN_OPTIONS)
    if(TREPDF_MAC_APP_STORE)
        list(APPEND TREPDF_DEPLOY_PLUGIN_OPTIONS DEPLOY_TOOL_OPTIONS -appstore-compliant)
    endif()
    if(NOT APPLE AND Qt6_VERSION VERSION_GREATER_EQUAL 6.10)
        # Keep SVG readers and the headless CI smoke-test platform even when
        # the linker removes unused direct QtSvg references.
        list(APPEND TREPDF_DEPLOY_PLUGIN_OPTIONS
            INCLUDE_PLUGINS qsvg qsvgicon qoffscreen)
    endif()
    if(APPLE AND Qt6_VERSION VERSION_LESS 6.9 AND QT6_IS_SHARED_LIBS_BUILD)
        # Qt 6.8's QML deploy generator emits an unquoted bundle name.
        qt6_generate_deploy_script(
            TARGET trepdf
            OUTPUT_SCRIPT TREPDF_DEPLOY_SCRIPT
            CONTENT [[
qt6_deploy_qml_imports(TARGET trepdf PLUGINS_FOUND qml_plugins)
qt6_deploy_runtime_dependencies(
    EXECUTABLE "$<TARGET_FILE_NAME:trepdf>.app"
    ADDITIONAL_MODULES ${qml_plugins}
)
]])
    else()
        qt_generate_deploy_qml_app_script(
            TARGET trepdf
            OUTPUT_SCRIPT TREPDF_DEPLOY_SCRIPT
            ${TREPDF_DEPLOY_PLUGIN_OPTIONS}
        )
    endif()
    install(SCRIPT "${TREPDF_DEPLOY_SCRIPT}")
endif()
