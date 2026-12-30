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
