// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QWidget>
#include <QSet>
#include <functional>
#include <array>

class InkButton;
class QToolButton;
class PageViewAnnotator;
class QAction;
class KActionCollection;

class InkToolbar final : public QWidget
{
public:
    InkToolbar(QWidget *viewport, PageViewAnnotator *annotator, QAction *browse, QAction *undo, QAction *redo, KActionCollection *actions);
    enum class Device { Mouse, Pen, Touch };
    enum class Tool { Hand, Ink, Erase };
    void focusDevice(Device device);
    Tool tool(Device device) const;
    bool erasing() const;
    enum class EraseMode { Stroke, Partial, Area };
    EraseMode eraseMode() const { return m_mode; }
    int eraseRadius() const { return m_radius; }
    bool eraseHighlights() const { return m_includeHighlights; }
    void closePanel();
    void setPageNumber(int page, int total);
    void syncLegacyBars();
    std::function<void()> customZoom;
    std::function<void()> jumpToLabel;
    std::function<QString()> pageInfo;
    void selectPen();
    std::function<bool()> busy;

protected:
    void paintEvent(QPaintEvent *) override;
    bool eventFilter(QObject *, QEvent *) override;

private:
    void editPens();
    void editToolbar();
    void loadLayout();
    QAction *findAction(const QString &key) const;
    void updateFileBar();
    void setFileBarCollapsed(bool collapsed);
    QWidget *m_fileBar = nullptr;
    QToolButton *m_expandFiles = nullptr;
    InkButton *m_more = nullptr;
    QList<InkButton *> m_defaults;
    QSet<InkButton *> m_hidden;
    void openMenu(InkButton *button, const QString &section);
    KActionCollection *m_actions;
    void togglePanel(InkButton *anchor);
    void placePanel();
    void paintSurface(QWidget *surface, const QList<QLine> &lines);
    QList<QLine> m_panelLines;
    QWidget *m_panel;
    InkButton *m_anchor = nullptr;
    QHash<InkButton *, QList<InkButton *>> m_groups;
    EraseMode m_mode = EraseMode::Stroke;
    int m_radius = 6;
    bool m_includeHighlights = true;
    void loadPens();
    void arrange();
    void refresh();
    void moveWithinPage(QPoint pos);
    PageViewAnnotator *m_annotator;
    QAction *m_browse;
    QList<InkButton *> m_buttons;
    QList<QLine> m_separators;
    InkButton *m_pageNumber;
    InkButton *m_grip;
    InkButton *m_fold;
    InkButton *m_erase;
    InkButton *m_hand;
    QList<InkButton *> m_pens;
    Device m_device = Device::Mouse;
    std::array<Tool, 3> m_tools{Tool::Hand, Tool::Ink, Tool::Hand};
    void choose(Tool tool);
    QPointF m_position;
    QPoint m_dragOffset;
    InkButton *m_pressed = nullptr;
    bool m_collapsed;
    bool m_vertical;
    InkButton *m_rotate;
};
