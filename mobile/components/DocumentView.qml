/*
    SPDX-FileCopyrightText: 2015 Marco Martin <mart@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick 2.15
import QtQuick.Controls 2.15 as QQC2
import org.kde.okular 2.0
import "private"

/**
 * A touchscreen optimized view for a document
 * 
 * It supports changing pages by a swipe gesture, pinch zoom
 * and flicking to scroll around
 */
QQC2.ScrollView {
    id: root
    property DocumentItem document
    property PageItem page: mouseArea.currPageDelegate.pageItem
    signal clicked

    signal urlOpened

    clip: true
    property bool writing: false
    property bool wholePage: false
    readonly property bool zoomed: flick.contentWidth > flick.width + 1
    readonly property real ratio: mouseArea.currPageDelegate.pageRatio || 1
    readonly property real minimumWidth: Math.min(flick.width, flick.height * ratio)

    readonly property real relativeZoom: page.width / Math.max(1, flick.width)
    readonly property real scrollX: flick.contentX / Math.max(1, flick.contentWidth)
    readonly property real scrollY: flick.contentY / Math.max(1, flick.contentHeight)

    function restore(whole, scale, x, y) {
        fit(whole)
        if (!whole && scale > 1) zoom(scale, 0, 0)
        flick.contentX = Math.max(0, Math.min(flick.contentWidth - flick.width, x * flick.contentWidth))
        flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, y * flick.contentHeight))
    }

    function fit(whole) {
        wholePage = whole
        resizeTimer.stop()
        if (!(ratio > 0 && isFinite(ratio) && flick.width > 0 && flick.height > 0)) return
        const w = whole ? minimumWidth : flick.width
        flick.contentWidth = flick.width
        flick.contentHeight = Math.max(flick.height, w / ratio)
        flick.contentX = flick.contentY = 0
    }

    function zoom(factor, x = flick.width / 2, y = flick.height / 2) {
        if (writing || !document.opened || !(page.width > 0)) return
        resizeTimer.stop()
        const w = Math.max(minimumWidth, Math.min(flick.width * 4, page.width * factor))
        wholePage = w <= minimumWidth
        const oldX = (flick.contentX + x - page.x) / page.width
        const oldY = (flick.contentY + y - page.y) / page.height
        flick.contentWidth = Math.max(flick.width, w)
        flick.contentHeight = Math.max(flick.height, w / ratio)
        flick.contentX = Math.max(0, Math.min(flick.contentWidth - flick.width, (flick.contentWidth - w) / 2 + oldX * w - x))
        flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, (flick.contentHeight - w / ratio) / 2 + oldY * w / ratio - y))
    }

    function turn(delta) {
        const target = document.currentPage + delta
        if (!writing && !switchAnimation.running && target >= 0 && target < document.pageCount)
            document.currentPage = target
    }

    onRatioChanged: resizeTimer.restart()
    
    //NOTE: on some themes it tries to set the flickable to interactive
    //but we need it always non interactive as we need to manage
    //dragging by ourselves
    Component.onCompleted: flick.interactive = false
    Flickable {
        id: flick
        interactive: false
        onWidthChanged: resizeTimer.restart()
        onHeightChanged: {
            // Hiding the header should keep the reader's position.
            if (root.wholePage || resizeTimer.running || !(root.ratio > 0)) {
                resizeTimer.restart()
            } else {
                contentHeight = Math.max(height, contentWidth / root.ratio)
                returnToBounds()
            }
        }

        Connections {
            target: root.document
            function onUrlChanged() {
                root.wholePage = false
                resizeTimer.restart()
                root.urlOpened()
            }
            function onCurrentPageChanged() {
                flick.contentX = flick.contentY = 0
            }
        }
        Timer {
            id: resizeTimer
            interval: 80
            onTriggered: root.fit(root.wholePage)
        }

        PinchArea {
            width: flick.contentWidth
            height: flick.contentHeight
            property point pivot
            onPinchStarted: pinch => {
                if (root.writing) {
                    pinch.accepted = false
                    return
                }
                pivot = pinch.center
                resizeTimer.stop()
            }
            onPinchUpdated: pinch => {
                preview.xScale = preview.yScale = Math.max(root.minimumWidth / root.page.width,
                    Math.min(flick.width * 4 / root.page.width, pinch.scale))
            }
            onPinchFinished: {
                const factor = preview.xScale
                preview.xScale = preview.yScale = 1
                root.zoom(factor, pivot.x - flick.contentX, pivot.y - flick.contentY)
            }
            MouseArea {
                id: mouseArea
                transform: Scale {
                    id: preview
                    origin.x: mouseArea.parent.pivot.x
                    origin.y: mouseArea.parent.pivot.y
                }
                width: parent.width
                height: parent.height

                property real oldMouseX
                property real oldMouseY
                property real startMouseX
                property real startMouseY
                property bool incrementing: true
                property PageView currPageDelegate: page1
                property PageView prevPageDelegate: page2
                property PageView nextPageDelegate: page3

                onPressed: (mouse) => {
                    var pos = mapToItem(flick, mouse.x, mouse.y);
                    startMouseX = oldMouseX = pos.x;
                    startMouseY = oldMouseY = pos.y;
                }
                onPositionChanged: (mouse) => {
                    if (root.writing) return
                    var pos = mapToItem(flick, mouse.x, mouse.y);

                    flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, flick.contentY - (pos.y - oldMouseY)));

                    if (!root.zoomed && ((pos.x - oldMouseX > 0 && flick.atXBeginning) ||
                        (pos.x - oldMouseX < 0 && flick.atXEnd))) {
                        currPageDelegate.x += pos.x - oldMouseX;
                        mouseArea.incrementing = currPageDelegate.x <= 0;
                    } else {
                        flick.contentX = Math.max(0, Math.min(flick.contentWidth - flick.width, flick.contentX - (pos.x - oldMouseX)));
                    }

                    oldMouseX = pos.x;
                    oldMouseY = pos.y;
                }
                onReleased: {
                    if (root.writing) {
                        resetAnim.running = true
                    } else if (root.document.currentPage > 0 &&
                        currPageDelegate.x > width/6) {
                        switchAnimation.running = true;
                    } else if (root.document.currentPage < document.pageCount-1 &&
                        currPageDelegate.x < -width/6) {
                        switchAnimation.running = true;
                    } else {
                        resetAnim.running = true;
                    }
                }
                onCanceled: {
                    resetAnim.running = true;
                }
                onDoubleClicked: root.fit(false)
                onClicked: (mouse) => {
                    var pos = mapToItem(flick, mouse.x, mouse.y);
                    if (Math.abs(startMouseX - pos.x) < 20 &&
                        Math.abs(startMouseY - pos.y) < 20) {
                        root.clicked();
                    }
                }
                onWheel: (wheel) => {
                    if (wheel.modifiers & Qt.ControlModifier) {
                        root.zoom(Math.pow(1.2, wheel.angleDelta.y / 120), wheel.x - flick.contentX, wheel.y - flick.contentY)
                    } else if (!root.writing) {
                        const delta = (wheel.pixelDelta.x === 0 && wheel.pixelDelta.y === 0) ? wheel.angleDelta : wheel.pixelDelta
                        flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, flick.contentY - delta.y))
                        flick.contentX = Math.max(0, Math.min(flick.contentWidth - flick.width, flick.contentX - delta.x))
                    }
                }

                PageView {
                    id: page1
                    document: root.document
                    z: 2
                }
                PageView {
                    id: page2
                    document: root.document
                    z: 1
                }
                PageView {
                    id: page3
                    document: root.document
                    z: 0
                }

                    
                Binding {
                    target: mouseArea.currPageDelegate
                    property: "pageNumber"
                    value: root.document.currentPage
                    restoreMode: Binding.RestoreNone
                }
                Binding {
                    target: mouseArea.currPageDelegate
                    property: "visible"
                    value: true
                    restoreMode: Binding.RestoreNone
                }

                Binding {
                    target: mouseArea.prevPageDelegate
                    property: "pageNumber"
                    value: root.document.currentPage - 1
                    restoreMode: Binding.RestoreNone
                }
                Binding {
                    target: mouseArea.prevPageDelegate
                    property: "visible"
                    value: !mouseArea.incrementing && root.document.currentPage > 0
                    restoreMode: Binding.RestoreNone
                }

                Binding {
                    target: mouseArea.nextPageDelegate
                    property: "pageNumber"
                    value: root.document.currentPage + 1
                    restoreMode: Binding.RestoreNone
                }
                Binding {
                    target: mouseArea.nextPageDelegate
                    property: "visible"
                    value: mouseArea.incrementing && root.document.currentPage < document.pageCount-1
                    restoreMode: Binding.RestoreNone
                }
                
                SequentialAnimation {
                    id: switchAnimation
                    ParallelAnimation {
                        NumberAnimation {
                            target: flick
                            properties: "contentY"
                            to: 0
                            easing.type: Easing.InQuad
                            //hardcoded number, we would need units from kirigami
                            //which cannot depend from here
                            duration: 250
                        }
                        NumberAnimation {
                            target: mouseArea.currPageDelegate
                            properties: "x"
                            to: mouseArea.incrementing ? -mouseArea.currPageDelegate.width : mouseArea.currPageDelegate.width
                            easing.type: Easing.InQuad
                            //hardcoded number, we would need units from kirigami
                            //which cannot depend from here
                            duration: 250
                        }
                    }
                    ScriptAction {
                        script: {
                            mouseArea.currPageDelegate.z = 0;
                            mouseArea.prevPageDelegate.z = 1;
                            mouseArea.nextPageDelegate.z = 2;
                        }
                    }
                    ScriptAction {
                        script: {
                            mouseArea.currPageDelegate.x = 0
                            var oldCur = mouseArea.currPageDelegate;
                            var oldPrev = mouseArea.prevPageDelegate;
                            var oldNext = mouseArea.nextPageDelegate;

                            if (mouseArea.incrementing) {
                                root.document.currentPage++;
                                mouseArea.currPageDelegate = oldNext;
                                mouseArea.prevPageDelegate = oldCur;
                                mouseArea. nextPageDelegate = oldPrev;
                            } else {
                                root.document.currentPage--;
                                mouseArea.currPageDelegate = oldPrev;
                                mouseArea.nextPageDelegate = oldCur;
                                mouseArea.prevPageDelegate = oldNext;
                            }
                            mouseArea.currPageDelegate.z = 2;
                            mouseArea.prevPageDelegate.z = 1;
                            mouseArea.nextPageDelegate.z = 0;
                        }
                    }
                }
                NumberAnimation {
                    id: resetAnim
                    target: mouseArea.currPageDelegate
                    properties: "x"
                    to: 0
                    easing.type: Easing.InQuad
                    duration: 250
                }
            }
        }
    }
}
