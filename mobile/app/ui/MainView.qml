/*
    SPDX-FileCopyrightText: 2012 Marco Martin <mart@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Dialogs as Dialogs
import QtQuick.Layouts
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

    Okular.DocumentView {
        id: pageArea
        anchors.fill: parent

        onClicked: fileBrowserRoot.controlsVisible = !fileBrowserRoot.controlsVisible
        onUrlOpened: welcomeView.saveRecentDocument(document.url)
    }

    Okular.InkLayer {
        id: ink
        parent: pageArea.page
        anchors.fill: parent
        document: root.document
        visible: root.document.canAnnotate && tool !== Okular.InkLayer.Pan
        inkColor: "#245fc4"
        thickness: 2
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
        visible: root.document.canAnnotate
        ColumnLayout {
            anchors.fill: parent
            spacing: 0
            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                visible: ink.tool === Okular.InkLayer.Pen
                Repeater {
                    model: ["#222831", "#245fc4", "#cc3434", "#17815a", "#8c4aca"]
                    QQC2.ToolButton {
                        required property string modelData
                        checked: ink.inkColor.toString() === modelData
                        implicitWidth: 38
                        implicitHeight: 42
                        contentItem: Item {
                            Rectangle {
                                anchors.centerIn: parent
                                width: 20
                                height: 20
                                radius: 10
                                color: modelData
                                border.color: "#888888"
                            }
                        }
                        onClicked: ink.inkColor = modelData
                    }
                }
                QQC2.ComboBox {
                    model: [1, 2, 3, 5, 8]
                    currentIndex: 1
                    displayText: currentText + " pt"
                    onActivated: ink.thickness = currentValue
                }
            }
            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                visible: ink.tool >= Okular.InkLayer.Stroke
                Repeater {
                    model: [qsTr("整笔"), qsTr("局部"), qsTr("区域")]
                    QQC2.ToolButton {
                        required property int index
                        required property string modelData
                        text: modelData
                        checked: ink.tool === Okular.InkLayer.Stroke + index
                        onClicked: ink.tool = Okular.InkLayer.Stroke + index
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 0
                Repeater {
                    model: [qsTr("阅读"), qsTr("手写"), qsTr("橡皮"), qsTr("撤销"), qsTr("重做"), qsTr("另存为")]
                    QQC2.ToolButton {
                        required property int index
                        required property string modelData
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.minimumHeight: 46
                        text: modelData
                        checked: index === Math.min(ink.tool, Okular.InkLayer.Stroke)
                        enabled: index === 3 ? root.document.canUndo : index === 4 ? root.document.canRedo : true
                        onClicked: {
                            if (index < 3) ink.tool = index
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
