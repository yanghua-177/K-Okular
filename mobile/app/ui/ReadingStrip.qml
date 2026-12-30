// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import org.kde.okular as Okular

// Continuous one- or two-column reading. Only visible rows own page textures.
Item {
    id: strip
    required property Okular.DocumentItem document
    required property Okular.InkLayer pen
    required property int columns
    property real relativeZoom: 1
    property bool wholePage: false
    property bool tracking: false
    property var activePen: null
    readonly property real scrollX: list.contentX / Math.max(1, list.contentWidth)
    readonly property real scrollY: (list.contentY - list.originY) / Math.max(1, list.contentHeight)
    signal clicked()
    clip: true

    function jump() {
        if (!list.count || tracking) return
        list.positionViewAtIndex(Math.floor(document.currentPage / columns), ListView.Beginning)
    }

    function turn(delta) {
        const page = document.currentPage + delta * columns
        document.currentPage = Math.min(document.pageCount - 1, Math.max(0, page))
    }

    function fit(whole) {
        wholePage = whole
        relativeZoom = 1
        list.contentX = 0
        Qt.callLater(jump)
    }

    function zoom(factor, x = width / 2, y = height / 2) {
        if (activePen && activePen.writing) return
        const old = relativeZoom
        const left = list.contentX + x
        const top = list.contentY - list.originY + y
        wholePage = false
        relativeZoom = Math.min(4, Math.max(1, old * factor))
        list.forceLayout()
        list.contentX = Math.max(0, Math.min(list.contentWidth - width, left * relativeZoom / old - x))
        list.contentY = list.originY + Math.max(0, Math.min(list.contentHeight - height, top * relativeZoom / old - y))
    }

    function restore(whole, scale, x, y) {
        wholePage = whole
        relativeZoom = Math.max(1, Math.min(4, scale))
        list.forceLayout()
        jump()
        list.contentX = Math.max(0, Math.min(list.contentWidth - width, x * list.contentWidth))
        if (y && list.contentHeight > height) {
            list.contentY = list.originY + Math.min(list.contentHeight - height, y * list.contentHeight)
        }
    }

    Connections {
        target: strip.document
        function onCurrentPageChanged() { strip.jump() }
        function onUrlChanged() { Qt.callLater(strip.jump) }
    }
    onColumnsChanged: Qt.callLater(jump)
    onVisibleChanged: if (visible) Qt.callLater(jump)

    ListView {
        id: list
        anchors.fill: parent
        spacing: 8
        cacheBuffer: 0
        boundsBehavior: Flickable.StopAtBounds
        flickableDirection: Flickable.AutoFlickIfNeeded
        contentWidth: width * strip.relativeZoom
        model: strip.visible ? Math.ceil(strip.document.pageCount / strip.columns) : 0
        onMovementEnded: {
            const row = indexAt(4, contentY + height * 0.4)
            if (row >= 0 && row !== Math.floor(strip.document.currentPage / strip.columns)) {
                strip.tracking = true
                strip.document.currentPage = row * strip.columns
                strip.tracking = false
            }
        }
        delegate: Row {
            id: row
            required property int index
            spacing: 6
            Repeater {
                model: Math.min(strip.columns, strip.document.pageCount - row.index * strip.columns)
                Item {
                    id: cell
                    required property int index
                    readonly property int number: row.index * strip.columns + index
                    width: (list.contentWidth - (strip.columns - 1) * 6) / strip.columns
                    height: sheet.height
                    Rectangle { anchors.fill: sheet; color: "white" }
                    Okular.PageItem {
                        id: sheet
                        anchors.horizontalCenter: parent.horizontalCenter
                        document: strip.document
                        pageNumber: cell.number
                        readonly property real aspect: implicitWidth > 0 && implicitHeight > 0 ? implicitHeight / implicitWidth : 1.41
                        width: strip.wholePage ? Math.min(cell.width, list.height / aspect) : cell.width
                        height: width * aspect
                        onFrameReady: layerPen.clearPreview()
                        TapHandler {
                            onTapped: {
                                if (strip.document.currentPage !== cell.number) {
                                    strip.tracking = true
                                    strip.document.currentPage = cell.number
                                    strip.tracking = false
                                } else strip.clicked()
                            }
                            enabled: strip.pen.tool === Okular.InkLayer.Pan
                        }
                        Okular.InkLayer {
                            id: layerPen
                            anchors.fill: parent
                            document: strip.document
                            visible: strip.document.canAnnotate
                            tool: strip.pen.tool
                            label: strip.pen.label
                            inkColor: strip.pen.inkColor
                            thickness: strip.pen.thickness
                            fingerInk: strip.pen.fingerInk
                            eraseRadius: strip.pen.eraseRadius
                            eraseHighlights: strip.pen.eraseHighlights
                            barrelTool: strip.pen.barrelTool
                            mouseMode: strip.pen.mouseMode
                            stylusMode: strip.pen.stylusMode
                            hoverProtection: strip.pen.hoverProtection
                            overlay: strip.pen.overlay
                            onWritingChanged: {
                                if (!writing) return
                                list.cancelFlick()
                                if (strip.activePen && strip.activePen !== layerPen) strip.activePen.cancel()
                                strip.activePen = layerPen
                            }
                            onPagePressed: {
                                if (document.currentPage !== cell.number) {
                                    strip.tracking = true
                                    document.currentPage = cell.number
                                    strip.tracking = false
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    PinchHandler {
        id: pinch
        target: null
        enabled: !strip.activePen || !strip.activePen.writing
        property real previous: 1
        onActiveChanged: previous = 1
        onActiveScaleChanged: {
            if (active && activeScale > 0) {
                strip.zoom(activeScale / previous, centroid.position.x, centroid.position.y)
                previous = activeScale
            }
        }
    }
}
