if(APPLE AND NOT IOS)
    # PDFium 160 uses @rpath for the dylib copied beside each test executable.
    list(APPEND CMAKE_BUILD_RPATH "@loader_path")
endif()

qt_add_executable(trepdf_edit_controller_tests
    tst_PDFEditController.cpp
    tst_PlatformComponents.cpp
    PDFEditControllerTest.h
    PDFEditControllerTestSupport.h
    PDFEditControllerTestSupport.cpp
    PDFEditControllerTestSupportAnnotations.cpp
    PDFEditControllerTestSupportCommentFixtures.cpp
    PDFEditControllerTestSupportForms.cpp
    PDFEditControllerTestSupportPdfInspection.cpp
    PDFEditControllerTestSupportText.cpp
    tst_PDFEditControllerCommentPersistence.cpp
    tst_PDFEditControllerCommentState.cpp
    tst_PDFEditControllerCommentThreads.cpp
    tst_PDFEditControllerComments.cpp
    tst_PDFEditControllerDocument.cpp
    tst_PDFEditControllerDocumentView.cpp
    tst_PDFEditControllerThumbnails.cpp
    tst_PDFEditControllerTextSelection.cpp
    tst_PDFEditControllerDrawingComments.cpp
    tst_PDFEditControllerFileOpen.cpp
    tst_PDFEditControllerMerge.cpp
    tst_PDFEditControllerSplit.cpp
    tst_PDFEditControllerFonts.cpp
    tst_PDFEditControllerFormButtons.cpp
    tst_PDFEditControllerFormChoices.cpp
    tst_PDFEditControllerFormTextPersistence.cpp
    tst_PDFEditControllerForms.cpp
    tst_PDFEditControllerImages.cpp
    tst_PDFEditControllerFooter.cpp
    tst_PDFEditControllerHeaderImage.cpp
    tst_PDFEditControllerHeaderImageUi.cpp
    tst_PDFEditControllerHeaderPageNumbers.cpp
    tst_PDFEditControllerHeaderSelection.cpp
    tst_PDFEditControllerHeaderSync.cpp
    tst_PDFEditControllerHeaderSyncUi.cpp
    tst_PDFEditControllerHeaderText.cpp
    tst_PDFEditControllerHeaderTextUi.cpp
    tst_PDFEditControllerInk.cpp
    tst_PDFEditControllerParagraphs.cpp
    tst_PDFEditControllerProtection.cpp
    tst_PDFEditControllerRendering.cpp
    tst_PDFEditControllerSearch.cpp
    tst_PDFEditControllerSessions.cpp
    tst_PDFEditControllerSignatures.cpp
    tst_PDFEditControllerShapes.cpp
    tst_PDFEditControllerTextFormatting.cpp
    tst_PDFEditControllerTextForms.cpp
    tst_PDFEditControllerTextMarkup.cpp
    tst_PDFEditControllerTextPersistence.cpp
    tst_PDFEditControllerTextSpacing.cpp
    tst_PDFEditControllerWebLinks.cpp
    tst_PDFEditControllerWatermarks.cpp
    ../src/ApplicationFonts.cpp
    ../src/ApplicationFonts.h
    ../src/WindowsSystemFonts.cpp
    ../src/WindowsSystemFonts.h
    ../src/FontDownloadService.cpp
    ../src/FontDownloadService.h
    ../src/IFontProvider.h
    ../src/ReviewedCtanFonts.h
    ../src/PDFFontAliases.cpp
    ../src/PDFFontAliases.h
    ../src/PDFUnicodeFont.h
    ../src/GoogleFontsProvider.cpp
    ../src/GoogleFontsProvider.h
    ../src/CtanFontProvider.cpp
    ../src/CtanFontProvider.h
    ../src/FontSourceProvider.cpp
    ../src/FontSourceProvider.h
    ../src/DraftImageItem.cpp
    ../src/DraftImageItem.h
    ../src/ShearedTextSlices.cpp
    ../src/ShearedTextSlices.h
    ../src/FormFieldLayer.cpp
    ../src/FormFieldLayer.h
    ${TREPDF_ACROFORM_CANONICALIZER_SOURCE}
    ../src/PDFAcroFormCanonicalizer.h
    ../src/PDFAcroFormWriter.cpp
    ../src/PDFAcroFormWriter.h
    ../src/PDFAnnotationUtils.cpp
    ../src/PDFAnnotationUtils.h
    ../src/PDFDocument.cpp
    ../src/PDFDocument.h
    ../src/PDFFileOpenHandler.cpp
    ../src/PDFFileOpenHandler.h
    ../src/platform/PlatformService.cpp
    ../src/platform/PlatformService.h
    ../src/LibxlsxwriterWorkbook.cpp
    ../src/SpreadsheetWorkbook.h
    ../src/SignatureLibrary.cpp
    ../src/SignatureLibrary.h
    ../src/UserFontManager.cpp
    ../src/UserFontManager.h
    ../src/PDFExcelExportController.cpp
    ../src/PDFExcelExportController.h
    ../src/PDFOCRController.cpp
    ../src/PDFOCRController.h
    ../src/PDFMergeController.cpp
    ../src/PDFMergeController.h
    ../src/HtmlToPdfController.cpp
    ../src/HtmlToPdfController.h
    ${TREPDF_HTML_RENDERER}
    ${TREPDF_HTML_DOWNLOAD}
    ../src/PDFSplitController.cpp
    ../src/PDFSplitController.h
    ../src/PDFTableExtractor.cpp
    ../src/PDFTableExtractor.h
    ../src/PDFTableLayout.h
    ../src/PDFEditController.cpp
    ../src/PDFEditController.h
    ../src/PDFEditControllerCandidates.cpp
    ../src/PDFEditControllerAnnotationScan.cpp
    ../src/PDFEditControllerText.cpp
    ../src/PDFEditControllerVirtualSpaces.cpp
    ../src/PDFEditControllerComments.cpp
    ../src/PDFEditControllerClipboard.cpp
    ../src/PDFEditControllerGeometry.cpp
    ../src/PDFEditControllerTable.cpp
    ../src/PDFEditControllerTableEditor.cpp
    ../src/PDFTableCellFormat.h
    ../src/PDFTableCellLayout.h
    ../src/PDFTableCellMetadata.h
    ../src/PDFEditControllerHeaderText.cpp
    ../src/PDFEditControllerHeaderSync.cpp
    ../src/PDFEditControllerDrafts.cpp
    ../src/PDFEditControllerSave.cpp
    ../src/PDFEditControllerWebLinks.cpp
    ../src/PDFEditControllerManualLinks.cpp
    ../src/PDFEditControllerWatermarks.cpp
    ../src/PDFEditControllerSupport.cpp
    ../src/PDFEditController_p.h
    ../src/PDFFormController.cpp
    ../src/PDFFormController.h
    ../src/PDFFormAppearance.h
    ../src/PDFFormDesignerController.cpp
    ../src/PDFFormDesignerController.h
    ../src/PDFFormView.cpp
    ../src/PDFFormView.h
    ../src/PDFFormWorker.cpp
    ../src/PDFFormWorker.h
    ../src/PDFPageItem.cpp
    ../src/PDFPageItem.h
    ../src/PDFRasterBudget.cpp
    ../src/PDFRasterBudget.h
    ../src/PDFRasterPlan.h
    ../src/PDFSaveWriter.cpp
    ../src/PDFSaveWriter.h
    ${TREPDF_ATOMIC_SAVE_SOURCE}
    ../src/PDFAtomicSaveFile.h
    ../src/PDFShapeUtils.h
    ../src/PDFSearchController.cpp
    ../src/PDFSearchController.h
    ../src/PDFTextSelectionController.cpp
    ../src/PDFTextSelectionController.h
    ../src/PDFTextSelectionItem.cpp
    ../src/PDFTextSelectionItem.h
    ../src/PDFTabModel.cpp
    ../src/PDFTabModel.h
    ../src/PDFiumSynchronization.h
    ../src/PDFiumDocument.cpp
    ../src/PDFiumDocument.h
    ../src/PDFWebLinkScanner.cpp
    ../src/PDFWebLinkScanner.h
    ../src/PDFWatermark.cpp
    ../src/PDFWatermark.h
    ../src/PDFWidgetAnnotationSuppression.cpp
    ../src/PDFWidgetAnnotationSuppression.h
)

qt_add_resources(trepdf_edit_controller_tests "trepdf_test_font_catalog"
    PREFIX "/trepdf/font-catalog"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/../src/assets/fonts"
    FILES
        ../src/assets/fonts/ctan-catalog.json
        ../src/assets/fonts/fontsource-catalog.json
)

qt_add_resources(trepdf_edit_controller_tests "trepdf_fixture_fonts"
    PREFIX "/trepdf/tests/fonts/liberation"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/fonts/liberation"
    FILES
        fixtures/fonts/liberation/LiberationSans-Regular.ttf
        fixtures/fonts/liberation/LiberationSans-Bold.ttf
        fixtures/fonts/liberation/LiberationSans-Italic.ttf
        fixtures/fonts/liberation/LiberationSans-BoldItalic.ttf
)

if(TREPDF_BUNDLED_FONT_FILES)
    qt_add_resources(trepdf_edit_controller_tests "trepdf_test_fonts"
        PREFIX "/trepdf/fonts"
        BASE "${CMAKE_SOURCE_DIR}/src/assets/fonts"
        FILES ${TREPDF_BUNDLED_FONT_FILES}
    )
endif()

target_include_directories(trepdf_edit_controller_tests
    PRIVATE
        ../src
)

target_link_libraries(trepdf_edit_controller_tests
    PRIVATE
        Qt6::Gui
        Qt6::Network
        trepdf_font_archive
        ${TREPDF_ATOMIC_SAVE_FRAMEWORK}
        ${TREPDF_WEBKIT}
        ${TREPDF_APPKIT}
        trepdf_password_writer
        trepdf_ocr_pipeline
        trepdf_ocr_languages
        Qt6::Qml
        Qt6::Quick
        Qt6::Test
        PDFium::PDFium
        QPDF::QPDF
        Libxlsxwriter::Libxlsxwriter
)

if(WIN32)
    target_compile_definitions(trepdf_edit_controller_tests PRIVATE NOMINMAX)
    target_link_libraries(trepdf_edit_controller_tests PRIVATE dwrite ${TREPDF_HTML_LIBRARIES})
    trepdf_copy_webview_loader(trepdf_edit_controller_tests)
endif()

if(APPLE)
    target_link_libraries(trepdf_edit_controller_tests
        PRIVATE
            "${TREPDF_CORE_FOUNDATION_FRAMEWORK}"
            "${TREPDF_CORE_TEXT_FRAMEWORK}"
    )

    get_target_property(TREPDF_TEST_PDFIUM_LIBRARY PDFium::PDFium IMPORTED_LOCATION)
    get_target_property(TREPDF_TEST_QPDF_LIBRARY QPDF::QPDF IMPORTED_LOCATION)
    add_custom_command(TARGET trepdf_edit_controller_tests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${TREPDF_TEST_PDFIUM_LIBRARY}"
            "$<TARGET_FILE_DIR:trepdf_edit_controller_tests>/libpdfium.dylib"
        COMMAND install_name_tool -change
            ./libpdfium.dylib
            @loader_path/libpdfium.dylib
            "$<TARGET_FILE:trepdf_edit_controller_tests>"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${TREPDF_TEST_QPDF_LIBRARY}"
            "$<TARGET_FILE_DIR:trepdf_edit_controller_tests>/libqpdf.dylib"
        COMMAND install_name_tool -change
            @rpath/libqpdf.dylib
            @loader_path/libqpdf.dylib
            "$<TARGET_FILE:trepdf_edit_controller_tests>"
        VERBATIM
    )
endif()

add_test(
    NAME PDFEditControllerTests
    COMMAND trepdf_edit_controller_tests
)

if(APPLE AND NOT IOS)
    set_source_files_properties(${TREPDF_HTML_RENDERER} PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
endif()
if(WIN32 OR (APPLE AND NOT IOS))
    qt_add_executable(trepdf_html_tests
        tst_HtmlToPdf.cpp
        ../src/HtmlToPdfController.cpp
        ../src/HtmlToPdfController.h
        ${TREPDF_HTML_RENDERER}
        ${TREPDF_HTML_DOWNLOAD}
        ${TREPDF_ATOMIC_SAVE_SOURCE}
        ../src/PDFDocument.cpp
        ../src/PDFDocument.h
        ../src/PDFiumDocument.cpp
    )
    target_include_directories(trepdf_html_tests PRIVATE ../src)
    target_link_libraries(trepdf_html_tests PRIVATE
        ${TREPDF_HTML_LIBRARIES} ${TREPDF_WEBKIT} ${TREPDF_APPKIT} ${TREPDF_ATOMIC_SAVE_FRAMEWORK}
        Qt6::Gui Qt6::Network Qt6::Qml Qt6::Test PDFium::PDFium
    )
    add_test(NAME HtmlToPdfTests COMMAND trepdf_html_tests)
endif()
if(WIN32)
    trepdf_copy_webview_loader(trepdf_html_tests)
    set_target_properties(trepdf_html_tests PROPERTIES WIN32_EXECUTABLE FALSE)
    target_compile_definitions(trepdf_html_tests PRIVATE NOMINMAX)
    target_compile_options(trepdf_html_tests PRIVATE "$<$<CXX_COMPILER_ID:MSVC>:/utf-8>")
    add_custom_command(TARGET trepdf_html_tests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:PDFium::PDFium>"
            "$<TARGET_FILE_DIR:trepdf_html_tests>" VERBATIM)
    set_tests_properties(HtmlToPdfTests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=windows" TIMEOUT 240)
elseif(APPLE AND NOT IOS)
    add_custom_command(TARGET trepdf_html_tests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${TREPDF_TEST_PDFIUM_LIBRARY}"
            "$<TARGET_FILE_DIR:trepdf_html_tests>/libpdfium.dylib"
        COMMAND install_name_tool -change ./libpdfium.dylib
            @loader_path/libpdfium.dylib "$<TARGET_FILE:trepdf_html_tests>"
        VERBATIM
    )
    set_tests_properties(HtmlToPdfTests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=cocoa" TIMEOUT 90)

    find_program(TREPDF_SANDBOX_EXEC sandbox-exec)
    if(TREPDF_SANDBOX_EXEC)
        # Model a file-only grant for the two test destinations. Block both the
        # old intermediate directories and QSaveFile's adjacent temporary files.
        add_test(
            NAME MacSelectedPDFSave
            COMMAND "${TREPDF_SANDBOX_EXEC}" -p
                [=[(version 1)(allow default)(deny file-write-create (regex #"/[.]trepdf-(content|protected|acroform|opentype)-" #"/save-(current|highlight-output)[.]pdf[.]"))]=]
                $<TARGET_FILE:trepdf_edit_controller_tests>
                savesCurrentFileRoundTrip savesHighlightAnnotationRoundTrip
        )
        set_tests_properties(MacSelectedPDFSave PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()
endif()

qt_add_executable(trepdf_excel_export_tests
    tst_PDFExcelExport.cpp
    ../src/PDFiumDocument.cpp
    ../src/PDFiumDocument.h
    ../src/PDFDocument.cpp
    ../src/PDFDocument.h
    ../src/PDFExcelExportController.cpp
    ../src/PDFExcelExportController.h
    ../src/PDFTableExtractor.cpp
    ../src/PDFTableExtractor.h
    ../src/PDFTableLayout.h
    ../src/LibxlsxwriterWorkbook.cpp
    ../src/SpreadsheetWorkbook.h
)
target_include_directories(trepdf_excel_export_tests PRIVATE ../src)
target_link_libraries(trepdf_excel_export_tests PRIVATE
    Qt6::Gui Qt6::Qml Qt6::Test PDFium::PDFium Libxlsxwriter::Libxlsxwriter
)
if(APPLE)
    add_custom_command(TARGET trepdf_excel_export_tests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${TREPDF_TEST_PDFIUM_LIBRARY}"
            "$<TARGET_FILE_DIR:trepdf_excel_export_tests>/libpdfium.dylib"
        COMMAND install_name_tool -change ./libpdfium.dylib
            @loader_path/libpdfium.dylib "$<TARGET_FILE:trepdf_excel_export_tests>"
        VERBATIM
    )
endif()
qt_add_executable(trepdf_merge_tests
    tst_PDFMerge.cpp
    ../src/PDFMergeController.cpp
    ../src/PDFMergeController.h
    ${TREPDF_ATOMIC_SAVE_SOURCE}
    ../src/PDFAtomicSaveFile.h
    ../src/PDFDocument.cpp
    ../src/PDFDocument.h
    ../src/PDFiumDocument.cpp
    ../src/PDFiumDocument.h
)
target_include_directories(trepdf_merge_tests PRIVATE ../src)
target_link_libraries(trepdf_merge_tests PRIVATE
    ${TREPDF_ATOMIC_SAVE_FRAMEWORK}
    Qt6::Gui Qt6::Qml Qt6::Test PDFium::PDFium QPDF::QPDF
)
if(WIN32)
    target_compile_definitions(trepdf_merge_tests PRIVATE NOMINMAX)
endif()
if(APPLE)
    add_custom_command(TARGET trepdf_merge_tests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${TREPDF_TEST_PDFIUM_LIBRARY}"
            "$<TARGET_FILE_DIR:trepdf_merge_tests>/libpdfium.dylib"
        COMMAND install_name_tool -change ./libpdfium.dylib
            @loader_path/libpdfium.dylib "$<TARGET_FILE:trepdf_merge_tests>"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${TREPDF_TEST_QPDF_LIBRARY}"
            "$<TARGET_FILE_DIR:trepdf_merge_tests>/libqpdf.dylib"
        COMMAND install_name_tool -change @rpath/libqpdf.dylib
            @loader_path/libqpdf.dylib "$<TARGET_FILE:trepdf_merge_tests>"
        VERBATIM
    )
endif()
add_test(NAME PDFMergeTests COMMAND trepdf_merge_tests)
set_tests_properties(PDFMergeTests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

qt_add_executable(trepdf_split_tests
    tst_PDFSplitController.cpp
    ../src/PDFSplitController.cpp
    ../src/PDFSplitController.h
    ../src/PDFDocument.cpp
    ../src/PDFDocument.h
    ../src/PDFiumDocument.cpp
    ../src/PDFiumDocument.h
)
target_include_directories(trepdf_split_tests PRIVATE ../src)
target_link_libraries(trepdf_split_tests PRIVATE
    Qt6::Gui Qt6::Qml Qt6::Test PDFium::PDFium QPDF::QPDF
)
if(WIN32)
    target_compile_definitions(trepdf_split_tests PRIVATE NOMINMAX)
endif()
if(APPLE)
    add_custom_command(TARGET trepdf_split_tests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${TREPDF_TEST_PDFIUM_LIBRARY}"
            "$<TARGET_FILE_DIR:trepdf_split_tests>/libpdfium.dylib"
        COMMAND install_name_tool -change ./libpdfium.dylib
            @loader_path/libpdfium.dylib "$<TARGET_FILE:trepdf_split_tests>"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${TREPDF_TEST_QPDF_LIBRARY}"
            "$<TARGET_FILE_DIR:trepdf_split_tests>/libqpdf.dylib"
        COMMAND install_name_tool -change @rpath/libqpdf.dylib
            @loader_path/libqpdf.dylib "$<TARGET_FILE:trepdf_split_tests>"
        VERBATIM
    )
endif()
add_test(NAME PDFSplitTests COMMAND trepdf_split_tests)
set_tests_properties(PDFSplitTests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
if(WIN32 AND NOT TREPDF_DEPLOY_RUNTIME)
    trepdf_deploy_windows_runtime(trepdf_split_tests)
endif()

add_test(NAME PDFExcelExportTests COMMAND trepdf_excel_export_tests)
set_tests_properties(PDFExcelExportTests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

qt_add_executable(trepdf_spreadsheet_workbook_tests
    tst_SpreadsheetWorkbook.cpp
    ../src/LibxlsxwriterWorkbook.cpp
    ../src/SpreadsheetWorkbook.h
)
target_include_directories(trepdf_spreadsheet_workbook_tests PRIVATE ../src)
target_link_libraries(trepdf_spreadsheet_workbook_tests PRIVATE
    Qt6::Core Qt6::Test Libxlsxwriter::Libxlsxwriter
)
add_test(NAME SpreadsheetWorkbookTests COMMAND trepdf_spreadsheet_workbook_tests)

qt_add_executable(trepdf_ocr_pipeline_tests
    tst_PDFOCRPipeline.cpp
    ../src/PDFiumDocument.cpp
)
target_include_directories(trepdf_ocr_pipeline_tests PRIVATE ../src)
target_link_libraries(trepdf_ocr_pipeline_tests PRIVATE
    trepdf_ocr_pipeline Qt6::Gui Qt6::Test PDFium::PDFium QPDF::QPDF
)
# A deterministic backend in this test exercises async lifecycle and atomic
# destination handling independently from recognition quality.
qt_add_executable(trepdf_ocr_controller_tests
    tst_PDFOCRController.cpp
    ../src/PDFOCRController.cpp
    ../src/PDFDocument.cpp
    ../src/PDFiumDocument.cpp
)
target_include_directories(trepdf_ocr_controller_tests PRIVATE ../src)
target_link_libraries(trepdf_ocr_controller_tests PRIVATE
    Qt6::Gui Qt6::Qml Qt6::Test PDFium::PDFium trepdf_ocr_languages
)
target_compile_definitions(trepdf_ocr_controller_tests PRIVATE TREPDF_HAS_OCR=1)
foreach(ocr_test IN ITEMS trepdf_ocr_pipeline_tests trepdf_ocr_controller_tests)
    target_compile_definitions(${ocr_test} PRIVATE
        TREPDF_OCR_TESSDATA_DIR="${TREPDF_OCR_DATA_DIR}"
        TREPDF_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    )
    if(WIN32)
        target_compile_definitions(${ocr_test} PRIVATE NOMINMAX)
        if(NOT TREPDF_DEPLOY_RUNTIME)
            trepdf_deploy_windows_runtime(${ocr_test})
        endif()
    elseif(APPLE)
        add_custom_command(TARGET ${ocr_test} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${TREPDF_TEST_PDFIUM_LIBRARY}" "$<TARGET_FILE_DIR:${ocr_test}>/libpdfium.dylib"
            COMMAND install_name_tool -change ./libpdfium.dylib
                @loader_path/libpdfium.dylib "$<TARGET_FILE:${ocr_test}>"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${TREPDF_TEST_QPDF_LIBRARY}" "$<TARGET_FILE_DIR:${ocr_test}>/libqpdf.dylib"
            COMMAND install_name_tool -change @rpath/libqpdf.dylib
                @loader_path/libqpdf.dylib "$<TARGET_FILE:${ocr_test}>"
            VERBATIM
        )
    endif()
    add_test(NAME ${ocr_test} COMMAND ${ocr_test})
    set_tests_properties(${ocr_test} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endforeach()

qt_add_executable(trepdf_ocr_language_tests tst_OCRLanguageManager.cpp)
target_link_libraries(trepdf_ocr_language_tests PRIVATE
    trepdf_ocr_languages Qt6::Network Qt6::Test
)
add_test(NAME OCRLanguageManagerTests COMMAND trepdf_ocr_language_tests)
if(WIN32 AND NOT TREPDF_DEPLOY_RUNTIME)
    trepdf_deploy_windows_runtime(trepdf_ocr_language_tests)
endif()

qt_add_executable(trepdf_application_language_tests tst_ApplicationLanguage.cpp)
target_include_directories(trepdf_application_language_tests PRIVATE ../src)
target_link_libraries(trepdf_application_language_tests PRIVATE
    Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Test
)
target_compile_definitions(trepdf_application_language_tests PRIVATE
    TREPDF_LANGUAGE_QM_DIR="${CMAKE_BINARY_DIR}"
    TREPDF_DEFAULT_UI_LANGUAGE="${TREPDF_DEFAULT_UI_LANGUAGE}"
)
add_dependencies(trepdf_application_language_tests release_translations)
add_test(NAME ApplicationLanguageTests COMMAND trepdf_application_language_tests)
set_tests_properties(ApplicationLanguageTests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
if(WIN32 AND NOT TREPDF_DEPLOY_RUNTIME)
    trepdf_deploy_windows_runtime(trepdf_application_language_tests)
endif()
