// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtTest
import org.kde.okular 2.0

Item {
    width: 600
    height: 450

    DocumentItem { id: doc }
    DocumentView {
        id: view
        anchors.fill: parent
        document: doc
        writing: ink.writing
    }
    InkLayer {
        id: ink
        parent: view.page
        anchors.fill: parent
        document: doc
    }

    Connections {
        target: view.page
        function onFrameReady() { ink.clearPreview() }
    }
    TestCase {
        name: "MobileReader"
        when: windowShown

        function initTestCase() {
            doc.url = Qt.resolvedUrl("../../../autotests/data/file2.pdf")
            verify(doc.canAnnotate)
            tryVerify(() => view.page.width > 0)
            wait(150)
        }

        function init() {
            doc.currentPage = 0
            ink.tool = InkLayer.Pan
            view.fit(false)
            wait(100)
        }

        // file2.pdf has two black text lines near the top left. Sample the
        // displayed pixels, including the interval before the new raster arrives.
        function hasTextPixels() {
            const image = grabImage(view)
            // QtTest may crop a device-pixel window grab to the logical item size.
            const scale = Math.max(image.width / view.width, view.Screen.devicePixelRatio)
            for (let y = Math.floor(62 * scale); y < Math.min(image.height, 187 * scale); y += 2)
                for (let x = Math.floor(62 * scale); x < Math.min(image.width, 210 * scale); x += 2)
                    if (image.red(x, y) < 150 && image.green(x, y) < 150) return true
            return false
        }

        function test_frameContinuity() {
            tryVerify(hasTextPixels)
            for (const factor of [1.45, 1 / 1.45]) {
                view.zoom(factor, 0, 0)
                for (let i = 0; i < 14; ++i) {
                    wait(20)
                    verify(hasTextPixels(), "Blank zoom frame " + i)
                }
            }
            ink.tool = InkLayer.Pen
            mouseDrag(ink, 170, 240, 130, 35)
            verify(doc.canUndo)
            for (let i = 0; i < 14; ++i) {
                wait(20)
                verify(hasTextPixels(), "Blank annotation frame " + i)
            }
            doc.undo()
            tryVerify(hasTextPixels)
        }

        function test_marks() {
            for (const tool of [InkLayer.Line, InkLayer.Arrow, InkLayer.Box, InkLayer.Oval,
                                InkLayer.Highlight, InkLayer.Underline, InkLayer.Strike, InkLayer.Squiggle, InkLayer.Polygon]) {
                ink.tool = tool
                if (tool === InkLayer.Polygon) {
                    mouseClick(ink, 70, 75)
                    mouseClick(ink, 210, 80)
                    mouseClick(ink, 150, 200)
                    verify(ink.polygonPending)
                    ink.finishPolygon()
                } else {
                    mouseDrag(ink, 70, 75, 65, tool >= InkLayer.Highlight ? 6 : 60)
                }
                verify(doc.canUndo, "Create tool " + tool)
                ink.tool = InkLayer.Area
                mouseDrag(ink, 45, 50, 200, 185)
                doc.undo()
                verify(doc.canUndo, "Erase tool " + tool)
                doc.undo()
                verify(!doc.canUndo)
            }
        }

        function test_labels() {
            for (const tool of [InkLayer.Note, InkLayer.FreeText, InkLayer.Stamp]) {
                ink.tool = tool
                ink.label = tool === InkLayer.Stamp ? "Draft" : "Mobile annotation"
                mouseClick(ink, 100, 180)
                verify(doc.canUndo)
                if (tool !== InkLayer.Stamp) verify(doc.pageNotes().includes(ink.label))
                doc.undo()
                verify(!doc.canUndo)
                doc.redo()
                verify(doc.canUndo)
                doc.undo()
            }
        }

        function test_navigation() {
            view.fit(true)
            verify(view.page.height <= view.height + 1)
            view.fit(false)
            fuzzyCompare(view.page.width, view.width, 1)
            view.zoom(1.5)
            verify(view.zoomed)
            mouseDrag(view, 500, 200, -420, 0)
            wait(300)
            compare(doc.currentPage, 0)
            view.turn(1)
            compare(doc.currentPage, 1)
            view.turn(1)
            compare(doc.currentPage, 1)
            view.turn(-1)
            view.fit(false)
        }

        function test_pinch() {
            view.fit(false)
            const fingers = touchEvent(view)
            fingers.press(0, view, 250, 200).press(1, view, 350, 200).commit()
            wait(40)
            fingers.move(0, view, 220, 200).move(1, view, 380, 200).commit()
            wait(40)
            fingers.move(0, view, 170, 200).move(1, view, 430, 200).commit()
            wait(40)
            fingers.release(0, view, 170, 200).release(1, view, 430, 200).commit()
            wait(40)
            tryVerify(() => view.zoomed)
            verify(!doc.canUndo)
            view.fit(false)
        }

        function test_touch() {
            ink.tool = InkLayer.Pen
            ink.fingerInk = false
            const finger = touchEvent(ink)
            finger.press(0, ink, 420, 150).commit()
            finger.move(0, ink, 250, 150).commit()
            finger.release(0, ink, 120, 150).commit()
            tryCompare(doc, "currentPage", 1)
            verify(!doc.canUndo)
            ink.fingerInk = true
            finger.press(0, ink, 100, 150).commit()
            finger.move(0, ink, 200, 150).commit()
            finger.release(0, ink, 300, 150).commit()
            tryVerify(() => doc.canUndo)
            mouseDrag(ink, 200, 100, 0, 100, Qt.RightButton)
            compare(ink.tool, InkLayer.Pen)
            doc.undo()
            verify(doc.canUndo)
            doc.undo()
            verify(!doc.canUndo)
        }
    }
}
