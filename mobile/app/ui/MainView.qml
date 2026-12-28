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
        property int eraser: Okular.InkLayer.Stroke
        // Keep the initial device choice stable when entering split screen.
        property int fingerMode: 0
    }

    readonly property bool fingerInk: preferences.fingerMode === 0
        ? Math.min(Screen.width, Screen.height) < 600 : preferences.fingerMode === 1

    readonly property bool shortcutsAvailable: root.visible && root.document.opened && !ink.writing
        && fileBrowserRoot.pageStack.layers.depth === 1 && !saveDialog.visible && !discard.visible
        && !fileBrowserRoot.globalDrawer.drawerOpen
        && !(fileBrowserRoot.contextDrawer.modal && fileBrowserRoot.contextDrawer.drawerOpen)
        && !(fileBrowserRoot.activeFocusItem instanceof TextInput)
        && !(fileBrowserRoot.activeFocusItem instanceof TextEdit)

    Shortcut {
        sequences: ["PgDown", "Right"]
        enabled: root.shortcutsAvailable
        onActivated: pageArea.turn(1)
    }
    Shortcut {
        sequences: ["PgUp", "Left"]
        enabled: root.shortcutsAvailable
        onActivated: pageArea.turn(-1)
    }
    Shortcut {
        sequences: ["Ctrl++", "Ctrl+="]
        enabled: root.shortcutsAvailable
        onActivated: pageArea.zoom(1.2)
    }
    Shortcut {
        sequence: "Ctrl+-"
        enabled: root.shortcutsAvailable
        onActivated: pageArea.zoom(1 / 1.2)
    }
    Shortcut {
        sequence: "Ctrl+0"
        enabled: root.shortcutsAvailable
        onActivated: pageArea.fit(false)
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
        anchors.fill: parent

        writing: ink.writing
        onClicked: fileBrowserRoot.controlsVisible = !fileBrowserRoot.controlsVisible
        onUrlOpened: welcomeView.saveRecentDocument(document.url)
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
        thickness: sizePicker.model[preferences.sizeIndex]
        tool: Okular.InkLayer.Pan
    }

    Dialogs.FileDialog {
        id: saveDialog
        fileMode: Dialogs.FileDialog.SaveFile
        nameFilters: ["PDF (*.pdf)"]
        defaultSuffix: "pdf"
        onAccepted: root.document.saveCopy(selectedFile)
    }

    footer: QQC2.ToolBar {
        id: toolbar
        visible: root.document.opened
        readonly property bool wide: width >= 780
        readonly property bool spacious: width >= 1040
        readonly property bool reading: ink.tool === Okular.InkLayer.Pan
        readonly property bool erasing: ink.tool >= Okular.InkLayer.Stroke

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
                    onClicked: pageArea.turn(-1)
                }
                QQC2.Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: (root.document.currentPage + 1) + " / " + root.document.pageCount
                }
                QQC2.ToolButton {
                    text: "›"
                    font.pixelSize: 24
                    Accessible.name: qsTr("下一页")
                    Layout.minimumWidth: 48
                    Layout.minimumHeight: 48
                    enabled: root.document.currentPage + 1 < root.document.pageCount
                    onClicked: pageArea.turn(1)
                }
                QQC2.ToolButton {
                    Layout.minimumWidth: 48
                    text: qsTr("整页")
                    Layout.minimumHeight: 48
                    onClicked: pageArea.fit(true)
                }
                QQC2.ToolButton {
                    Layout.minimumWidth: 48
                    text: qsTr("适宽")
                    Layout.minimumHeight: 48
                    onClicked: pageArea.fit(false)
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
                    model: ["#222831", "#245fc4", "#cc3434", "#17815a", "#8c4aca"]
                    QQC2.ToolButton {
                        required property string modelData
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
                        onClicked: preferences.penColor = modelData
                    }
                }
                QQC2.ComboBox {
                    id: sizePicker
                    visible: !toolbar.erasing
                    Layout.preferredWidth: 78
                    Layout.minimumHeight: 48
                    model: [1, 2, 3, 5, 8]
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
                    model: [qsTr("阅读"), qsTr("手写"), qsTr("橡皮"), qsTr("撤销"), qsTr("重做"), qsTr("另存")]
                    QQC2.ToolButton {
                        required property int index
                        required property string modelData
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.minimumHeight: 48
                        text: modelData
                        checked: index === Math.min(ink.tool, Okular.InkLayer.Stroke)
                        enabled: index === 3 ? root.document.canUndo : index === 4 ? root.document.canRedo : true
                        onClicked: {
                            if (index < 2) ink.tool = index
                            else if (index === 2) ink.tool = preferences.eraser
                            else if (index === 3) root.document.undo()
                            else if (index === 4) root.document.redo()
                            else saveDialog.open()
                        }
                    }
                }
            }
        }
    }

    Connections {
        target: root.document

        function onCurrentPageChanged() { ink.cancel() }
        function onUrlChanged() { ink.cancel() }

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
