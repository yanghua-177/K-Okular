/*
    SPDX-FileCopyrightText: 2012 Marco Martin <mart@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtCore
import QtQuick
import QtQuick.Dialogs as Dialogs
import QtQuick.Controls as QQC2
import QtQuick.Layouts

import org.kde.okular as Okular
import org.kde.kirigami as Kirigami

Kirigami.Page {
    id: root

    property alias document: pageArea.document
    property alias page: pageArea.page
    leftPadding: 0
    topPadding: 0
    rightPadding: 0
    bottomPadding: 0

    actions: Kirigami.Action {
        icon.name: pageArea.page.bookmarked ? "bookmark-remove" : "bookmarks-organize"
        checkable: true
        visible: document.opened
        onCheckedChanged: (checked) => pageArea.page.bookmarked = checked
        text: pageArea.page.bookmarked ? i18n("Remove bookmark") : i18n("Bookmark this page")
        checked: pageArea.page.bookmarked
    }

    Settings {
        id: preferences
        category: "Writing"
        property color penColor: "#245fc4"
        property int sizeIndex: 1
        property bool extendedWidths: false
        property int eraser: Okular.InkLayer.Stroke
        // Keep the initial device choice stable when entering split screen.
        property int fingerMode: 0
        property int mouseMode: 0
        property int stylusMode: 0
        property int barrel: 0
        property int sensitivity: 135
        property int rounding: 65
        property bool palm: true
        property int radius: 12
        property bool eraseHighlights: true
        property int lastTool: 0
        property bool floating: true
        property bool vertical: false
        property bool folded: false
        property real barX: 0.5
        property real barY: 0.03
        property string pins: "0,1,2,3,4,5,6"
        property string penColors: "#222831,#245fc4,#cc3434,#17815a,#8c4aca"
        property string penSizes: "1,2,2,3,5"
        property int currentPen: 1
    }

    readonly property var widths: [0.5, 1, 1.5, 2, 3, 4, 5, 8, 12]
    readonly property var names: [qsTr("阅读"), qsTr("手写"), qsTr("整笔擦"), qsTr("局部擦"), qsTr("区域擦"),
        qsTr("直线"), qsTr("箭头"), qsTr("矩形"), qsTr("椭圆"), qsTr("多边形"),
        qsTr("高亮"), qsTr("下划线"), qsTr("删除线"), qsTr("波浪线"), qsTr("复制文字"), qsTr("文字框"), qsTr("便签"), qsTr("图章")]
    readonly property var colors: preferences.penColors.split(",")
    readonly property var sizes: preferences.penSizes.split(",").map(Number)
    property int turns: 0
    property int layoutMode: 0
    readonly property var reader: layoutMode ? strip : pageArea
    readonly property var currentPen: layoutMode ? strip.activePen : ink
    property string layoutKey: ""
    property bool restoring: false

    Settings { id: layouts; category: "PageLayouts" }

    function remember() {
        if (!layoutKey || restoring || !document || !document.opened || !reader.width) return
        layouts.setValue(layoutKey, JSON.stringify([document.currentPage, root.reader.wholePage,
            root.reader.relativeZoom, root.reader.scrollX, root.reader.scrollY, turns, layoutMode]))
    }

    function restoreLayout() {
        restoring = true
        layoutKey = encodeURIComponent(document.url.toString())
        const state = JSON.parse(layouts.value(layoutKey, "[0,false,1,0,0,0]"))
        turns = state[5]
        layoutMode = state[6] || 0
        if (document.pageCount) document.currentPage = Math.min(document.pageCount - 1, Math.max(0, state[0]))
        restoreTimer.stateData = state
        restoreTimer.restart()
    }

    Timer {
        id: restoreTimer
        property var stateData
        interval: 140
        onTriggered: {
            root.reader.restore(stateData[1], stateData[2], stateData[3], stateData[4])
            root.restoring = false
        }
    }
    Timer { id: rememberTimer; interval: 350; onTriggered: root.remember() }
    Connections {
        target: Qt.application
        function onStateChanged() {
            if (Qt.application.state !== Qt.ApplicationActive) { root.remember(); layouts.sync() }
        }
    }

    onLayoutModeChanged: rememberTimer.restart()

    function choose(tool) {
        if (currentPen && currentPen.writing) return
        ink.tool = tool
        if (tool >= Okular.InkLayer.Stroke && tool <= Okular.InkLayer.Area) preferences.eraser = tool
        tools.close()
    }

    function choosePen(index) {
        preferences.currentPen = index
        preferences.penColor = colors[index]
        preferences.sizeIndex = widths.indexOf(sizes[index])
        choose(Okular.InkLayer.Pen)
    }

    function savePreset() {
        const c = colors.slice()
        const w = sizes.slice()
        c[preferences.currentPen] = preferences.penColor.toString()
        w[preferences.currentPen] = ink.thickness
        preferences.penColors = c.join(",")
        preferences.penSizes = w.join(",")
    }

    readonly property bool fingerInk: preferences.fingerMode === 0
        ? Math.min(Screen.width, Screen.height) < 600 : preferences.fingerMode === 1

    readonly property bool shortcutsAvailable: root.visible && root.document.opened && !(root.currentPen && root.currentPen.writing)
        && fileBrowserRoot.pageStack.layers.depth === 1 && !tools.visible && !saveDialog.visible && !discard.visible
        && !fileBrowserRoot.globalDrawer.drawerOpen
        && !(fileBrowserRoot.contextDrawer.modal && fileBrowserRoot.contextDrawer.drawerOpen)
        && !(fileBrowserRoot.activeFocusItem instanceof TextInput)
        && !(fileBrowserRoot.activeFocusItem instanceof TextEdit)

    Shortcut {
        sequences: ["PgDown", "Right"]
        enabled: root.shortcutsAvailable
        onActivated: root.reader.turn(1)
    }
    Shortcut {
        sequences: ["PgUp", "Left"]
        enabled: root.shortcutsAvailable
        onActivated: root.reader.turn(-1)
    }
    Shortcut {
        sequences: ["Ctrl++", "Ctrl+="]
        enabled: root.shortcutsAvailable
        onActivated: root.reader.zoom(1.2)
    }
    Shortcut {
        sequence: "Ctrl+-"
        enabled: root.shortcutsAvailable
        onActivated: root.reader.zoom(1 / 1.2)
    }
    Shortcut {
        sequence: "Ctrl+0"
        enabled: root.shortcutsAvailable
        onActivated: root.reader.fit(false)
    }
    Shortcut {
        sequence: "Ctrl+Z"
        enabled: root.shortcutsAvailable && root.document.canUndo
        onActivated: root.document.undo()
    }
    Shortcut {
        sequences: ["Ctrl+Shift+Z", "Ctrl+Y"]
        enabled: root.shortcutsAvailable && root.document.canRedo
        onActivated: root.document.redo()
    }
    Shortcut {
        sequences: ["Ctrl+Shift+S", "Ctrl+S"]
        enabled: root.shortcutsAvailable && root.document.canAnnotate
        onActivated: saveDialog.open()
    }

    Okular.DocumentView {
        id: pageArea
        visible: !root.layoutMode
        anchors.centerIn: parent
        rotation: root.turns * 90
        width: root.turns % 2 ? parent.height : parent.width
        height: root.turns % 2 ? parent.width : parent.height
        onScrollXChanged: if (visible) rememberTimer.restart()
        onScrollYChanged: if (visible) rememberTimer.restart()
        onRelativeZoomChanged: rememberTimer.restart()
        onWholePageChanged: rememberTimer.restart()
        writing: ink.writing
        onClicked: fileBrowserRoot.controlsVisible = !fileBrowserRoot.controlsVisible
        onUrlOpened: welcomeView.saveRecentDocument(document.url)
    }

    ReadingStrip {
        id: strip
        visible: root.layoutMode > 0
        columns: root.layoutMode === 2 ? 2 : 1
        document: root.document
        pen: ink
        anchors.centerIn: parent
        width: pageArea.width
        height: pageArea.height
        rotation: pageArea.rotation
        onClicked: fileBrowserRoot.controlsVisible = !fileBrowserRoot.controlsVisible
        onScrollXChanged: if (visible) rememberTimer.restart()
        onScrollYChanged: if (visible) rememberTimer.restart()
        onRelativeZoomChanged: rememberTimer.restart()
    }

    Okular.InkLayer {
        id: ink
        parent: pageArea.page
        anchors.fill: parent
        document: root.document
        visible: root.document.canAnnotate
        overlay: QQC2.Overlay.overlay
        fingerInk: root.fingerInk
        inkColor: preferences.penColor
        thickness: root.widths[preferences.sizeIndex] || 2
        eraseRadius: preferences.radius
        eraseHighlights: preferences.eraseHighlights
        barrelTool: Okular.InkLayer.Stroke + preferences.barrel
        mouseMode: preferences.mouseMode
        stylusMode: preferences.stylusMode
        hoverProtection: preferences.palm
        onToolChanged: preferences.lastTool = tool
        label: tool === Okular.InkLayer.Stamp ? stampName.currentText : labelText.text
        Component.onCompleted: {
            if (!preferences.extendedWidths) {
                preferences.sizeIndex = root.widths.indexOf([1, 2, 3, 5, 8][preferences.sizeIndex])
                preferences.extendedWidths = true
            }
            tool = preferences.lastTool >= Okular.InkLayer.FreeText ? Okular.InkLayer.Pan : preferences.lastTool
            setPenResponse(preferences.sensitivity, preferences.rounding)
        }
    }
    Connections {
        target: pageArea.page
        function onFrameReady() { ink.clearPreview() }
    }
    Connections {
        target: preferences
        function onSensitivityChanged() { ink.setPenResponse(preferences.sensitivity, preferences.rounding) }
        function onRoundingChanged() { ink.setPenResponse(preferences.sensitivity, preferences.rounding) }
    }

    Dialogs.FileDialog {
        id: saveDialog
        fileMode: Dialogs.FileDialog.SaveFile
        nameFilters: ["PDF (*.pdf)"]
        defaultSuffix: "pdf"
        onAccepted: root.document.saveCopy(selectedFile)
    }

    function openTools(tab) {
        tabs.currentIndex = tab
        jump.value = document.currentPage + 1
        notes.model = document.pageNotes()
        tools.open()
    }

    readonly property var shortcuts: [qsTr("笔 1"), qsTr("笔 2"), qsTr("笔 3"), qsTr("擦"), qsTr("撤销"),
        qsTr("重做"), qsTr("高亮"), qsTr("更多"), qsTr("箭头"), qsTr("矩形"), qsTr("椭圆"), qsTr("直线"),
        qsTr("笔 4"), qsTr("笔 5"), qsTr("阅读"), qsTr("另存")]
    function runShortcut(n) {
        if (n < 3) choosePen(n)
        else if (n === 3) choose(preferences.eraser)
        else if (n === 4) document.undo()
        else if (n === 5) document.redo()
        else if (n === 6) choose(Okular.InkLayer.Highlight)
        else if (n === 7) openTools(0)
        else if (n < 12) choose([Okular.InkLayer.Arrow, Okular.InkLayer.Box, Okular.InkLayer.Oval, Okular.InkLayer.Line][n - 8])
        else if (n < 14) choosePen(n - 9)
        else if (n === 14) choose(Okular.InkLayer.Pan)
        else saveDialog.open()
    }

    QQC2.Pane {
        id: floatingBar
        readonly property bool blocksInk: true
        z: 20
        visible: preferences.floating && root.document.canAnnotate
        padding: 4
        readonly property bool vertical: preferences.vertical
        readonly property var pins: preferences.pins ? preferences.pins.split(",").map(Number) : []
        readonly property int slots: Math.max(0, Math.floor(((vertical ? parent.height : parent.width) - 90) / 48))
        readonly property real dx: Math.max(0, parent.width - width)
        readonly property real dy: Math.max(0, parent.height - height)
        x: preferences.barX * dx
        y: preferences.barY * dy
        background: Rectangle {
            color: Kirigami.Theme.backgroundColor
            border.color: Kirigami.Theme.disabledTextColor
            radius: 12
        }
        contentItem: Grid {
            columns: floatingBar.vertical ? 1 : 24
            QQC2.ToolButton {
                width: 38; height: 44
                text: "⠿"
                Accessible.name: qsTr("拖动工具栏，轻点收起或展开")
                MouseArea {
                    anchors.fill: parent
                    property point origin
                    property point initial
                    onPressed: mouse => {
                        origin = mapToItem(root, mouse.x, mouse.y)
                        initial = Qt.point(floatingBar.x, floatingBar.y)
                    }
                    onPositionChanged: mouse => {
                        const pos = mapToItem(root, mouse.x, mouse.y)
                        preferences.barX = Math.max(0, Math.min(1, (initial.x + pos.x - origin.x) / Math.max(1, floatingBar.dx)))
                        preferences.barY = Math.max(0, Math.min(1, (initial.y + pos.y - origin.y) / Math.max(1, floatingBar.dy)))
                    }
                    onReleased: mouse => {
                        const pos = mapToItem(root, mouse.x, mouse.y)
                        if (Math.abs(pos.x - origin.x) + Math.abs(pos.y - origin.y) < 5) preferences.folded = !preferences.folded
                    }
                }
            }
            Repeater {
                model: preferences.folded ? [] : floatingBar.pins.slice(0, floatingBar.slots)
                QQC2.ToolButton {
                    required property int modelData
                    property int penIndex: modelData < 3 ? modelData : modelData === 12 || modelData === 13 ? modelData - 9 : -1
                    width: 48; height: 44
                    text: penIndex >= 0 ? "" : root.shortcuts[modelData]
                    Accessible.name: root.shortcuts[modelData]
                    enabled: !(root.currentPen && root.currentPen.writing) && (modelData === 4 ? root.document.canUndo : modelData === 5 ? root.document.canRedo : true)
                    checked: penIndex >= 0 ? ink.tool === Okular.InkLayer.Pen && preferences.currentPen === penIndex
                                            : modelData === 3 && toolbar.erasing
                    onClicked: root.runShortcut(modelData)
                    Rectangle {
                        anchors.centerIn: parent
                        width: 25; height: 25; radius: 13
                        visible: parent.penIndex >= 0
                        color: root.colors[parent.penIndex] || "transparent"
                        border.color: "#888888"
                        Rectangle {
                            anchors.centerIn: parent
                            width: 14; height: Math.min(10, root.sizes[parent.parent.penIndex] || 2)
                            color: "white"; radius: 4; rotation: -35
                        }
                    }
                }
            }
            QQC2.ToolButton {
                width: 40; height: 44
                visible: !preferences.folded
                text: "⋯"
                Accessible.name: qsTr("工具和设置")
                onClicked: root.openTools(0)
            }
        }
    }

    Row {
        readonly property bool blocksInk: true
        visible: !!root.currentPen && root.currentPen.polygonPending
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        z: 25
        QQC2.Button { text: qsTr("闭合多边形"); onClicked: root.currentPen.finishPolygon() }
        QQC2.Button { text: qsTr("取消"); onClicked: root.currentPen.cancel() }
    }

    QQC2.Popup {
        id: tools
        parent: QQC2.Overlay.overlay
        anchors.centerIn: parent
        modal: true
        width: Math.min(460, parent.width - 24)
        height: Math.min(570, parent.height - 44)
        padding: 12
        contentItem: ColumnLayout {
            RowLayout {
                QQC2.TabBar {
                    id: tabs
                    Layout.fillWidth: true
                    QQC2.TabButton { text: qsTr("批注") }
                    QQC2.TabButton { text: qsTr("阅读") }
                    QQC2.TabButton { text: qsTr("设置") }
                }
                QQC2.ToolButton { text: "✕"; onClicked: tools.close() }
            }
            QQC2.ScrollView {
                id: scroller
                Layout.fillHeight: true
                Layout.fillWidth: true
                contentWidth: availableWidth
                clip: true
                ColumnLayout {
                    width: scroller.availableWidth
                    spacing: 10
                    ColumnLayout {
                        visible: tabs.currentIndex === 0
                        Layout.fillWidth: true
                        GridLayout {
                            columns: 3
                            Layout.fillWidth: true
                            Repeater {
                                model: root.names
                                QQC2.Button {
                                    required property int index
                                    required property string modelData
                                    text: modelData
                                    Layout.minimumWidth: 0
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 100
                                    Layout.minimumHeight: 43
                                    checked: ink.tool === index
                                    onClicked: {
                                        if (index >= Okular.InkLayer.FreeText) {
                                            labelEditor.kind = index
                                            labelEditor.open()
                                        } else root.choose(index)
                                    }
                                }
                            }
                        }
                        Repeater {
                            id: notes
                            QQC2.Label {
                                required property string modelData
                                Layout.fillWidth: true
                                text: qsTr("本页批注 · ") + modelData
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                            }
                        }
                        QQC2.Label { text: qsTr("常用笔 · 选中后可改色和粗细") }
                        RowLayout {
                            Repeater {
                                model: 5
                                QQC2.Button {
                                    required property int index
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    checked: preferences.currentPen === index
                                    text: root.sizes[index] + " pt"
                                    onClicked: {
                                        preferences.currentPen = index
                                        preferences.penColor = root.colors[index]
                                        preferences.sizeIndex = root.widths.indexOf(root.sizes[index])
                                        ink.tool = Okular.InkLayer.Pen
                                    }
                                    Rectangle { width: parent.width - 16; height: 4; anchors.bottom: parent.bottom; anchors.horizontalCenter: parent.horizontalCenter; color: root.colors[parent.index] }
                                }
                            }
                        }
                        RowLayout {
                            QQC2.Button { text: qsTr("选色"); onClicked: colorDialog.open()
                                Rectangle { width: parent.width - 12; height: 5; anchors.bottom: parent.bottom; anchors.horizontalCenter: parent.horizontalCenter; color: preferences.penColor }
                            }
                            QQC2.ComboBox {
                                Layout.fillWidth: true
                                model: root.widths
                                currentIndex: preferences.sizeIndex
                                onActivated: preferences.sizeIndex = currentIndex
                                displayText: currentText + " pt"
                            }
                            QQC2.Button { text: qsTr("存到笔 %1").arg(preferences.currentPen + 1); onClicked: { root.savePreset(); root.choose(Okular.InkLayer.Pen) } }
                        }
                        QQC2.Label { text: qsTr("橡皮半径 · %1").arg(preferences.radius) }
                        QQC2.Slider { Layout.fillWidth: true; from: 3; to: 36; stepSize: 1; value: preferences.radius; onMoved: preferences.radius = Math.round(value) }
                        QQC2.CheckBox { text: qsTr("允许擦除高亮和文字标记"); checked: preferences.eraseHighlights; onToggled: preferences.eraseHighlights = checked }
                    }
                    ColumnLayout {
                        visible: tabs.currentIndex === 1
                        Layout.fillWidth: true
                        RowLayout {
                            QQC2.Label { text: qsTr("页码") }
                            QQC2.SpinBox { id: jump; from: 1; to: Math.max(1, root.document.pageCount); editable: true; Layout.fillWidth: true }
                            QQC2.Button { text: qsTr("跳转"); onClicked: { root.document.currentPage = jump.value - 1; tools.close() } }
                        }
                        GridLayout {
                            columns: 2
                            Layout.fillWidth: true
                            Repeater {
                                model: [qsTr("上一页"), qsTr("下一页"), qsTr("适宽"), qsTr("整页"), qsTr("缩小"), qsTr("放大"), qsTr("向左旋转"), qsTr("向右旋转")]
                                QQC2.Button {
                                    required property int index
                                    required property string modelData
                                    Layout.fillWidth: true
                                    text: modelData
                                    onClicked: {
                                        tools.close()
                                        if (index < 2) root.reader.turn(index ? 1 : -1)
                                        else if (index < 4) root.reader.fit(index === 3)
                                        else if (index < 6) root.reader.zoom(index === 4 ? 0.8 : 1.25)
                                        else { root.turns = (root.turns + (index === 6 ? 3 : 1)) % 4; rememberTimer.restart() }
                                    }
                                }
                            }
                        }
                        QQC2.ComboBox {
                            Layout.fillWidth: true
                            model: [qsTr("单页翻阅"), qsTr("连续滚动"), qsTr("双页连续")]
                            currentIndex: root.layoutMode
                            onActivated: {
                                root.layoutMode = currentIndex
                                tools.close()
                                rememberTimer.restart()
                            }
                        }
                        QQC2.Label { text: qsTr("当前相对适宽比例 %1%").arg(Math.round(100 * root.reader.relativeZoom)) }
                        QQC2.Slider { Layout.fillWidth: true; from: 1; to: 4; stepSize: 0.1; value: Math.max(1, root.reader.relativeZoom); onMoved: root.reader.zoom(value / root.reader.relativeZoom) }
                        QQC2.Button { Layout.fillWidth: true; text: qsTr("切换顶部栏"); onClicked: { tools.close(); fileBrowserRoot.controlsVisible = !fileBrowserRoot.controlsVisible } }
                    }
                    ColumnLayout {
                        visible: tabs.currentIndex === 2
                        Layout.fillWidth: true
                        QQC2.Label { text: qsTr("压感灵敏度 %1% · 0 为固定粗细").arg(preferences.sensitivity) }
                        QQC2.Slider { Layout.fillWidth: true; from: 0; to: 200; stepSize: 5; value: preferences.sensitivity; onMoved: preferences.sensitivity = Math.round(value) }
                        QQC2.Label { text: qsTr("转角圆润度 %1%").arg(preferences.rounding) }
                        QQC2.Slider { Layout.fillWidth: true; from: 0; to: 100; stepSize: 5; value: preferences.rounding; onMoved: preferences.rounding = Math.round(value) }
                        QQC2.CheckBox { text: qsTr("悬笔防误触"); checked: preferences.palm; onToggled: preferences.palm = checked }
                        GridLayout {
                            columns: 2
                            Layout.fillWidth: true
                            QQC2.Label { text: qsTr("手写笔") }
                            QQC2.ComboBox { id: modes; Layout.fillWidth: true; model: [qsTr("跟随工具"), qsTr("滑动"), qsTr("固定手写工具"), qsTr("整笔擦除")]; currentIndex: preferences.stylusMode; onActivated: preferences.stylusMode = currentIndex }
                            QQC2.Label { text: qsTr("鼠标") }
                            QQC2.ComboBox { Layout.fillWidth: true; model: modes.model; currentIndex: preferences.mouseMode; onActivated: preferences.mouseMode = currentIndex }
                            QQC2.Label { text: qsTr("手指") }
                            QQC2.ComboBox { Layout.fillWidth: true; model: [qsTr("自动"), qsTr("跟随工具"), qsTr("滑动")]; currentIndex: preferences.fingerMode; onActivated: preferences.fingerMode = currentIndex }
                            QQC2.Label { text: qsTr("笔侧键") }
                            QQC2.ComboBox { Layout.fillWidth: true; model: [qsTr("整笔擦除"), qsTr("局部擦除"), qsTr("区域擦除")]; currentIndex: preferences.barrel; onActivated: preferences.barrel = currentIndex }
                        }
                        QQC2.CheckBox { text: qsTr("浮动工具栏"); checked: preferences.floating; onToggled: preferences.floating = checked }
                        QQC2.CheckBox { text: qsTr("竖向排列"); checked: preferences.vertical; onToggled: preferences.vertical = checked }
                        QQC2.Label { text: qsTr("按勾选顺序排列，超出屏幕的工具从更多打开"); wrapMode: Text.Wrap; Layout.fillWidth: true }
                        GridLayout {
                            columns: 3
                            Layout.fillWidth: true
                            Repeater {
                                model: root.shortcuts
                                QQC2.CheckBox {
                                    required property int index
                                    required property string modelData
                                    visible: index !== 7
                                    text: modelData
                                    checked: floatingBar.pins.includes(index)
                                    onToggled: {
                                        const pins = floatingBar.pins.filter(n => n !== index)
                                        if (checked) pins.push(index)
                                        preferences.pins = pins.join(",")
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    QQC2.Dialog {
        id: labelEditor
        property int kind: Okular.InkLayer.Note
        parent: QQC2.Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(400, parent.width - 30)
        modal: true
        title: root.names[kind]
        standardButtons: QQC2.Dialog.Ok | QQC2.Dialog.Cancel
        onOpened: if (kind !== Okular.InkLayer.Stamp) labelText.forceActiveFocus()
        onAccepted: {
            if (kind === Okular.InkLayer.Stamp || labelText.text.trim().length) {
                root.choose(kind)
                inlineMessage.showMessage(Kirigami.MessageType.Information, qsTr("轻点页面放置，或拖动指定范围"), 2300)
            }
        }
        contentItem: ColumnLayout {
            QQC2.ComboBox {
                id: stampName
                Layout.fillWidth: true
                visible: labelEditor.kind === Okular.InkLayer.Stamp
                model: ["Approved", "Draft", "Confidential", "Final", "NotApproved"]
            }
            QQC2.TextArea {
                id: labelText
                Layout.fillWidth: true
                Layout.preferredHeight: 130
                visible: labelEditor.kind !== Okular.InkLayer.Stamp
                placeholderText: qsTr("输入批注内容")
                wrapMode: TextEdit.Wrap
            }
        }
    }
    Dialogs.ColorDialog {
        id: colorDialog
        selectedColor: preferences.penColor
        onAccepted: preferences.penColor = selectedColor
    }

    footer: QQC2.ToolBar {
        id: toolbar
        visible: root.document.opened
        readonly property bool wide: width >= 780
        readonly property bool spacious: width >= 1040
        readonly property bool reading: ink.tool === Okular.InkLayer.Pan
        readonly property bool erasing: ink.tool >= Okular.InkLayer.Stroke && ink.tool <= Okular.InkLayer.Area

        GridLayout {
            anchors.fill: parent
            columns: toolbar.spacious ? 3 : toolbar.wide ? 2 : 1
            rowSpacing: 0
            columnSpacing: 0

            RowLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 380
                spacing: 0
                visible: toolbar.reading || toolbar.spacious
                QQC2.ToolButton {
                    text: "‹"
                    font.pixelSize: 24
                    Accessible.name: qsTr("上一页")
                    Layout.minimumWidth: 48
                    Layout.minimumHeight: 48
                    enabled: root.document.currentPage > 0
                    onClicked: root.reader.turn(-1)
                }
                QQC2.ToolButton {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    onClicked: root.openTools(1)
                    text: (root.document.currentPage + 1) + " / " + root.document.pageCount
                }
                QQC2.ToolButton {
                    text: "›"
                    font.pixelSize: 24
                    Accessible.name: qsTr("下一页")
                    Layout.minimumWidth: 48
                    Layout.minimumHeight: 48
                    enabled: root.document.currentPage + 1 < root.document.pageCount
                    onClicked: root.reader.turn(1)
                }
                QQC2.ToolButton {
                    Layout.minimumWidth: 48
                    text: qsTr("整页")
                    Layout.minimumHeight: 48
                    onClicked: root.reader.fit(true)
                }
                QQC2.ToolButton {
                    Layout.minimumWidth: 48
                    text: qsTr("适宽")
                    Layout.minimumHeight: 48
                    onClicked: root.reader.fit(false)
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 380
                Layout.row: 0
                Layout.column: toolbar.spacious ? 1 : 0
                visible: !toolbar.reading
                spacing: 0
                Repeater {
                    model: root.colors
                    QQC2.ToolButton {
                        required property string modelData
                        required property int index
                        visible: !toolbar.erasing
                        checked: ink.inkColor.toString() === modelData
                        Accessible.name: qsTr("笔色") + " " + modelData
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.minimumHeight: 48
                        contentItem: Item {
                            Rectangle {
                                anchors.centerIn: parent
                                width: 22
                                height: 22
                                radius: 11
                                color: modelData
                                border.color: "#888888"
                                QQC2.Label {
                                    anchors.centerIn: parent
                                    visible: ink.inkColor.toString() === modelData
                                    text: "✓"
                                    color: "white"
                                }
                            }
                        }
                        onClicked: { preferences.penColor = modelData; preferences.currentPen = index }
                    }
                }
                QQC2.ComboBox {
                    id: sizePicker
                    visible: !toolbar.erasing
                    Layout.preferredWidth: 78
                    Layout.minimumHeight: 48
                    model: root.widths
                    currentIndex: preferences.sizeIndex
                    displayText: currentText + " pt"
                    onActivated: preferences.sizeIndex = currentIndex
                }
                Repeater {
                    model: [qsTr("整笔"), qsTr("局部"), qsTr("区域")]
                    QQC2.ToolButton {
                        required property int index
                        required property string modelData
                        visible: toolbar.erasing
                        Layout.fillWidth: true
                        Layout.minimumHeight: 48
                        text: modelData
                        checked: ink.tool === Okular.InkLayer.Stroke + index
                        onClicked: {
                            preferences.eraser = Okular.InkLayer.Stroke + index
                            ink.tool = preferences.eraser
                        }
                    }
                }
                QQC2.ToolButton {
                    Layout.minimumHeight: 48
                    text: root.fingerInk ? qsTr("指写") : qsTr("指滑")
                    Accessible.name: root.fingerInk ? qsTr("手指书写，点击改为滑动") : qsTr("手指滑动，点击改为书写")
                    onClicked: preferences.fingerMode = root.fingerInk ? 2 : 1
                }
            }

            RowLayout {
                Layout.row: toolbar.wide ? 0 : 1
                Layout.column: toolbar.spacious && !toolbar.reading ? 2 : toolbar.wide ? 1 : 0
                Layout.fillWidth: true
                Layout.preferredWidth: 380
                visible: root.document.canAnnotate
                spacing: 0
                Repeater {
                    model: [qsTr("阅读"), qsTr("手写"), qsTr("橡皮"), qsTr("撤销"), qsTr("重做"), qsTr("另存"), qsTr("更多")]
                    QQC2.ToolButton {
                        required property int index
                        required property string modelData
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.minimumHeight: 48
                        text: index === 6 && ink.tool >= Okular.InkLayer.Line ? qsTr("工具") : modelData
                        checked: index === ink.tool && index < 2 || index === 2 && toolbar.erasing
                        enabled: index === 3 ? root.document.canUndo : index === 4 ? root.document.canRedo : true
                        onClicked: {
                            if (index < 2) ink.tool = index
                            else if (index === 2) ink.tool = preferences.eraser
                            else if (index === 3) root.document.undo()
                            else if (index === 4) root.document.redo()
                            else if (index === 5) saveDialog.open()
                            else root.openTools(0)
                        }
                    }
                }
            }
        }
    }

    Connections {
        target: root.document

        function onCurrentPageChanged() { ink.cancel(); ink.clearPreview(); rememberTimer.restart() }
        function onUrlChanged() {
            ink.cancel()
            ink.clearPreview()
            labelText.clear()
            if (ink.tool >= Okular.InkLayer.FreeText) ink.tool = Okular.InkLayer.Pan
            if (root.document.opened) root.restoreLayout()
        }

        function onError(text, duration) {
            inlineMessage.showMessage(Kirigami.MessageType.Error, text,  duration);
        }

        function onWarning(text, duration) {
            inlineMessage.showMessage(Kirigami.MessageType.Warning, text,  duration);
        }

        function onNotice(text, duration) {
            inlineMessage.showMessage(Kirigami.MessageType.Information, text,  duration);
        }
    }

    Kirigami.InlineMessage {
        id: inlineMessage

        width: parent.width
        position: Kirigami.InlineMessage.Header

        function showMessage(type, text, duration) {
            inlineMessage.type = type;
            inlineMessage.text = text;
            inlineMessage.visible = true;
            inlineMessageTimer.interval = duration > 0 ? duration : 500 + 100 * text.length;
        }

        onVisibleChanged: {
            if (visible) {
                inlineMessageTimer.start()
            } else {
                inlineMessageTimer.stop()
            }
        }

        Timer {
            id: inlineMessageTimer
            onTriggered: inlineMessage.visible = false
        }
    }

    WelcomeView {
        id: welcomeView
    }

    QQC2.ProgressBar {
        id: bar
        z: 99
        visible: applicationWindow().controlsVisible
        height: Kirigami.Units.smallSpacing
        anchors {
            left: parent.left
            right: parent.right
            bottom: parent.bottom
        }
        value: documentItem.pageCount !== 0 ? ((documentItem.currentPage + 1) / documentItem.pageCount) : 0
    }
}
