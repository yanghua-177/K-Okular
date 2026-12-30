// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtTest
import org.kde.okular 2.0
import "../ui"

Item {
    width: 800
    height: 540
    DocumentItem { id: doc }
    InkLayer { id: pen; document: doc; visible: false; tool: InkLayer.Pen }
    ReadingStrip {
        id: view
        anchors.fill: parent
        columns: 2
        document: doc
        pen: pen
    }

    TestCase {
        name: "ReadingStrip"
        when: windowShown
        function test_pageTarget() {
            doc.url = Qt.resolvedUrl("../../../autotests/data/file2.pdf")
            tryCompare(doc, "pageCount", 2)
            doc.currentPage = 0
            wait(250)
            mouseDrag(view, 510, 120, 95, 40)
            compare(doc.currentPage, 1)
            verify(doc.canUndo)
            pen.tool = InkLayer.Stroke
            mouseDrag(view, 160, 75, 0, 130)
            compare(doc.currentPage, 0)
            doc.undo()
            verify(!doc.canUndo, "Erasing the left page must not touch the right page")
            doc.redo()
            mouseDrag(view, 555, 75, 0, 130)
            doc.undo()
            verify(doc.canUndo)
            doc.undo()
            verify(!doc.canUndo)
            view.columns = 1
            doc.currentPage = 1
            wait(250)
            view.zoom(1.5)
            wait(120)
            compare(view.relativeZoom, 1.5)
            pen.tool = InkLayer.Pen
            mouseDrag(view, 240, 160, 120, 70)
            compare(doc.currentPage, 1)
            verify(doc.canUndo)
            doc.undo()
        }
    }
}
