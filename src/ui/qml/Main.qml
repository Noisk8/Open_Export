import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import QtCore

ApplicationWindow {
    id: window
    visible: true
    width: 1440
    height: 800
    minimumWidth: 1000
    minimumHeight: 700
    title: qsTr("Open Deck Export")
    color: design.bg
    palette.window: design.panel
    palette.windowText: design.textPrimary
    palette.base: design.bg
    palette.text: design.textPrimary
    palette.placeholderText: design.textSecondary
    palette.button: design.surface
    palette.buttonText: design.textPrimary
    palette.highlight: design.accent
    palette.highlightedText: design.textPrimary

    PreviewPlayer { id: preview }

    header: WindowControls { targetWindow: window }

    QtObject {
        id: design

        // ---- Colors ----
        readonly property color bg: "#101114"
        readonly property color panel: "#191B20"
        readonly property color surface: "#24272E"
        readonly property color border: "#2B2E35"
        readonly property color textPrimary: "#FFFFFF"
        readonly property color textSecondary: "#9CA3AF"
        readonly property color accent: "#EF4444"
        readonly property color success: "#22C55E"
        readonly property color warning: "#F59E0B"
        readonly property color error: "#EF4444"

        // ---- Spacing (8px grid) ----
        readonly property int space8: 8
        readonly property int space16: 16
        readonly property int space24: 24
        readonly property int space32: 32
        readonly property int space48: 48

        // Component metrics
        readonly property int listItemHeight: 44
        readonly property int buttonHeight: 44
        readonly property int buttonRadius: 10

        // ---- Shell metrics (S2) ----
        readonly property int railWidth: 220
        readonly property int railMinWidth: 160
        readonly property int railMaxWidth: 340
        readonly property int surfaceRadius: 14
        readonly property int chipRadius: 8
        readonly property int borderWidth: 1

        // ---- Typography (pixelSize scale) ----
        readonly property int fontDisplay: 22
        readonly property int fontHeading: 15
        readonly property int fontBody: 13
        readonly property int fontCaption: 11
        readonly property int fontSmall: 10
    }

    readonly property color bg: design.bg
    readonly property color panel: design.panel
    readonly property color raised: design.surface
    readonly property color border: design.border
    readonly property color textPrimary: design.textPrimary
    readonly property color textSecondary: design.textSecondary
    readonly property color accent: design.accent
    readonly property color success: design.success
    readonly property color warning: design.warning
    property var missingTracksModel: []
    property int trackToRelocate: 0

    onClosing: (event) => {
        if (exporter.running || analysis.running || converter.running || library.importing) {
            event.accepted = false
            window.setStatus("Hay tareas en curso. Espera a que terminen o cancélalas antes de cerrar.", false)
        }
    }

    // Playlist that receives the tracks added with the "+" button.
    property int selectedPlaylistId: 0
    property string selectedPlaylistName: ""
    property bool selectedIsFolder: false
    property var exportIds: []
    property int playlistRevision: 0
    function refreshFolders() { playlistRevision++; }
    function createNode(folder) {
        const id = playlists.createPlaylist(newPlaylistName.text, folderDestination.currentValue || 0, folder)
        if (id > 0) {
            selectedPlaylistId = id
            selectedPlaylistName = newPlaylistName.text.trim()
            selectedIsFolder = folder
            tracks.playlistId = folder ? 0 : id
            newPlaylistName.text = ""
        }
    }
    Connections {
        target: playlists
        function onPlaylistsChanged() { window.refreshFolders() }
        function onErrorChanged() { if (playlists.lastError.length) window.setStatus(playlists.lastError, false) }
    }
    FileDialog {
        id: importFilesDialog
        title: "Importar música"
        fileMode: FileDialog.OpenFiles
        nameFilters: ["Audio (*.mp3 *.wav *.flac *.aiff *.aif *.m4a *.aac *.ogg)", "Todos los archivos (*)"]
        onAccepted: library.importAsync(selectedFiles)
    }
    FileDialog {
        id: extensionDialog
        title: "Cargar My Tags y bancos de hot cues"
        nameFilters: ["Configuración JSON (*.json)"]
        onAccepted: {
            exporter.extensionFile = selectedFile.toString()
            devicePopup.open()
        }
        onRejected: devicePopup.open()
    }
    FolderDialog {
        id: importFolderDialog
        title: "Importar carpeta de música"
        onAccepted: library.importAsync([selectedFolder])
    }

    // The track table hides columns that do not fit in a narrow window.
    readonly property bool showArtist: centralPane.width > 600
    readonly property bool showDetails: centralPane.width > 850
    readonly property bool canMoveTracks: tracks.playlistId > 0 && trackSort.currentIndex === 0 && !descending.checked
    Settings {
        id: tableSettings
        category: "TrackTable"
        property var columnOrder: ["number", "title", "artist", "bpm", "key", "duration", "status"]
        property var weights: ({number: 32, title: 220, artist: 125, bpm: 54, key: 44, duration: 54, status: 72})
    }
    readonly property var visibleColumns: tableSettings.columnOrder.filter(key =>
        key === "title" || key === "number" || (key === "artist" ? showArtist : showDetails))

    component TrackColumns: Row {
        id: cells
        property bool header: false
        property var values
        property int analysisStatus: 0
        property bool missing: false
        Layout.fillWidth: true
        Layout.minimumWidth: 120
        Layout.preferredHeight: cells.header ? 28 : design.listItemHeight
        Layout.fillHeight: !cells.header
        readonly property real total: window.visibleColumns.reduce((sum, key) => sum + tableSettings.weights[key], 0)
        Repeater {
            id: cellItems
            model: window.visibleColumns
            delegate: Item {
                id: cell
                objectName: cells.header ? "header_" + modelData : ""
                required property string modelData
                required property int index
                width: cells.width * tableSettings.weights[modelData] / cells.total
                height: cells.height
                Rectangle {
                    visible: !cells.header && cell.modelData === "status"
                    anchors.centerIn: parent
                    width: 64
                    height: 20
                    radius: 10
                    color: cells.analysisStatus === 2 ? design.success
                        : cells.analysisStatus === 3 ? design.accent
                        : cells.analysisStatus === 1 ? design.warning
                        : "#3B4048"
                    Text {
                        anchors.centerIn: parent
                        text: cells.values[cell.modelData]
                        color: "#FFFFFF"
                        font.pixelSize: 10
                        font.bold: true
                    }
                }
                Text {
                    visible: cells.header || cell.modelData !== "status"
                    anchors.fill: parent
                    anchors.rightMargin: 5
                    verticalAlignment: Text.AlignVCenter
                    horizontalAlignment: cell.modelData === "number" ? Text.AlignHCenter : Text.AlignLeft
                    elide: Text.ElideRight
                    text: cells.values[cell.modelData]
                    font.pixelSize: cells.header ? 12 : 13
                    font.bold: cells.header
                    color: cells.header ? window.textSecondary
                        : cell.modelData === "bpm" || (cell.modelData === "title" && cells.missing) ? window.accent
                        : cell.modelData === "title" ? window.textPrimary : window.textSecondary
                }
                MouseArea {
                    anchors.fill: parent
                    enabled: cells.header
                    cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                    onReleased: mouse => {
                        const x = mapToItem(cells, mouse.x, 0).x
                        const order = tableSettings.columnOrder.slice()
                        for (let i = 0; i < cellItems.count; ++i) {
                            const target = cellItems.itemAt(i)
                            if (target === cell || x < target.x || x >= target.x + target.width) continue
                            const destination = order.indexOf(target.modelData)
                            order.splice(order.indexOf(cell.modelData), 1)
                            order.splice(destination, 0, cell.modelData)
                            tableSettings.columnOrder = order
                            return
                        }
                    }
                }
                Rectangle {
                    visible: cells.header && cell.index + 1 < cellItems.count
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    width: 1
                    height: 14
                    color: window.border
                    MouseArea {
                        anchors.centerIn: parent
                        width: 8
                        height: 26
                        cursorShape: Qt.SplitHCursor
                        property real startX
                        property real leftWeight
                        property real rightWeight
                        onPressed: mouse => {
                            startX = mapToItem(cells, mouse.x, 0).x
                            leftWeight = tableSettings.weights[cell.modelData]
                            rightWeight = tableSettings.weights[window.visibleColumns[cell.index + 1]]
                        }
                        onPositionChanged: mouse => {
                            if (!pressed) return
                            const scale = cells.total / cells.width
                            const minimum = Math.min(28 * scale, leftWeight, rightWeight)
                            const delta = Math.max(minimum - leftWeight, Math.min(rightWeight - minimum,
                                    (mapToItem(cells, mouse.x, 0).x - startX) * scale))
                            const weights = Object.assign({}, tableSettings.weights)
                            weights[cell.modelData] = leftWeight + delta
                            weights[window.visibleColumns[cell.index + 1]] = rightWeight - delta
                            tableSettings.weights = weights
                        }
                    }
                }
            }
        }
    }

    function statusLabel(s) {
        switch (s) {
        case 2: return "Analizada"
        case 1: return "Analizando"
        case 3: return "Error"
        default: return "Sin analizar"
        }
    }

    function formatDuration(secs) {
        if (!secs || secs <= 0) return "--:--"
        const total = Math.round(secs)
        const m = Math.floor(total / 60)
        const s = (total % 60).toString().padStart(2, "0")
        return m + ":" + s
    }

    Timer {
        id: missingNoticeTimer
        interval: 6000
        onTriggered: exportStatus.text = ""
    }

    function setStatus(message, ok) {
        missingNoticeTimer.stop()
        exportStatus.text = message
        exportStatus.color = ok ? window.success : window.accent
    }

    Popup {
        id: removeTracksDialog
        anchors.centerIn: Overlay.overlay
        width: Math.min(460, window.width - 48)
        modal: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        property bool missingOnly: false
        property var trackIds: []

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
                    text: removeTracksDialog.missingOnly ? "Quitar pistas sin archivo" : "Eliminar de la biblioteca"
                    color: window.textPrimary
                    font.pixelSize: design.fontHeading
                    font.bold: true
                    wrapMode: Text.WordWrap
                }

                Label {
                    Layout.fillWidth: true
                    text: removeTracksDialog.missingOnly ? "Se quitarán hasta " + removeTracksDialog.trackIds.length
                        + " pistas de la biblioteca y de sus listas, incluidos sus cues y análisis. "
                        + "Los archivos de audio se conservan. Si la música está en un disco desconectado, conéctalo primero."
                        : (removeTracksDialog.trackIds.length === 1
                            ? "Se eliminará «" + library.trackTitle(removeTracksDialog.trackIds[0]) + "»"
                            : "Se eliminarán " + removeTracksDialog.trackIds.length + " canciones")
                            + " de la biblioteca y de todas sus listas, incluidos sus cues y análisis. Los archivos de audio se conservan."
                    wrapMode: Text.WordWrap
                    color: window.textSecondary
                    font.pixelSize: design.fontBody
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: design.space8
                    Item { Layout.fillWidth: true }
                    OdeButton {
                        text: "Cancelar"
                        onClicked: removeTracksDialog.close()
                    }
                    OdeButton {
                        primary: true
                        text: "Quitar pistas"
                        onClicked: {
                            const n = removeTracksDialog.missingOnly
                                ? library.removeMissing(removeTracksDialog.trackIds)
                                : library.removeTracks(removeTracksDialog.trackIds)
                            if (n >= 0 && !removeTracksDialog.missingOnly) tracks.clearSelection()
                            window.setStatus(n < 0 ? "No se pudieron quitar las pistas"
                                : n === 0 ? "Las pistas ya están disponibles o se quitaron anteriormente"
                                : ("Pistas quitadas de la biblioteca: " + n), n >= 0)
                            missingNoticeTimer.restart()
                            removeTracksDialog.close()
                        }
                    }
                }
            }
        }
    }

    Popup {
        id: reanalyzeConfirmDialog
        anchors.centerIn: Overlay.overlay
        width: Math.min(520, window.width - 48)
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
                    text: "Reanalizar toda la biblioteca"
                    color: window.textPrimary
                    font.pixelSize: design.fontHeading
                    font.bold: true
                    wrapMode: Text.WordWrap
                }

                Label {
                    Layout.fillWidth: true
                    text: "Esto volverá a analizar todas las pistas de la biblioteca, "
                        + "incluidas las que ya tienen análisis. Se recalculará el BPM desde el audio, ignorando la etiqueta. Se actualizarán "
                        + "la tonalidad, el beat grid y la waveform. Puede tardar varios minutos si hay mucha música."
                    wrapMode: Text.WordWrap
                    color: window.textSecondary
                    font.pixelSize: design.fontBody
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: design.space8
                    Item { Layout.fillWidth: true }
                    OdeButton {
                        text: "Cancelar"
                        onClicked: reanalyzeConfirmDialog.close()
                    }
                    OdeButton {
                        primary: true
                        text: "Reanalizar todo"
                        onClicked: {
                            analysis.reanalyzeAll()
                            reanalyzeConfirmDialog.close()
                        }
                    }
                }
            }
        }
    }

    Popup {
        id: missingTracksDialog
        anchors.centerIn: Overlay.overlay
        width: Math.min(680, window.width - 48)
        height: Math.min(460, window.height - 48)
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
                    text: "Pistas sin archivo"
                    color: window.textPrimary
                    font.pixelSize: design.fontHeading
                    font.bold: true
                    wrapMode: Text.WordWrap
                }

                Label {
                    Layout.fillWidth: true
                    text: "Selecciona cada pista y busca su archivo en el disco. Los archivos de audio no se modifican; solo se actualiza la ruta guardada en la biblioteca."
                    wrapMode: Text.WordWrap
                    color: window.textSecondary
                    font.pixelSize: design.fontCaption
                }

                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    model: missingTracksModel
                    delegate: Rectangle {
                        width: ListView.view.width
                        height: design.listItemHeight
                        color: design.surface
                        radius: design.chipRadius
                        border.color: design.border
                        border.width: design.borderWidth
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 12
                            Text {
                                text: model.title
                                color: window.textPrimary
                                font.pixelSize: design.fontBody
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            Text {
                                text: model.artist
                                color: window.textSecondary
                                font.pixelSize: design.fontSmall
                                elide: Text.ElideRight
                                Layout.preferredWidth: 150
                            }
                            OdeButton {
                                Layout.preferredWidth: 110
                                Layout.preferredHeight: 28
                                text: "Buscar archivo…"
                                onClicked: {
                                    trackToRelocate = model.id
                                    relocateFileDialog.open()
                                }
                            }
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: design.space8
                    Item { Layout.fillWidth: true }
                    OdeButton {
                        primary: true
                        text: "Listo"
                        onClicked: missingTracksDialog.close()
                    }
                }
            }
        }

        onOpened: {
            const ids = library.missingTrackIds()
            missingTracksModel = ids.map(id => ({
                id: id,
                title: library.trackTitle(id) || "(sin título)",
                artist: library.trackArtist(id) || "—",
                path: library.trackExpectedPath(id)
            }))
        }
    }

    FileDialog {
        id: relocateFileDialog
        nameFilters: ["Archivos de audio (*.mp3 *.wav *.flac *.aiff *.m4a *.aac *.ogg)"]
        onAccepted: {
            if (trackToRelocate > 0) {
                const ok = library.relocateTrack(trackToRelocate, fileUrl.path)
                window.setStatus(ok ? "Archivo relocalizado" : "No se pudo relocalizar el archivo", ok)
                trackToRelocate = 0
            }
        }
    }

    property string pendingExportPath: ""
    property bool waitingForAnalysis: false
    property bool analyzeBeforeExport: false
    property var exportPreview: ({})
    function doExport(destination) {
        openExportConfirmation(destination, false)
    }
    function openExportConfirmation(destination, withAnalysis) {
        if (waitingForAnalysis || exporter.running) return
        analyzeBeforeExport = withAnalysis === true
        devicePopup.close()
        exportPreview = exporter.summary(destination)
        pendingExportPath = exportPreview.destination
        exportConfirm.open()
    }
    function analyzeAndExport(destination) {
        openExportConfirmation(destination, true)
    }
    Popup {
        id: exportConfirm
        anchors.centerIn: Overlay.overlay
        width: Math.min(700, window.width - 48)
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
                    color: window.textPrimary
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
                        height: Math.min(window.height * 0.45, previewColumn.implicitHeight || 300)
                        ColumnLayout {
                            id: previewColumn
                            spacing: 12
                            width: exportConfirm.width - design.space48

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: design.space8
                                Text { text: "Destino"; color: window.textSecondary; font.pixelSize: design.fontCaption; font.bold: true }
                                Text { text: window.exportPreview.destination || "—"; color: window.textPrimary; font.pixelSize: design.fontBody; elide: Text.ElideRight; Layout.fillWidth: true }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: design.space8
                                Text { text: "Listas"; color: window.textSecondary; font.pixelSize: design.fontCaption; font.bold: true }
                                Text { text: (window.exportPreview.playlists || 0) + " listas · " + (window.exportPreview.tracks || 0) + " pistas únicas"; color: window.textPrimary; font.pixelSize: design.fontBody; Layout.fillWidth: true }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: design.space8
                                Text { text: "Audio"; color: window.textSecondary; font.pixelSize: design.fontCaption; font.bold: true }
                                Text { text: ((window.exportPreview.audioBytes || 0) / 1048576).toFixed(1) + " MiB"; color: window.textPrimary; font.pixelSize: design.fontBody; Layout.fillWidth: true }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: design.space8
                                Text { text: "Espacio disponible"; color: window.textSecondary; font.pixelSize: design.fontCaption; font.bold: true }
                                Text { text: (window.exportPreview.availableBytes >= 0 ? (window.exportPreview.availableBytes / 1048576).toFixed(1) + " MiB" : "desconocido"); color: window.textPrimary; font.pixelSize: design.fontBody; Layout.fillWidth: true }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 1
                                color: design.border
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: design.space8
                                Text { text: "Estado"; color: window.textSecondary; font.pixelSize: design.fontCaption; font.bold: true }
                                Text {
                                    color: window.exportPreview.extensionError || (window.exportPreview.availableBytes >= 0 && window.exportPreview.audioBytes > window.exportPreview.availableBytes) ? window.warning : window.success
                                    font.pixelSize: design.fontBody
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    text: (window.exportPreview.needsWav || 0) > 0
                                        ? "Pendientes de conversión: " + window.exportPreview.pendingWav.join(", ")
                                        : (window.exportPreview.missing || 0) > 0
                                        ? "Archivos ausentes que se omitirán: " + window.exportPreview.missing
                                        : (window.exportPreview.extensionError ? window.exportPreview.extensionError : "Listo para exportar")
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: design.space8
                                Text { text: "My Tags / Bancos"; color: window.textSecondary; font.pixelSize: design.fontCaption; font.bold: true }
                                Text {
                                    text: ((window.exportPreview.tags || 0) + (window.exportPreview.banks || 0) > 0
                                        ? "My Tags: " + (window.exportPreview.tags || 0) + " · Bancos: " + (window.exportPreview.banks || 0)
                                        : "—")
                                    color: window.textPrimary
                                    font.pixelSize: design.fontBody
                                    Layout.fillWidth: true
                                }
                            }

                            Label {
                                Layout.fillWidth: true
                                text: "La biblioteca del destino se reemplaza por esta selección. No se fusiona con otras listas del USB."
                                wrapMode: Text.WordWrap
                                color: window.textSecondary
                                font.pixelSize: design.fontCaption
                            }

                            Label {
                                visible: window.exportPreview.availableBytes >= 0 && window.exportPreview.audioBytes > window.exportPreview.availableBytes
                                Layout.fillWidth: true
                                text: "El audio supera el espacio libre; revisa el destino (una exportación incremental puede reutilizar archivos)."
                                wrapMode: Text.WordWrap
                                color: window.warning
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
                        visible: (window.exportPreview.needsWav || 0) > 0
                        text: "Convertir pistas pendientes…"
                        enabled: !converter.running
                        onClicked: {
                            converter.addPaths(window.exportPreview.pendingWav)
                            exportConfirm.close()
                            converterWindow.show()
                        }
                    }
                    OdeButton {
                        text: "Cancelar"
                        onClicked: {
                            window.analyzeBeforeExport = false
                            exportConfirm.close()
                        }
                    }
                    OdeButton {
                        primary: true
                        text: "Exportar"
                        enabled: window.exportPreview.tracks > window.exportPreview.missing
                            && (window.exportPreview.needsWav || 0) === 0 && !window.exportPreview.extensionError
                        onClicked: {
                            if (window.analyzeBeforeExport) {
                                window.waitingForAnalysis = true
                                analysis.analyzeTracks(exporter.selectedTrackIds(), exporter.useWavForFlac)
                            } else exporter.exportTo(window.pendingExportPath)
                            window.analyzeBeforeExport = false
                            exportConfirm.close()
                        }
                    }
                }
            }
        }
    }

    Connections {
        target: exporter
        function onFinished(ok, message) {
            window.setStatus(message, ok)
            devices.refresh()
        }
    }

    Connections {
        target: analysis
        function onFinished(analyzed, failed) {
            if (window.waitingForAnalysis) {
                window.waitingForAnalysis = false
                window.setStatus("Análisis terminado", true)
                if (!analysis.cancelled && failed === 0) exporter.exportTo(window.pendingExportPath)
                else window.setStatus("Quedan pistas sin analizar. Revisa el resultado antes de exportar.", false)
            }
        }
    }

    // Fallback for a folder that is not a removable volume (a test directory,
    // for example).
    FolderDialog {
        id: folderDialog
        title: "Elige la carpeta raíz del USB (o una carpeta de prueba)"
        onAccepted: window.doExport(selectedFolder)
    }

    // The export button lists the USB sticks that are actually plugged in.
    Popup {
        id: devicePopup
        anchors.centerIn: Overlay.overlay
        width: Math.min(560, window.width - 40)
        height: Math.min(680, window.height - 40)
        modal: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        onOpened: {
            // Si el usuario está parado sobre una lista y aún no eligió qué
            // exportar, preseleccionar solo esa lista en lugar de todas.
            if (window.selectedPlaylistId > 0
                && window.exportIds.length === 0
                && exporter.allPlaylists) {
                exporter.allPlaylists = false
                window.exportIds = [window.selectedPlaylistId]
                exporter.selectedPlaylists = window.exportIds
            }
        }
        background: Rectangle {
            color: design.surface
            border.color: design.border
            border.width: design.borderWidth
            radius: design.surfaceRadius
            Behavior on opacity { NumberAnimation { duration: 150 } }
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: design.space24
            spacing: design.space16

            RowLayout {
                Layout.fillWidth: true
                Text {
                    text: "MEMORIAS USB DETECTADAS"
                    color: window.textPrimary
                    font.pixelSize: design.fontHeading
                    font.bold: true
                    Layout.fillWidth: true
                }
                OdeButton {
                    Layout.preferredHeight: design.buttonHeight
                    text: "Actualizar"
                    onClicked: devices.refresh()
                }
            }

            OdeCheckBox {
                text: "Exportar todas las playlists"
                checked: exporter.allPlaylists
                onToggled: exporter.allPlaylists = checked
            }
            ListView {
                Layout.fillWidth: true
                Layout.preferredHeight: 120
                visible: !exporter.allPlaylists
                model: playlists
                clip: true
                delegate: OdeCheckBox {
                    width: ListView.view.width
                    text: "  ".repeat(model.depth) + (model.isFolder ? "▸ " : "♫ ") + model.name
                    checked: window.exportIds.indexOf(model.playlistId) >= 0
                    onToggled: {
                        let ids = window.exportIds.slice()
                        if (checked) ids.push(model.playlistId)
                        else ids = ids.filter(id => id !== model.playlistId)
                        window.exportIds = ids
                        exporter.selectedPlaylists = ids
                    }
                }
            }
            // Warn when the analysis has not been run: without it the ANLZ
            // files have no beat grid, key or waveform.
            Rectangle {
                Layout.fillWidth: true
                visible: analysis.pendingCount > 0
                Layout.preferredHeight: warningColumn.implicitHeight + design.space16
                radius: design.chipRadius
                color: "#2E2412"
                border.color: window.warning
                border.width: design.borderWidth
                ColumnLayout {
                    id: warningColumn
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: design.space8
                    Text {
                        Layout.fillWidth: true
                        text: analysis.pendingCount + " pistas sin analizar: el beat grid, la tonalidad y la waveform saldrán vacíos. Pulsa «Analizar ahora» o usa «Analizar y exportar» en el dispositivo."
                        color: window.warning
                        font.pixelSize: design.fontCaption
                        wrapMode: Text.WordWrap
                    }
                    OdeButton {
                        Layout.preferredHeight: 30
                        text: analysis.running ? "Analizando…" : "Analizar ahora"
                        enabled: !analysis.running && analysis.ffmpegAvailable
                        onClicked: analysis.analyzeAll()
                    }
                }
            }

            // No device connected.
            Column {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: devices.deviceCount === 0
                spacing: design.space16
                Text {
                    width: parent.width
                    text: "No se detectó ninguna memoria USB"
                    color: window.textPrimary
                    font.pixelSize: design.fontHeading
                    horizontalAlignment: Text.AlignHCenter
                }
                Text {
                    width: parent.width
                    text: "Conecta un pendrive formateado en FAT32 y pulsa «Actualizar». Los volúmenes internos se excluyen automáticamente."
                    color: window.textSecondary
                    font.pixelSize: design.fontCaption
                    wrapMode: Text.WordWrap
                    horizontalAlignment: Text.AlignHCenter
                }
            }

            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: devices
                visible: devices.deviceCount > 0
                spacing: design.space8
                delegate: Rectangle {
                    width: ListView.view.width
                    height: design.listItemHeight
                    radius: design.chipRadius
                    color: design.surface
                    border.color: model.fat32 ? design.success : design.warning
                    border.width: design.borderWidth
                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 12
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 4
                            RowLayout {
                                Layout.fillWidth: true
                                Text {
                                    text: "▣  " + model.name
                                    color: window.textPrimary
                                    font.pixelSize: design.fontHeading
                                    font.bold: true
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                }
                                Text {
                                    text: model.fat32 ? "FAT32" : model.fileSystem.toUpperCase()
                                    color: model.fat32 ? design.success : design.warning
                                    font.pixelSize: design.fontCaption
                                }
                            }
                            Text {
                                Layout.fillWidth: true
                                text: model.summary
                                color: window.textSecondary
                                font.pixelSize: design.fontCaption
                                elide: Text.ElideRight
                            }
                            Text {
                                text: model.writable ? "Escribible" : "Sólo lectura"
                                color: model.writable ? window.textSecondary : window.accent
                                font.pixelSize: design.fontCaption
                            }
                        }
                        RowLayout {
                            spacing: design.space8
                            Layout.alignment: Qt.AlignVCenter
                            OdeButton {
                                Layout.preferredWidth: 150
                                Layout.preferredHeight: 32
                                visible: analysis.pendingCount > 0 && !analysis.running
                                enabled: model.writable && analysis.ffmpegAvailable
                                text: "Analizar + exportar"
                                onClicked: window.analyzeAndExport(model.rootPath)
                            }
                            OdeButton {
                                Layout.preferredWidth: 116
                                Layout.preferredHeight: 32
                                Layout.alignment: Qt.AlignVCenter
                                text: "Exportar aquí"
                                primary: true
                                enabled: model.writable
                                onClicked: window.doExport(model.rootPath)
                            }
                        }
                    }
                }
            }

            OdeCheckBox {
                Layout.fillWidth: true
                text: "Audio compatible con XDJ-RX original"
                checked: exporter.xdjRxProfile
                onToggled: exporter.xdjRxProfile = checked
            }
            OdeCheckBox {
                Layout.fillWidth: true
                text: "OneLibrary (exportLibrary.db)"
                checked: exporter.writeDeviceLibrary
                onToggled: exporter.writeDeviceLibrary = checked
            }
            OdeCheckBox {
                Layout.fillWidth: true
                text: "Exportar los FLAC como WAV verificado"
                enabled: !exporter.xdjRxProfile
                checked: exporter.useWavForFlac
                onToggled: exporter.useWavForFlac = checked
            }
            OdeCheckBox {
                Layout.fillWidth: true
                text: "Exportación incremental (reutilizar audio y ANLZ sin cambios)"
                checked: exporter.incremental
                onToggled: exporter.incremental = checked
            }

            RowLayout {
                Layout.fillWidth: true
                OdeButton {
                    text: exporter.extensionFile.length ? "Cambiar JSON…" : "My Tags y bancos…"
                    onClicked: { devicePopup.close(); extensionDialog.open() }
                }
                Label {
                    Layout.fillWidth: true
                    visible: exporter.extensionFile.length > 0
                    text: exporter.extensionFile.split("/").pop()
                    elide: Text.ElideMiddle
                }
                OdeButton {
                    visible: exporter.extensionFile.length > 0
                    text: "Quitar JSON"
                    onClicked: exporter.extensionFile = ""
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: design.space8
                OdeButton {
                    Layout.preferredWidth: 140
                    Layout.preferredHeight: design.buttonHeight
                    text: "Otra carpeta…"
                    onClicked: { devicePopup.close(); folderDialog.open() }
                }
                Item { Layout.fillWidth: true }
                OdeButton {
                    Layout.preferredWidth: 90
                    Layout.preferredHeight: design.buttonHeight
                    text: "Cerrar"
                    onClicked: devicePopup.close()
                }
            }
        }
    }

    // Fase 3: hot cues, memory cues and loops of the selected track.
    Popup {
        id: cuePopup
        property string audioPath: ""
        anchors.centerIn: Overlay.overlay
        width: Math.min(820, window.width - 40)
        height: Math.min(620, window.height - 40)
        modal: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        property string trackName: ""
        background: Rectangle {
            radius: 8
            color: window.panel
            border.color: window.border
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
                    color: window.textPrimary
                    font.pixelSize: design.fontHeading
                    font.bold: true
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                }
                Text {
                    text: cues.cueCount + " cues"
                    color: window.textSecondary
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
                    color: window.raised
                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: design.space8
                        spacing: 10
                        Rectangle {
                            Layout.preferredWidth: 66
                            Layout.preferredHeight: 22
                            radius: 4
                            color: design.bg
                            Text {
                                anchors.centerIn: parent
                                text: model.label
                                color: model.kind === 0 ? window.accent : window.success
                                font.pixelSize: design.fontCaption
                                font.bold: true
                            }
                        }
                        Text {
                            text: cues.timeLabel(model.time)
                                  + (model.kind === 2 ? " → " + cues.timeLabel(model.loopTime) : "")
                            color: window.textPrimary
                            font.pixelSize: 12
                            Layout.preferredWidth: 130
                        }
                        Text {
                            Layout.fillWidth: true
                            text: model.comment || model.name || "—"
                            color: window.textSecondary
                            font.pixelSize: design.fontCaption
                            elide: Text.ElideRight
                        }
                        OdeButton { text: "▶"; enabled: preview.available; onClicked: preview.play(cuePopup.audioPath, model.time, cuePopup.trackName) }
                        OdeButton {
                            Layout.preferredWidth: 32
                            Layout.preferredHeight: 28
                            text: "✕"
                            onClicked: cues.removeCue(index)
                        }
                    }
                }
            }

            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: window.border }

            GridLayout {
                Layout.fillWidth: true
                columns: 4
                rowSpacing: 6
                columnSpacing: 8

                ComboBox {
                    id: cueKind
                    Layout.fillWidth: true
                    model: ["Hot cue", "Memory cue", "Loop"]
                    background: Rectangle { radius: 4; color: design.bg; border.color: window.border; border.width: 1 }
                    contentItem: Text { text: cueKind.displayText; color: window.textPrimary; font.pixelSize: design.fontCaption; verticalAlignment: Text.AlignVCenter; leftPadding: 8 }
                }
                ComboBox {
                    id: cueHotNumber
                    Layout.fillWidth: true
                    visible: cueKind.currentIndex === 0
                    model: ["A", "B", "C", "D", "E", "F", "G", "H"]
                    background: Rectangle { radius: 4; color: design.bg; border.color: window.border; border.width: 1 }
                    contentItem: Text { text: cueHotNumber.displayText; color: window.textPrimary; font.pixelSize: design.fontCaption; verticalAlignment: Text.AlignVCenter; leftPadding: 8 }
                }
                ComboBox {
                    id: cueColor
                    Layout.fillWidth: true
                    model: ["Sin color", "Pink", "Red", "Orange", "Yellow", "Green", "Aqua", "Blue", "Purple"]
                    background: Rectangle { radius: 4; color: design.bg; border.color: window.border; border.width: 1 }
                    contentItem: Text { text: cueColor.displayText; color: window.textPrimary; font.pixelSize: design.fontCaption; verticalAlignment: Text.AlignVCenter; leftPadding: 8 }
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
                        if (!isFinite(t) || t < 0) { window.setStatus("Tiempo inválido", false); return }
                        cues.addCue(kind, t, kind === 2 && isFinite(end) ? end : t,
                                    hot, cueColor.currentIndex, cueName.text, cueComment.text)
                        cueTime.text = ""; cueLoopEnd.text = ""; cueName.text = ""; cueComment.text = ""
                    }
                }

                TextField {
                    id: cueTime
                    Layout.fillWidth: true
                    placeholderText: "Tiempo (s)"
                    color: window.textPrimary
                    background: Rectangle { radius: 4; color: design.bg; border.color: window.border; border.width: 1 }
                }
                TextField {
                    id: cueLoopEnd
                    Layout.fillWidth: true
                    visible: cueKind.currentIndex === 2
                    placeholderText: "Fin del loop (s)"
                    color: window.textPrimary
                    background: Rectangle { radius: 4; color: design.bg; border.color: window.border; border.width: 1 }
                }
                TextField {
                    id: cueName
                    Layout.fillWidth: true
                    placeholderText: "Nombre"
                    color: window.textPrimary
                    background: Rectangle { radius: 4; color: design.bg; border.color: window.border; border.width: 1 }
                }
                TextField {
                    id: cueComment
                    Layout.fillWidth: true
                    placeholderText: "Comentario"
                    color: window.textPrimary
                    background: Rectangle { radius: 4; color: design.bg; border.color: window.border; border.width: 1 }
                }
            }
            PlaybackBar { Layout.fillWidth: true; controller: preview }
        }
    }

    footer: ColumnLayout {
        spacing: 0
        PlaybackBar { Layout.fillWidth: true; controller: preview }
        ToolBar {
            Layout.fillWidth: true
            implicitHeight: 38
            RowLayout {
                anchors.fill: parent
                OdeButton { text: "Importar archivos…"; enabled: !library.importing; onClicked: importFilesDialog.open() }
                OdeButton { text: "Importar carpeta…"; enabled: !library.importing; onClicked: importFolderDialog.open() }
                OdeButton { text: "Cancelar importación"; visible: library.importing; onClicked: library.cancelImport() }
                Label { Layout.fillWidth: true; text: library.importStatus; elide: Text.ElideRight }
            }
        }
    }

    SplitView {
        anchors.fill: parent
        handle: Rectangle {
            implicitWidth: 2
            color: SplitHandle.hovered || SplitHandle.pressed ? window.accent : window.border
        }
        Rectangle {
            SplitView.minimumWidth: design.railMinWidth
            SplitView.preferredWidth: design.railWidth
            SplitView.maximumWidth: design.railMaxWidth
            color: panel

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: design.space16
                spacing: design.space8

                Text { text: "OPEN DECK"; color: textPrimary; font.pixelSize: design.fontDisplay; font.bold: true }
                Text { text: "EXPORT"; color: accent; font.pixelSize: design.fontDisplay; font.bold: true }

                Item { Layout.preferredHeight: 12 }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: border
                }

                Text { text: "Pasos"; color: textPrimary; font.pixelSize: design.fontCaption; font.bold: true }
                Text {
                    Layout.fillWidth: true
                    text: "1 · Arrastra tu música\n2 · Analiza la biblioteca\n3 · Crea una lista y pulsa +\n4 · Exporta al USB"
                    color: textSecondary
                    font.pixelSize: design.fontCaption
                    lineHeight: 1.5
                    wrapMode: Text.WordWrap
                }

                Item { Layout.preferredHeight: 6 }

                Rectangle {
                    Layout.fillWidth: true
                    color: design.surface
                    border.color: design.border
                    border.width: design.borderWidth
                    radius: design.surfaceRadius
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: design.space16
                        spacing: design.space8
                        Text { text: "ANÁLISIS"; color: textPrimary; font.pixelSize: design.fontCaption; font.bold: true }
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 24
                            radius: design.chipRadius
                            color: analysis.pendingCount > 0 ? design.warning : design.success
                            Text {
                                anchors.centerIn: parent
                                text: analysis.pendingCount > 0
                                    ? analysis.pendingCount + " pistas pendientes"
                                    : "Biblioteca analizada"
                                color: "#FFFFFF"
                                font.pixelSize: design.fontCaption
                                font.bold: true
                                wrapMode: Text.WordWrap
                            }
                        }
                OdeButton {
                    Layout.fillWidth: true
                    Layout.preferredHeight: design.buttonHeight
                    text: analysis.running ? "Analizando…" : "Analizar biblioteca"
                    enabled: !library.importing && !analysis.running && !exporter.running
                             && analysis.pendingCount > 0 && analysis.ffmpegAvailable
                    onClicked: analysis.analyzeAll()
                }
                // Re-análisis forzado: ignora si ya están analizadas y vuelve a
                // procesar toda la biblioteca (útil tras mejorar el detector).
                OdeButton {
                    Layout.fillWidth: true
                    Layout.preferredHeight: design.buttonHeight
                    text: analysis.running ? "Analizando…" : "Reanalizar toda la biblioteca"
                    enabled: !library.importing && !analysis.running && !exporter.running
                             && library.trackCount > 0 && analysis.ffmpegAvailable
                    onClicked: reanalyzeConfirmDialog.open()
                }
                // The tag and the estimate are stored side by side; these two
                // choose which one builds the grid for the current selection.
                OdeButton {
                    Layout.fillWidth: true
                    Layout.preferredHeight: design.buttonHeight
                    text: "BPM de la etiqueta (selección)"
                    enabled: !library.importing && !analysis.running && !exporter.running
                             && analysis.ffmpegAvailable
                    onClicked: analysis.chooseBpm(exporter.selectedTrackIds(), 1)
                }
                OdeButton {
                    Layout.fillWidth: true
                    Layout.preferredHeight: design.buttonHeight
                    text: "Recalcular BPM desde el audio (selección)"
                    enabled: !library.importing && !analysis.running && !exporter.running
                             && analysis.ffmpegAvailable
                    onClicked: analysis.chooseBpm(exporter.selectedTrackIds(), 2)
                }
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 4
                    radius: 2
                    color: border
                    visible: analysis.running
                    Rectangle {
                        width: parent.width * analysis.progress / 100
                        height: parent.height
                        radius: 2
                        color: accent
                    }
                }
                Text {
                    Layout.fillWidth: true
                    text: analysis.ffmpegAvailable ? analysis.statusText : "ffmpeg no encontrado"
                    color: analysis.ffmpegAvailable ? textSecondary : accent
                    font.pixelSize: design.fontSmall
                    wrapMode: Text.WordWrap
                }
                    }

                }

                Item { Layout.fillHeight: true }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    visible: library.missingCount > 0
                    Text {
                        Layout.fillWidth: true
                        text: library.missingCount + " pistas no se encuentran en su ubicación original. Se omitirán al exportar."
                        color: warning
                        font.pixelSize: design.fontSmall
                        wrapMode: Text.WordWrap
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        OdeButton {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 26
                            enabled: !library.importing && !analysis.running && !exporter.running
                            text: "Relocalizar todo"
                            onClicked: {
                                const n = library.relocateMissing()
                                window.setStatus(n > 0
                                    ? ("Relocalizadas " + n + " pistas")
                                    : library.missingCount === 0 ? "Todos los archivos están disponibles"
                                    : "No se encontraron los archivos; conecta el disco o quita las pistas ausentes",
                                    n > 0 || library.missingCount === 0)
                                missingNoticeTimer.restart()
                            }
                        }
                        OdeButton {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 26
                            enabled: !library.importing && !analysis.running && !exporter.running
                            text: "Ver pistas faltantes"
                            onClicked: missingTracksDialog.open()
                        }
                        OdeButton {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 26
                            enabled: !library.importing && !analysis.running && !exporter.running
                            text: "Quitar ausentes"
                            onClicked: {
                                const ids = library.missingTrackIds()
                                if (ids.length > 0) {
                                    removeTracksDialog.missingOnly = true
                                    removeTracksDialog.trackIds = ids
                                    removeTracksDialog.open()
                                }
                            }
                        }
                    }
                }

                Text {
                    Layout.fillWidth: true
                    text: playlists.totalTrackCount + " pistas en listas · " + library.trackCount + " en biblioteca"
                    color: success
                    font.pixelSize: design.fontCaption
                    wrapMode: Text.WordWrap
                    horizontalAlignment: Text.AlignHCenter
                }

                OdeButton {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 40
                    text: exporter.running ? "Exportando…" : "Exportar a USB…"
                    primary: true
                    enabled: library.trackCount > 0 && !library.importing && !exporter.running && !analysis.running
                    onClicked: { devices.refresh(); devicePopup.open() }
                }

                OdeButton {
                    Layout.fillWidth: true
                    Layout.preferredHeight: design.buttonHeight
                    text: "Convertir FLAC / OGG → WAV"
                    onClicked: converterWindow.show()
                }

                // Progress of the background export, so the window never looks
                // frozen while gigabytes are copied to the stick.
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 4
                    radius: 2
                    color: border
                    visible: exporter.running
                    Rectangle {
                        width: parent.width * exporter.progress / 100
                        height: parent.height
                        radius: 2
                        color: accent
                    }
                }
                Text {
                    Layout.fillWidth: true
                    visible: exporter.running
                    text: exporter.statusText
                    color: textSecondary
                    font.pixelSize: design.fontSmall
                    wrapMode: Text.WordWrap
                }
                OdeButton {
                    Layout.fillWidth: true
                    Layout.preferredHeight: design.buttonHeight
                    visible: exporter.running
                    text: "Cancelar exportación"
                    onClicked: exporter.cancel()
                }

                Text {
                    id: exportStatus
                    Layout.fillWidth: true
                    text: ""
                    color: textSecondary
                    font.pixelSize: design.fontCaption
                    wrapMode: Text.WordWrap
                }

                Text {
                    Layout.fillWidth: true
                    text: "Genera export.pdb + ANLZ para CDJ / XDJ-RX. Sin verificar en hardware."
                    color: textSecondary
                    font.pixelSize: design.fontSmall
                    wrapMode: Text.WordWrap
                }
            }
        }

        // ---- Central content ----------------------------------------------
        Rectangle {
            id: centralPane
            SplitView.fillWidth: true
            SplitView.minimumWidth: 440
            color: bg

            DropArea {
                id: dropArea
                anchors.fill: parent
                onDropped: (drop) => {
                    dropHighlight.visible = false
                    if (drop.hasUrls && !library.importing) {
                        library.importAsync(drop.urls, tracks.playlistId)
                        drop.accept(Qt.CopyAction)
                    }
                }
                onEntered: (drag) => {
                    if (!drag.hasUrls || library.importing || !(drag.supportedActions & Qt.CopyAction)) {
                        drag.accepted = false
                        return
                    }
                    drag.accept(Qt.CopyAction)
                    dropHighlight.visible = true
                }
                onExited: dropHighlight.visible = false

                Rectangle {
                    id: dropHighlight
                    anchors.fill: parent
                    visible: false
                    color: "transparent"
                    border.color: window.accent
                    border.width: 3
                }
            }

            // Empty state.
            Rectangle {
                anchors.centerIn: parent
                color: design.surface
                border.color: design.border
                border.width: design.borderWidth
                radius: design.surfaceRadius
                visible: library.trackCount === 0
                Column {
                    anchors.centerIn: parent
                    spacing: 10
                    width: 380

                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 76; height: 76; radius: 38
                    color: panel
                    border.color: accent
                    border.width: 2
                    Text {
                        anchors.centerIn: parent
                        text: "↓"
                        color: accent
                        font.pixelSize: 34
                    }
                }
                Text {
                    width: parent.width
                    text: "Arrastra tus canciones aquí"
                    color: textPrimary
                    font.pixelSize: design.fontDisplay
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                }
                Text {
                    width: parent.width
                    text: tracks.playlistId > 0
                        ? "Suelta archivos de audio o carpetas para añadirlos a «" + window.selectedPlaylistName + "»."
                        : "Suelta archivos de audio o carpetas para añadirlos a la biblioteca."
                    color: textSecondary
                    font.pixelSize: design.fontBody
                    wrapMode: Text.WordWrap
                    horizontalAlignment: Text.AlignHCenter
                }
                Text {
                    width: parent.width
                    text: "MP3 · WAV · FLAC · AIFF · M4A · AAC · OGG"
                    color: textSecondary
                    font.pixelSize: design.fontCaption
                    horizontalAlignment: Text.AlignHCenter
                }
                }
            }

            // Track table.
            Rectangle {
                anchors.fill: parent
                anchors.margins: design.space16
                color: design.surface
                border.color: design.border
                border.width: design.borderWidth
                radius: design.surfaceRadius
                visible: library.trackCount > 0
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: design.space16
                    spacing: design.space8

                RowLayout {
                    Layout.fillWidth: true
                    Text {
                        text: tracks.playlistId > 0 ? window.selectedPlaylistName : "BIBLIOTECA"
                        color: textPrimary
                        font.pixelSize: design.fontHeading
                        font.bold: true
                        Layout.fillWidth: true
                    }
                    Text {
                        text: tracks.count + " pistas"
                        color: textSecondary
                        font.pixelSize: 12
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    OdeButton { text: "Seleccionar todo"; onClicked: tracks.selectVisible() }
                    OdeButton { text: "Limpiar"; onClicked: tracks.clearSelection() }
                    OdeButton {
                        text: tracks.playlistId > 0 ? "Quitar" : "Añadir"
                        enabled: tracks.selectedIds.length > 0 && window.selectedPlaylistId > 0 && !window.selectedIsFolder
                        onClicked: {
                            if (playlists.editTracks(window.selectedPlaylistId, tracks.selectedIds, tracks.playlistId > 0)) tracks.clearSelection()
                        }
                    }
                    OdeButton {
                        text: "Eliminar…"
                        enabled: tracks.selectedIds.length > 0 && !library.importing
                        onClicked: {
                            removeTracksDialog.missingOnly = false
                            removeTracksDialog.trackIds = tracks.selectedIds.slice()
                            removeTracksDialog.open()
                        }
                    }
                    Label { text: tracks.selectedIds.length + " selec."; color: textSecondary }
                }
                RowLayout {
                    Label { text: "Ordenar"; color: textSecondary }
                    ComboBox {
                        id: trackSort
                        model: ["Orden del set", "Título", "Artista", "BPM", "Tono", "Duración"]
                        onActivated: tracks.sortBy(["", "title", "artist", "bpm", "key", "duration"][currentIndex], descending.checked)
                    }
                    OdeCheckBox {
                        id: descending
                        text: "Descendente"
                        onToggled: tracks.sortBy(["", "title", "artist", "bpm", "key", "duration"][trackSort.currentIndex], checked)
                    }
                }
                TextField {
                    Layout.fillWidth: true
                    placeholderText: "Buscar título, artista, álbum o género"
                    onTextChanged: tracks.search = text
                }
                Text {
                    visible: tracks.count === 0
                    text: tracks.search.length > 0 ? "No hay coincidencias." : "Lista vacía. Arrastra aquí archivos de audio o carpetas desde el gestor de archivos."
                    color: textSecondary
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }
                RowLayout {
                    spacing: 0
                    Layout.fillWidth: true
                    Layout.leftMargin: 6
                    Layout.rightMargin: 4
                    Item { Layout.preferredWidth: window.canMoveTracks ? 104 : 80 }
                    TrackColumns {
                        header: true
                        values: ({number: "#", title: "Título", artist: "Artista", bpm: "BPM", key: "Tono", duration: "Dur.", status: "Estado"})
                    }
                    Text { text: "+"; color: textSecondary; Layout.preferredWidth: 36; horizontalAlignment: Text.AlignHCenter }
                    Text { text: "Cues"; color: textSecondary; Layout.preferredWidth: 44; horizontalAlignment: Text.AlignHCenter }
                }

                Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: border }

                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: tracks
                    footer: Rectangle {
                        width: ListView.view.width
                        height: tracks.count > 0 && tracks.playlistId > 0 && trackSort.currentIndex === 0 && !descending.checked ? 30 : 0
                        visible: height > 0
                        color: raised
                        Text { anchors.centerIn: parent; text: "Soltar aquí para mover al final del set"; color: textSecondary; font.pixelSize: design.fontCaption }
                        DropArea {
                            anchors.fill: parent
                            keys: ["track-order"]
                            onDropped: (drop) => playlists.moveTrack(tracks.playlistId, drop.source.itemId, 0)
                        }
                    }
                    delegate: Rectangle {
                        width: ListView.view.width
                        height: 56
                        color: tracks.selectedIds.indexOf(model.trackId) >= 0
                            ? design.accent
                            : (rowHover.hovered ? "#353A42" : design.surface)
                        opacity: tracks.selectedIds.indexOf(model.trackId) >= 0 ? 0.92 : 1
                        radius: 10
                        border.color: design.border
                        border.width: design.borderWidth
                        // The tag and the estimate are stored apart: show both so
                        // the effective value in the row is explainable.
                        HoverHandler { id: rowHover }
                        ToolTip.visible: rowHover.hovered
                        ToolTip.text: "BPM etiqueta: "
                                      + (model.bpmTagged > 0 ? model.bpmTagged.toFixed(2) : "—")
                                      + "   BPM audio: "
                                      + (model.bpmDetected > 0 ? model.bpmDetected.toFixed(2) : "—")
                                      + "\nConfianza tonal relativa: " + Math.round(model.keyConfidence * 100) + "/100 (no es probabilidad)"
                                      + "\n? indica tono incierto. Beats estimados; compás no confirmado."
                        DropArea {
                            anchors.fill: parent
                            keys: ["track-order"]
                            onDropped: (drop) => {
                                if (tracks.playlistId > 0 && trackSort.currentIndex === 0 && !descending.checked)
                                    playlists.moveTrack(tracks.playlistId, drop.source.itemId, model.trackId)
                            }
                        }
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 6
                            anchors.rightMargin: 4
                            spacing: 0
                            DragHandle {
                                kind: "track-order"
                                itemId: model.trackId
                                visible: window.canMoveTracks
                                Layout.preferredWidth: 24
                            }
                            OdeCheckBox {
                                Layout.preferredWidth: 32
                                checked: tracks.selectedIds.indexOf(model.trackId) >= 0
                                onToggled: tracks.toggleSelection(model.trackId)
                            }
                            OdeButton {
                                Layout.preferredWidth: 40
                                Layout.rightMargin: 8
                                text: "▶"
                                enabled: preview.available
                                onClicked: preview.play(model.filePath, 0, model.title)
                            }
                            TrackColumns {
                                missing: model.missing
                                analysisStatus: model.analysisStatus
                                values: ({number: index + 1, title: (missing ? "⚠ " : "") + (model.title || "(sin título)"),
                                    artist: model.artist || "—", bpm: model.bpm > 0 ? model.bpm.toFixed(1) : "—",
                                    key: model.key ? model.key + (model.keyConfidence < 0.25 ? " ?" : "") : "—", duration: window.formatDuration(model.duration),
                                    status: window.statusLabel(model.analysisStatus)})
                            }
                            OdeButton {
                                Layout.preferredWidth: 36
                                Layout.preferredHeight: 30
                                text: tracks.playlistId > 0 ? "−" : "+"
                                enabled: window.selectedPlaylistId > 0 && !window.selectedIsFolder
                                ToolTip.visible: hovered
                                ToolTip.text: tracks.playlistId > 0 ? "Quitar de esta lista (conservar archivo)"
                                    : "Añadir a «" + window.selectedPlaylistName + "»"
                                onClicked: {
                                    const ok = tracks.playlistId > 0
                                        ? playlists.removeTrack(window.selectedPlaylistId, model.trackId)
                                        : playlists.addTrack(window.selectedPlaylistId, model.trackId)
                                    window.setStatus(ok ? "Lista actualizada" : "No se pudo actualizar la lista", ok)
                                }
                            }
                            OdeButton {
                                Layout.preferredWidth: 44
                                Layout.preferredHeight: 30
                                text: "Cues"
                                ToolTip.visible: hovered
                                ToolTip.text: "Editar hot cues, memory cues y loops"
                                onClicked: {
                                    cues.setTrack(model.trackId)
                                    cues.duration = model.duration
                                    cuePopup.trackName = model.title || model.filePath
                                    cuePopup.audioPath = model.filePath
                                    cuePopup.open()
                                }
                            }
                        }
                    }
                }
                }
            }
        }

        Rectangle {
            SplitView.preferredWidth: 272
            SplitView.minimumWidth: 244
            SplitView.maximumWidth: 440
            color: panel
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 12
                Text { text: "PLAYLISTS Y CARPETAS"; color: textPrimary; font.bold: true }
                Text {
                    text: window.selectedPlaylistId ? "Selección: " + window.selectedPlaylistName : "Crea una lista para organizar tu música"
                    color: textSecondary
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }
                OdeButton { text: "Toda la música / añadir pistas"; Layout.fillWidth: true; onClicked: tracks.playlistId = 0 }
                ListView {
                    id: playlistTree
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    model: playlists
                    clip: true
                    spacing: 3
                    delegate: Rectangle {
                        width: ListView.view.width
                        height: 40
                        color: model.playlistId === window.selectedPlaylistId ? "#3A2020" : raised
                        DropArea {
                            anchors.fill: parent
                            keys: ["playlist-order"]
                            onDropped: (drop) => playlists.movePlaylist(drop.source.itemId, model.parentId, model.playlistId)
                        }
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: Math.min(60, model.depth * 14)
                            DragHandle { kind: "playlist-order"; itemId: model.playlistId }
                            ItemDelegate {
                                Layout.fillWidth: true
                                text: (model.isFolder ? "▾ " : "♫ ") + model.name
                                contentItem: Text { text: parent.text; color: textPrimary; elide: Text.ElideRight; verticalAlignment: Text.AlignVCenter }
                                onClicked: {
                                    window.selectedPlaylistId = model.playlistId
                                    window.selectedPlaylistName = model.name
                                    window.selectedIsFolder = model.isFolder
                                    tracks.playlistId = model.isFolder ? 0 : model.playlistId
                                }
                            }
                            Label {
                                text: model.isFolder ? ""
                                    : model.trackCount + (playlists.playlistMissingCount(model.playlistId) > 0 ? "  ⚠" : "")
                                color: playlists.playlistMissingCount(model.playlistId) > 0 ? window.accent : textSecondary
                                rightPadding: 6
                            }
                        }
                    }
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 5
                    enabled: window.selectedPlaylistId > 0
                    OdeButton { text: "Nombre"; onClicked: { renameField.text = window.selectedPlaylistName; renameDialog.open() } }
                    OdeButton { text: "Mover"; onClicked: moveDialog.open() }
                    OdeButton { text: "Duplicar"; onClicked: playlists.duplicatePlaylist(window.selectedPlaylistId) }
                    OdeButton { text: "Exportar esta lista"; onClicked: {
                        exporter.allPlaylists = false
                        window.exportIds = [window.selectedPlaylistId]
                        exporter.selectedPlaylists = window.exportIds
                        devicePopup.open()
                    } }
                    OdeButton { objectName: "deletePlaylist"; text: "Eliminar"; onClicked: deleteDialog.open() }
                }
                Label { text: "Crear dentro de"; color: textSecondary }
                ComboBox {
                    id: folderDestination
                    Layout.fillWidth: true
                    model: { window.playlistRevision; return playlists.folders() }
                    textRole: "name"
                    valueRole: "id"
                }
                TextField { id: newPlaylistName; Layout.fillWidth: true; placeholderText: "Nombre de lista o carpeta"; onAccepted: window.createNode(false) }
                RowLayout {
                    OdeButton { text: "+ Lista"; onClicked: window.createNode(false) }
                    OdeButton { text: "+ Carpeta"; onClicked: window.createNode(true) }
                }
                Text { text: "Arrastra ⠿ para cambiar el orden. Usa Mover para cambiar de carpeta."; color: textSecondary; font.pixelSize: design.fontCaption; wrapMode: Text.WordWrap; Layout.fillWidth: true }
            }
        }
    }
    Dialog {
        id: moveDialog
        title: "Mover a carpeta"
        anchors.centerIn: Overlay.overlay
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        ComboBox {
            id: moveDestination
            model: { window.playlistRevision; return playlists.folders() }
            textRole: "name"
            valueRole: "id"
            width: 260
        }
        onAccepted: playlists.movePlaylist(window.selectedPlaylistId, moveDestination.currentValue || 0)
    }

    Dialog {
        id: renameDialog
        anchors.centerIn: Overlay.overlay
        title: "Renombrar lista"
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        TextField { id: renameField; placeholderText: "Nombre" }
        onAccepted: {
            const ok = playlists.renamePlaylist(window.selectedPlaylistId, renameField.text)
            if (ok) window.selectedPlaylistName = renameField.text.trim()
            else window.setStatus("No se pudo renombrar la lista", false)
        }
    }
    Dialog {
        id: deleteDialog
        objectName: "deletePlaylistDialog"
        anchors.centerIn: Overlay.overlay
        title: "Eliminar «" + window.selectedPlaylistName + "»"
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        Label {
            text: window.selectedIsFolder ? "Se eliminarán la carpeta y sus listas. Tu música seguirá en la biblioteca."
                                          : "Las pistas seguirán disponibles en tu biblioteca."
        }
        onOpened: standardButton(Dialog.Ok).text = "Eliminar"
        onAccepted: {
            if (playlists.removePlaylist(window.selectedPlaylistId)) {
                window.selectedPlaylistId = 0
                window.selectedPlaylistName = ""
                window.selectedIsFolder = false
                tracks.playlistId = 0
            } else window.setStatus("No se pudo eliminar la lista", false)
        }
    }

    // Ventana independiente del conversor FLAC → WAV. Se abre desde la barra
    // izquierda; no es modal y puede permanecer abierta mientras se exporta.
    ConverterWindow {
        id: converterWindow
        design: design
    }
}
