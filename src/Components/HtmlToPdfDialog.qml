pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import TrePDF

Dialog {
    id: root
    objectName: "htmlToPdfDialog"

    required property AppTheme theme
    required property PDFTabModel documents
    property url sourceFile
    property url resourceFolder
    property string errorText: ""
    readonly property bool busy: controller.busy
    readonly property bool hasFile: sourceFile.toString().length > 0
    readonly property bool websiteMode: websiteOption.checked
    readonly property bool webPage: paper.currentIndex === HtmlToPdfController.WebPageAuto
    readonly property bool validSource: websiteMode ? controller.validWebsite(address.text) : hasFile
    signal converted(url target)

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(570, parent ? parent.width - 32 : 570)
    height: Math.min(implicitHeight, parent ? parent.height - 32 : implicitHeight)
    padding: 20
    modal: true
    focus: true
    popupType: Popup.Item
    closePolicy: busy ? Popup.NoAutoClose : Popup.CloseOnEscape
    //% "HTML to PDF"
    title: qsTrId("HtmlToPdf")

    function convertTo(target: url) {
        if (busy || !validSource)
            return
        if (documents.anySaving || documents.pdfDestinationInUse(target)) {
            //% "Choose a destination that is not used by an open PDF."
            errorText = qsTrId("OCRDestinationInUse")
            return
        }
        errorText = ""
        if (websiteMode) {
            controller.convertWebsite(address.text, target, paper.currentIndex,
                                      orientation.currentIndex === 1, marginInput.value,
                                      backgrounds.checked, scripts.checked)
        } else {
            controller.convert(sourceFile, resourceFolder, target, paper.currentIndex,
                               orientation.currentIndex === 1, marginInput.value,
                               backgrounds.checked, online.checked, fileScripts.checked)
        }
    }

    onWebsiteModeChanged: {
        errorText = ""
        if (websiteMode)
            address.forceActiveFocus()
    }

    onSourceFileChanged: {
        errorText = ""
        resourceFolder = ""
        online.checked = false
        fileScripts.checked = false
    }

    HtmlToPdfController {
        id: controller
        onFailed: message => root.errorText = message
        onCompleted: target => {
            if (openAfter.checked)
                root.converted(target)
            root.accept()
        }
    }

    background: Rectangle {
        color: root.theme.ribbonSurface
        border.color: root.theme.ribbonBorder
        radius: 6
    }

    header: Label {
        text: root.title
        padding: 20
        bottomPadding: 0
        font.pixelSize: 18
        font.weight: Font.DemiBold
        color: root.theme.ribbonTextColor
    }

    contentItem: ScrollView {
        id: scroll
        contentWidth: availableWidth
        clip: true
        contentData: [fields]
    }

    readonly property ColumnLayout _fields: ColumnLayout {
        id: fields
        width: scroll.availableWidth
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            enabled: !root.busy
            spacing: 20
            RadioButton {
                objectName: "htmlFileOption"
                checked: true
                //% "Local HTML file"
                text: qsTrId("HtmlFileOption")
            }
            RadioButton {
                id: websiteOption
                objectName: "htmlWebsiteOption"
                //% "Website URL"
                text: qsTrId("ManualLinkWebsiteUrl")
            }
        }

        TextField {
            id: address
            objectName: "htmlWebsiteUrl"
            Layout.fillWidth: true
            visible: root.websiteMode
            enabled: !root.busy
            maximumLength: 8192
            selectByMouse: true
            inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoPredictiveText
            Accessible.name: websiteOption.text
            //% "https://example.com"
            placeholderText: qsTrId("ManualLinkUrlPlaceholder")
            onTextEdited: {
                root.errorText = ""
                scripts.checked = false
            }
            onAccepted: {
                if (convertButton.enabled)
                    convertButton.click()
            }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: !root.websiteMode
            spacing: 12

            Button {
                objectName: "chooseHtmlButton"
                //% "Choose HTML…"
                text: qsTrId("HtmlChooseFile")
                enabled: !root.busy
                onClicked: input.open()
            }
            Label {
                Layout.fillWidth: true
                text: root.hasFile ? decodeURIComponent(root.sourceFile.toString().split("/").pop()) : ""
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
                color: root.theme.ribbonTextColor
            }
        }

        CheckBox {
            objectName: "htmlIncludeAssets"
            Layout.fillWidth: true
            visible: !root.websiteMode
            enabled: root.hasFile && !root.busy
            checked: root.resourceFolder.toString().length > 0
            //% "Include images, styles and fonts from the HTML folder"
            text: qsTrId("HtmlIncludeAssets")
            nextCheckState: function() { return checkState }
            onClicked: {
                root.errorText = ""
                if (checked) {
                    root.resourceFolder = ""
                } else {
                    folder.currentFolder = root.sourceFile.toString().replace(/[^/]+$/, "")
                    folder.open()
                }
            }
        }

        CheckBox {
            id: online
            objectName: "htmlOnlineAssets"
            visible: !root.websiteMode
            enabled: root.hasFile && !root.busy
            //% "Load online images, styles and fonts"
            text: qsTrId("HtmlOnlineAssets")
        }

        CheckBox {
            id: fileScripts
            objectName: "htmlEnableFileScripts"
            visible: !root.websiteMode
            enabled: root.hasFile && !root.busy
            checked: false
            //% "Enable JavaScript for this file"
            text: qsTrId("HtmlEnableFileScripts")
        }

        CheckBox {
            id: scripts
            objectName: "htmlEnableScripts"
            visible: root.websiteMode
            enabled: !root.busy
            //% "Enable JavaScript for this website"
            text: qsTrId("HtmlEnableScripts")
        }

        Label {
            Layout.fillWidth: true
            readonly property bool invalid: root.websiteMode && address.text.trim().length > 0 && !root.validSource
            readonly property string fileHint: online.checked
                //% "Remote servers will receive requests for these resources. Scripts stay disabled."
                ? qsTrId("HtmlOnlineHint")
                //% "Only local files are used. Scripts and online content are disabled."
                : qsTrId("HtmlOfflineHint")
            readonly property string scriptHint: online.checked
                //% "Only run trusted files. Online images, styles and fonts send requests to remote servers."
                ? qsTrId("HtmlFileScriptsOnlineHint")
                //% "Only run trusted files. Select the HTML folder to include local scripts."
                : qsTrId("HtmlFileScriptsHint")
            text: invalid
                //% "Enter an HTTP or HTTPS URL without a username or password."
                ? qsTrId("HtmlInvalidAddress")
                : root.websiteMode
                    //% "Use JavaScript only for websites you trust. Sign-in is not supported."
                    ? qsTrId("HtmlWebsiteHint")
                    : fileScripts.checked ? scriptHint : fileHint
            color: invalid ? "#b3261e" : root.theme.ribbonTextColor
            wrapMode: Text.Wrap
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 16
            enabled: !root.busy

            ColumnLayout {
                Layout.fillWidth: true
                Label {
                    id: paperLabel
                    //% "Paper size"
                    text: qsTrId("HtmlPaperSize")
                }
                ComboBox {
                    id: paper
                    objectName: "htmlPaperSize"
                    Layout.fillWidth: true
                    Accessible.name: paperLabel.text
                    implicitContentWidthPolicy: ComboBox.WidestText
                    popup.width: Math.max(paper.width, Math.min(scroll.availableWidth, paper.implicitWidth))
                    model: ["A4",
                        //% "US Letter"
                        qsTrId("HtmlLetter"), "A3",
                        //% "Web page (Auto)"
                        qsTrId("HtmlWebPageAuto")]
                    onCurrentIndexChanged: root.errorText = ""
                }
            }
            ColumnLayout {
                visible: !root.webPage
                Layout.fillWidth: true
                Label {
                    id: orientationLabel
                    //% "Orientation"
                    text: qsTrId("HtmlOrientation")
                }
                ComboBox {
                    id: orientation
                    objectName: "htmlOrientation"
                    Layout.fillWidth: true
                    Accessible.name: orientationLabel.text
                    model: [
                        //% "Portrait"
                        qsTrId("HtmlPortrait"),
                        //% "Landscape"
                        qsTrId("HtmlLandscape")
                    ]
                }
            }
            ColumnLayout {
                visible: !root.webPage
                Layout.fillWidth: true
                Label {
                    id: marginsLabel
                    //% "Margins (mm)"
                    text: qsTrId("HtmlMargins")
                }
                SpinBox {
                    id: marginInput
                    objectName: "htmlMargins"
                    Layout.fillWidth: true
                    Accessible.name: marginsLabel.text
                    from: 0
                    to: 50
                    value: 15
                    editable: true
                }
            }
        }

        CheckBox {
            id: backgrounds
            visible: controller.backgroundsAvailable
            enabled: !root.busy
            checked: controller.backgroundsAvailable
            //% "Print backgrounds"
            text: qsTrId("HtmlPrintBackgrounds")
        }
        CheckBox {
            id: openAfter
            enabled: !root.busy
            checked: true
            //% "Open the PDF after conversion"
            text: qsTrId("HtmlOpenAfter")
        }

        ProgressBar {
            Layout.fillWidth: true
            visible: root.busy
            indeterminate: visible
        }
        Label {
            objectName: "htmlError"
            Layout.fillWidth: true
            visible: root.errorText.length > 0
            text: root.errorText
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: "#b3261e"
            Accessible.role: Accessible.AlertMessage
        }
    }

    footer: DialogButtonBox {
        padding: 16
        spacing: 8
        alignment: Qt.AlignRight

        Button {
            objectName: "cancelHtmlButton"
            //% "Cancel"
            text: qsTrId("Cancel")
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            onClicked: root.busy ? controller.cancel() : root.reject()
        }
        OrangeButton {
            id: convertButton
            objectName: "convertHtmlButton"
            theme: root.theme
            //% "Convert"
            text: qsTrId("ConvertTab")
            enabled: root.validSource && !root.busy
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            onClicked: {
                output.selectedFile = root.websiteMode ? "website.pdf"
                    : root.sourceFile.toString().replace(/\.html?$/i, ".pdf")
                output.open()
            }
        }
    }

    FileDialog {
        id: input
        //% "Choose HTML…"
        title: qsTrId("HtmlChooseFile")
        //% "HTML files (*.html *.htm)"
        nameFilters: [qsTrId("HtmlFileFilter")]
        onAccepted: root.sourceFile = selectedFile
    }
    FolderDialog {
        id: folder
        //% "Choose the folder containing the HTML file."
        title: qsTrId("HtmlFolderMismatch")
        onAccepted: root.resourceFolder = selectedFolder
    }
    FileDialog {
        id: output
        //% "Save PDF As"
        title: qsTrId("SavePdfAs")
        fileMode: FileDialog.SaveFile
        //% "PDF files (*.pdf)"
        nameFilters: [qsTrId("PdfFileFilter")]
        defaultSuffix: "pdf"
        onAccepted: root.convertTo(selectedFile)
    }
}
