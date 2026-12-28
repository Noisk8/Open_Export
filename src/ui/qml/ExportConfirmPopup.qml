import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: exportConfirm

    required property var design
    required property var mainWindow
    required property var converterWin
    required property var previewData

    anchors.centerIn: Overlay.overlay
    width: Math.min(700, mainWindow.width - 48)
    modal: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    background: Rectangle {
        color: design.surface
        border.color: design.border
        border.width: design.borderWidth
        radius: design.surfaceRadius
        Behavior on opacity { NumberAnimation { duration: 150 } }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: design.space24
            spacing: design.space16

            Text {
                Layout.fillWidth: true
                text: "Revisar exportación"
                color: design.textPrimary
                font.pixelSize: design.fontHeading
                font.bold: true
                wrapMode: Text.WordWrap
            }

            // Preview grouped into labeled sections instead of one text block.
            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Item {
                    clip: true
                    width: exportConfirm.width - design.space48
                    height: Math.min(mainWindow.height * 0.45, previewColumn.implicitHeight || 300)
                    ColumnLayout {
                        id: previewColumn
                        spacing: 12
                        width: exportConfirm.width - design.space48

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: design.space8
                            Text { text: "Destino"; color: design.textSecondary; font.pixelSize: design.fontCaption; font.bold: true }
                            Text { text: previewData.destination || "—"; color: design.textPrimary; font.pixelSize: design.fontBody; elide: Text.ElideRight; Layout.fillWidth: true }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: design.space8
                            Text { text: "Listas"; color: design.textSecondary; font.pixelSize: design.fontCaption; font.bold: true }
                            Text { text: (previewData.playlists || 0) + " listas · " + (previewData.tracks || 0) + " pistas únicas"; color: design.textPrimary; font.pixelSize: design.fontBody; Layout.fillWidth: true }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: design.space8
                            Text { text: "Audio"; color: design.textSecondary; font.pixelSize: design.fontCaption; font.bold: true }
                            Text { text: ((previewData.audioBytes || 0) / 1048576).toFixed(1) + " MiB"; color: design.textPrimary; font.pixelSize: design.fontBody; Layout.fillWidth: true }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: design.space8
                            Text { text: "Espacio disponible"; color: design.textSecondary; font.pixelSize: design.fontCaption; font.bold: true }
                            Text { text: (previewData.availableBytes >= 0 ? (previewData.availableBytes / 1048576).toFixed(1) + " MiB" : "desconocido"); color: design.textPrimary; font.pixelSize: design.fontBody; Layout.fillWidth: true }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 1
                            color: design.border
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: design.space8
                            Text { text: "Estado"; color: design.textSecondary; font.pixelSize: design.fontCaption; font.bold: true }
                            Text {
                                color: previewData.extensionError || (previewData.availableBytes >= 0 && previewData.audioBytes > previewData.availableBytes) ? design.warning : design.success
                                font.pixelSize: design.fontBody
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                text: (previewData.needsWav || 0) > 0
                                    ? "Pendientes de conversión: " + previewData.pendingWav.join(", ")
                                    : (previewData.missing || 0) > 0
                                    ? "Archivos ausentes que se omitirán: " + previewData.missing
                                    : (previewData.extensionError ? previewData.extensionError : "Listo para exportar")
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: design.space8
                            Text { text: "My Tags / Bancos"; color: design.textSecondary; font.pixelSize: design.fontCaption; font.bold: true }
                            Text {
                                text: ((previewData.tags || 0) + (previewData.banks || 0) > 0
                                    ? "My Tags: " + (previewData.tags || 0) + " · Bancos: " + (previewData.banks || 0)
                                    : "—")
                                color: design.textPrimary
                                font.pixelSize: design.fontBody
                                Layout.fillWidth: true
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            text: "La biblioteca del destino se reemplaza por esta selección. No se fusiona con otras listas del USB."
                            wrapMode: Text.WordWrap
                            color: design.textSecondary
                            font.pixelSize: design.fontCaption
                        }

                        Label {
                            visible: previewData.availableBytes >= 0 && previewData.audioBytes > previewData.availableBytes
                            Layout.fillWidth: true
                            text: "El audio supera el espacio libre; revisa el destino (una exportación incremental puede reutilizar archivos)."
                            wrapMode: Text.WordWrap
                            color: design.warning
                            font.pixelSize: design.fontCaption
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: design.space8
                Item { Layout.fillWidth: true }
                OdeButton {
                    visible: (previewData.needsWav || 0) > 0
                    text: "Convertir pistas pendientes…"
                    enabled: !converter.running
                    onClicked: {
                        converter.addPaths(previewData.pendingWav)
                        exportConfirm.close()
                        converterWin.show()
                    }
                }
                OdeButton {
                    text: "Cancelar"
                    onClicked: {
                        mainWindow.analyzeBeforeExport = false
                        exportConfirm.close()
                    }
                }
                OdeButton {
                    primary: true
                    text: "Exportar"
                    enabled: previewData.tracks > previewData.missing
                        && (previewData.needsWav || 0) === 0 && !previewData.extensionError
                    onClicked: {
                        if (mainWindow.analyzeBeforeExport) {
                            mainWindow.waitingForAnalysis = true
                            analysis.analyzeTracks(exporter.selectedTrackIds(), exporter.useWavForFlac)
                        } else exporter.exportTo(mainWindow.pendingExportPath)
                        mainWindow.analyzeBeforeExport = false
                        exportConfirm.close()
                    }
                }
            }
        }
    }
}
