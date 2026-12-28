import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: cuePopup

    required property var design
    required property var mainWindow
    required property var previewPlayer

    property string audioPath: ""
    property string trackName: ""

    anchors.centerIn: Overlay.overlay
    width: Math.min(820, mainWindow.width - 40)
    height: Math.min(620, mainWindow.height - 40)
    modal: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    background: Rectangle {
        radius: 8
        color: design.panel
        border.color: design.border
        border.width: 1
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 18
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            Text {
                text: "CUES · " + cuePopup.trackName
                color: design.textPrimary
                font.pixelSize: design.fontHeading
                font.bold: true
                Layout.fillWidth: true
                elide: Text.ElideRight
            }
            Text {
                text: cues.cueCount + " cues"
                color: design.textSecondary
                font.pixelSize: design.fontCaption
            }
            OdeButton {
                Layout.preferredWidth: 80
                Layout.preferredHeight: 30
                text: "Cerrar"
                onClicked: cuePopup.close()
            }
        }

        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: cues
            spacing: 4
            delegate: Rectangle {
                width: ListView.view.width
                height: 44
                radius: 5
                color: design.surface
                RowLayout {
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 10
                    Rectangle {
                        Layout.preferredWidth: 66
                        Layout.preferredHeight: 22
                        radius: 4
                        color: cuePopup.design.bg
                        Text {
                            anchors.centerIn: parent
                            text: model.label
                            color: model.kind === 0 ? cuePopup.design.accent : cuePopup.design.success
                            font.pixelSize: cuePopup.design.fontCaption
                            font.bold: true
                        }
                    }
                    Text {
                        text: cues.timeLabel(model.time)
                              + (model.kind === 2 ? " → " + cues.timeLabel(model.loopTime) : "")
                        color: cuePopup.design.textPrimary
                        font.pixelSize: 12
                        Layout.preferredWidth: 130
                    }
                    Text {
                        Layout.fillWidth: true
                        text: model.comment || model.name || "—"
                        color: cuePopup.design.textSecondary
                        font.pixelSize: cuePopup.design.fontCaption
                        elide: Text.ElideRight
                    }
                    OdeButton {
                        text: "▶"
                        enabled: cuePopup.previewPlayer.available
                        onClicked: cuePopup.previewPlayer.play(cuePopup.audioPath, model.time, cuePopup.trackName)
                    }
                    OdeButton {
                        Layout.preferredWidth: 32
                        Layout.preferredHeight: 28
                        text: "✕"
                        onClicked: cues.removeCue(index)
                    }
                }
            }
        }

        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: design.border }

        GridLayout {
            Layout.fillWidth: true
            columns: 4
            rowSpacing: 6
            columnSpacing: 8

            ComboBox {
                id: cueKind
                Layout.fillWidth: true
                model: ["Hot cue", "Memory cue", "Loop"]
                background: Rectangle { radius: 4; color: design.bg; border.color: design.border; border.width: 1 }
                contentItem: Text { text: cueKind.displayText; color: design.textPrimary; font.pixelSize: design.fontCaption; verticalAlignment: Text.AlignVCenter; leftPadding: 8 }
            }
            ComboBox {
                id: cueHotNumber
                Layout.fillWidth: true
                visible: cueKind.currentIndex === 0
                model: ["A", "B", "C", "D", "E", "F", "G", "H"]
                background: Rectangle { radius: 4; color: design.bg; border.color: design.border; border.width: 1 }
                contentItem: Text { text: cueHotNumber.displayText; color: design.textPrimary; font.pixelSize: design.fontCaption; verticalAlignment: Text.AlignVCenter; leftPadding: 8 }
            }
            ComboBox {
                id: cueColor
                Layout.fillWidth: true
                model: ["Sin color", "Pink", "Red", "Orange", "Yellow", "Green", "Aqua", "Blue", "Purple"]
                background: Rectangle { radius: 4; color: design.bg; border.color: design.border; border.width: 1 }
                contentItem: Text { text: cueColor.displayText; color: design.textPrimary; font.pixelSize: design.fontCaption; verticalAlignment: Text.AlignVCenter; leftPadding: 8 }
            }
            OdeButton {
                Layout.fillWidth: true
                Layout.preferredHeight: 32
                text: "Añadir cue"
                primary: true
                onClicked: {
                    const t = parseFloat(cueTime.text)
                    const end = parseFloat(cueLoopEnd.text)
                    const kind = cueKind.currentIndex
                    const hot = kind === 0 ? cueHotNumber.currentIndex + 1 : 0
                    if (!isFinite(t) || t < 0) { mainWindow.setStatus("Tiempo inválido", false); return }
                    cues.addCue(kind, t, kind === 2 && isFinite(end) ? end : t,
                                hot, cueColor.currentIndex, cueName.text, cueComment.text)
                    cueTime.text = ""; cueLoopEnd.text = ""; cueName.text = ""; cueComment.text = ""
                }
            }

            TextField {
                id: cueTime
                Layout.fillWidth: true
                placeholderText: "Tiempo (s)"
                color: design.textPrimary
                background: Rectangle { radius: 4; color: design.bg; border.color: design.border; border.width: 1 }
            }
            TextField {
                id: cueLoopEnd
                Layout.fillWidth: true
                visible: cueKind.currentIndex === 2
                placeholderText: "Fin del loop (s)"
                color: design.textPrimary
                background: Rectangle { radius: 4; color: design.bg; border.color: design.border; border.width: 1 }
            }
            TextField {
                id: cueName
                Layout.fillWidth: true
                placeholderText: "Nombre"
                color: design.textPrimary
                background: Rectangle { radius: 4; color: design.bg; border.color: design.border; border.width: 1 }
            }
            TextField {
                id: cueComment
                Layout.fillWidth: true
                placeholderText: "Comentario"
                color: design.textPrimary
                background: Rectangle { radius: 4; color: design.bg; border.color: design.border; border.width: 1 }
            }
        }
        PlaybackBar { Layout.fillWidth: true; controller: cuePopup.previewPlayer }
    }
}
