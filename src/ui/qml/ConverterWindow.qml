import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

// Separate ApplicationWindow (NOT a Popup) for FLAC -> WAV
// conversion. It is instantiated from Main.qml as:
//     ConverterWindow { id: converterWindow }
// and opened explicitly with .show(), so it stays hidden (visible: false) and
// has no Component.onCompleted that would display it.
ApplicationWindow {
    id: converterWindow

    width: 760
    height: 540
    minimumWidth: 620
    minimumHeight: 420
    title: "Convertir FLAC / OGG → WAV"
    color: design.bg
    visible: false
    palette.window: design.panel
    palette.windowText: design.textPrimary
    palette.base: design.bg
    palette.text: design.textPrimary
    palette.placeholderText: design.textSecondary
    palette.button: design.surface
    palette.buttonText: design.textPrimary

    // Palette shared with Main.qml.
    header: WindowControls { targetWindow: converterWindow }

    property var design
    readonly property color bg: design.bg
    readonly property color panel: design.panel
    readonly property color raised: design.surface
    readonly property color border: design.border
    readonly property color textPrimary: design.textPrimary
    readonly property color textSecondary: design.textSecondary
    readonly property color accent: design.accent
    readonly property color success: design.success
    readonly property color warning: design.warning

    function statusLabel(s) {
        switch (s) {
        case 1: return "Convirtiendo"
        case 2: return "OK"
        case 3: return "Error"
        default: return "Pendiente"
        }
    }

    function statusColor(s) {
        switch (s) {
        case 1: return design.warning
        case 2: return design.success
        case 3: return design.accent
        default: return "#6B7280"
        }
    }

    FileDialog {
        id: flacDialog
        title: "Selecciona archivos FLAC u OGG"
        fileMode: FileDialog.OpenFiles
        nameFilters: ["Audio (*.flac *.ogg)"]
        onAccepted: converter.addFiles(selectedFiles)
    }

    FolderDialog {
        id: folderDialog
        title: "Selecciona una carpeta de origen"
        onAccepted: converter.addFolder(selectedFolder)
    }

    FolderDialog {
        id: outputDialog
        title: "Selecciona la carpeta de destino"
        onAccepted: converter.setOutputDirectory(selectedFolder)
    }

    // Declared before the content so it sits behind it (lower z). Drop events
    // still reach it even though buttons/list items are painted on top.
    DropArea {
        id: dropArea
        anchors.fill: parent
        onDropped: (drop) => { dropHighlight.visible = false; converter.addFiles(drop.urls) }
        onEntered: (drag) => dropHighlight.visible = true
        onExited: dropHighlight.visible = false

        Rectangle {
            id: dropHighlight
            anchors.fill: parent
            visible: false
            color: "transparent"
            border.color: design.accent
            border.width: 2
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 18
        spacing: 12

        // ---- Header --------------------------------------------------------
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4
            Text {
                text: "CONVERTIDOR FLAC / OGG → WAV"
                color: design.textPrimary
                font.pixelSize: design.fontHeading
                font.bold: true
            }
            Text {
                Layout.fillWidth: true
                text: converter.preserveResolution ? "Conservar resolución y canales · comprobar compatibilidad del reproductor" : "Compatibilidad: 44,1 kHz / 16 bits / estéreo · puede reducir resolución y mezclar canales"
                color: design.textSecondary
                font.pixelSize: design.fontCaption
                wrapMode: Text.WordWrap
            }
        }

        CheckBox {
            text: "Conservar resolución"
            checked: converter.preserveResolution
            enabled: !converter.running
            onToggled: converter.preserveResolution = checked
        }

        // ---- Action bar ----------------------------------------------------
        RowLayout {
            Layout.fillWidth: true
            spacing: design.space8
            OdeButton { text: "Añadir audio…"; enabled: !converter.running; onClicked: flacDialog.open() }
            OdeButton { text: "Añadir carpeta…"; enabled: !converter.running; onClicked: folderDialog.open() }
            OdeButton { text: "Carpeta de destino…"; enabled: !converter.running; onClicked: outputDialog.open() }
            Item { Layout.fillWidth: true }
            OdeButton {
                visible: converter.running
                text: "Cancelar"
                onClicked: converter.cancel()
            }
            OdeButton { text: "Limpiar"; enabled: !converter.running; onClicked: converter.clear() }
            OdeButton {
                primary: true
                text: "Convertir"
                enabled: !converter.running && converter.count > 0
                onClicked: converter.start()
            }
        }

        // ---- Output directory ----------------------------------------------
        Text {
            Layout.fillWidth: true
            text: "Carpeta de destino: " + (converter.outputDirectory || "—")
            color: design.textSecondary
            font.pixelSize: design.fontCaption
            elide: Text.ElideMiddle
        }

        // ---- Progress ------------------------------------------------------
        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 4
                radius: 2
                color: design.border
                Rectangle {
                    width: parent.width * converter.progress / 100
                    height: parent.height
                    radius: 2
                    color: design.accent
                }
            }
            Text {
                text: converter.completedCount + " / " + converter.count
                color: design.textSecondary
                font.pixelSize: design.fontCaption
            }
        }
        Text {
            Layout.fillWidth: true
            text: converter.statusText
            color: design.textSecondary
            font.pixelSize: design.fontCaption
            wrapMode: Text.WordWrap
            elide: Text.ElideRight
        }

        // ---- File list / empty state ---------------------------------------
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: 6
            color: design.panel
            border.color: design.border
            border.width: 1
            clip: true

            ListView {
                id: listView
                anchors.fill: parent
                anchors.margins: 1
                clip: true
                model: converter
                visible: converter.count > 0
                spacing: design.space8

                delegate: Rectangle {
                    width: listView.width
                    height: 56
                    radius: 10
                    color: design.surface
                    border.color: design.border
                    border.width: design.borderWidth

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 8
                        spacing: 12

                        // Status badge: filled pill with status color.
                        Rectangle {
                            Layout.preferredWidth: 92
                            Layout.preferredHeight: 22
                            radius: 11
                            color: converterWindow.statusColor(model.status)
                            Text {
                                anchors.centerIn: parent
                                text: model.progressLabel || converterWindow.statusLabel(model.status)
                                color: "#FFFFFF"
                                font.pixelSize: design.fontSmall
                                font.bold: true
                                horizontalAlignment: Text.AlignHCenter
                                elide: Text.ElideRight
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Text {
                                Layout.fillWidth: true
                                text: model.fileName
                                color: design.textPrimary
                                font.pixelSize: 13
                                font.bold: true
                                elide: Text.ElideRight
                            }
                            Text {
                                Layout.fillWidth: true
                                text: model.message || ""
                                color: design.textSecondary
                                font.pixelSize: design.fontSmall
                                elide: Text.ElideRight
                            }
                        }

                        ColumnLayout {
                            spacing: 2
                            Text {
                                text: model.sampleRate / 1000 + " kHz · " + model.bitDepth + " bit · " + model.channels + " ch · " + model.tagCount + " tags"
                                color: design.textSecondary
                                font.pixelSize: design.fontSmall
                                horizontalAlignment: Text.AlignRight
                            }
                            Text {
                                text: model.status === 2 ? "PCM verificado" : ""
                                color: design.success
                                font.pixelSize: design.fontSmall
                                horizontalAlignment: Text.AlignRight
                            }
                        }

                        OdeButton {
                            Layout.preferredWidth: 30
                            Layout.preferredHeight: 24
                            text: "✕"
                            onClicked: converter.removeAt(index)
                        }
                    }
                }
            }

            Column {
                anchors.centerIn: parent
                visible: converter.count === 0
                spacing: design.space16
                width: Math.min(420, parent.width - 40)

                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 64; height: 64; radius: 32
                    color: design.surface
                    border.color: design.accent
                    border.width: 2
                    Text {
                        anchors.centerIn: parent
                        text: "↓"
                        color: design.accent
                        font.pixelSize: 30
                    }
                }
                Text {
                    width: parent.width
                    text: "Arrastra archivos FLAC u OGG aquí o pulsa «Añadir audio…»"
                    color: design.textSecondary
                    font.pixelSize: design.fontBody
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                }
            }
        }
    }
}
