// SPDX-License-Identifier: GPL-2.0-or-later
#include "inktoolbar.h"
#include "pageviewannotator.h"
#include "settings.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>
#include <QAbstractButton>
#include <QAction>
#include <QPainter>
#include <QPainterPath>
#include <QPointerEvent>
#include <KColorButton>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>
#include <QMenu>
#include <QMenuBar>
#include <QToolBar>
#include <QToolButton>
#include <QListWidget>
#include <QCheckBox>
#include <QStyle>
#include <QTimer>
#include <KHamburgerMenu>
#include <KXmlGuiWindow>

namespace
{
enum class Item { Grip, Shortcut, Previous, PageNumber, Next, More, Notes, Options, Poly, Select, Hand, Settings, Pen, Erase, Color, Width, Undo, Redo, Highlight, Underline, Arrow, Box, Shapes, Line, Oval, Strike, Wave, EraseMode, Radius, Include, Minus, Plus, Fit, Full, Single, Facing, Turn, Rotate, Fold };
constexpr int cell = 42;
constexpr int padding = 12;
constexpr int gripWidth = 28;
constexpr int gap = 10;

KConfigGroup toolbarConfig()
{
    return KSharedConfig::openConfig()->group(QStringLiteral("InkToolbar"));
}
}

class InkButton final : public QAbstractButton
{
public:
    InkButton(Item kind, const QString &tip, QWidget *parent) : QAbstractButton(parent), kind(kind)
    {
        setToolTip(tip);
        setAccessibleName(tip);
        setAttribute(Qt::WA_AcceptTouchEvents);
        setAttribute(Qt::WA_TabletTracking);
        setFocusPolicy(kind == Item::Grip ? Qt::NoFocus : Qt::TabFocus);
        setCursor(kind == Item::Grip ? Qt::OpenHandCursor : Qt::PointingHandCursor);
    }
    const Item kind;
    QColor color;
    QString penName;
    double lineWidth = 0;
    bool selected = false;
    bool expanded = false;
    QAction *command = nullptr;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.translate(width() / 2., height() / 2.);
        const bool dark = palette().window().color().lightness() < 128;
        const QColor accent = dark ? QColor(120, 188, 255) : QColor(30, 99, 212);
        const QColor ink = dark ? QColor(235, 240, 248) : QColor(38, 48, 66);
        if (!isEnabled()) {
            p.setOpacity(0.28);
        }
        if ((selected && kind != Item::Color) || underMouse() || hasFocus() || isDown()) {
            QColor fill = selected ? accent : ink;
            fill.setAlpha(isDown() ? 62 : (selected ? 39 : 20));
            p.setBrush(fill);
            p.setPen(hasFocus() ? QPen(accent, 1.5) : QPen(Qt::NoPen));
            p.drawRoundedRect(QRectF(-width()/2. + 2, -height()/2. + 2, width()-4, height()-4), 11, 11);
        }
        const QColor fg = selected ? accent : ink;
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(fg, 1.9, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        if (expanded) {
            p.setBrush(accent);
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(0,15), 1.7, 1.7);
            p.setPen(QPen(fg, 1.9, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
        }
        switch (kind) {
        case Item::Shortcut:
            if (command) {
                command->icon().paint(&p, QRect(-10, -10, 20, 20));
            }
            break;
        case Item::Previous:
        case Item::Next:
            if (property("vertical").toBool()) {
                p.rotate(90);
            }
            if (kind == Item::Previous) {
                p.rotate(180);
            }
            p.drawPolyline(QPolygonF{{-3, -7}, {4, 0}, {-3, 7}});
            break;
        case Item::PageNumber: {
            auto font = p.font();
            font.setPixelSize(13);
            font.setWeight(QFont::DemiBold);
            p.setFont(font);
            const int room = width() - 4;
            if (p.fontMetrics().horizontalAdvance(text()) <= room) {
                p.drawText(QRect(-width()/2, -height()/2, width(), height()), Qt::AlignCenter, text());
            } else {
                const auto parts = text().split(QLatin1Char('/'));
                for (int i = 0; i < parts.size(); ++i) {
                    p.save();
                    const auto scale = qMin(1., double(room) / qMax(1, p.fontMetrics().horizontalAdvance(parts[i])));
                    p.translate(0, i ? 7 : -7);
                    p.scale(scale, 0.9);
                    p.drawText(QRect(-100,-9,200,18), Qt::AlignCenter, parts[i]);
                    p.restore();
                }
                p.setPen(QPen(fg, 1));
                p.drawLine(-9,0,9,0);
            }
            break;
        }
        case Item::Grip:
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(142, 152, 169));
            for (int x : {-3, 3}) {
                for (int y : {-6, 0, 6}) {
                    p.drawEllipse(QPointF(x, y), 1.55, 1.55);
                }
            }
            break;
        case Item::More:
        case Item::Options:
            p.setPen(Qt::NoPen);
            p.setBrush(fg);
            for (int x : {-7,0,7}) {
                p.drawEllipse(QPointF(x,0),1.9,1.9);
            }
            break;
        case Item::Notes:
            p.drawPolygon(QPolygonF{{-8,-9},{8,-9},{8,3},{2,9},{-8,9}});
            p.drawPolyline(QPolygonF{{2,9},{2,3},{8,3}});
            p.drawLine(-4,-4,4,-4);
            p.drawLine(-4,0,1,0);
            break;
        case Item::Poly:
            p.drawPolygon(QPolygonF{{0,-10},{10,-2},{6,9},{-6,9},{-10,-2}});
            break;
        case Item::Select:
            p.setPen(QPen(fg, 1.7, Qt::DashLine, Qt::FlatCap));
            p.drawRect(QRectF(-9,-9,16,15));
            p.setPen(QPen(fg, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(dark ? QColor(36,41,52) : QColor(Qt::white));
            p.drawPolygon(QPolygonF{{0,0},{10,4},{6,6},{4,10}});
            break;
        case Item::Hand: {
            QPainterPath hand;
            hand.moveTo(-6,1);
            hand.lineTo(-6,-6);
            hand.cubicTo(-6,-9,-2,-9,-2,-6);
            hand.lineTo(-2,-9);
            hand.cubicTo(-2,-12,2,-12,2,-9);
            hand.lineTo(2,-6);
            hand.cubicTo(2,-10,6,-10,6,-6);
            hand.lineTo(6,-3);
            hand.cubicTo(6,-6,10,-6,10,-3);
            hand.lineTo(9,4);
            hand.cubicTo(8,12,-2,12,-5,8);
            hand.lineTo(-10,1);
            hand.cubicTo(-12,-2,-9,-4,-6,1);
            p.drawPath(hand);
            break;
        }
        case Item::Settings:
            for (int y : {-7,0,7}) {
                const int x = y ? -4 : 4;
                p.drawLine(-9,y,x-3,y);
                p.drawLine(x+3,y,9,y);
                p.drawEllipse(QPointF(x,y),2.4,2.4);
            }
            break;
        case Item::Pen: {
            QPainterPath nib;
            nib.moveTo(-9, 9);
            nib.lineTo(-6, -3);
            nib.lineTo(3, -6);
            nib.lineTo(6, -3);
            nib.lineTo(3, 6);
            nib.closeSubpath();
            p.drawPath(nib);
            p.drawLine(-9, 9, -2, 2);
            p.drawEllipse(QPointF(-1, 1), 1.7, 1.7);
            p.drawLine(5, -9, 9, -5);
            break;
        }
        case Item::Erase:
            p.drawPolygon(QPolygonF{{-10, 2}, {1, -9}, {10, 0}, {2, 8}, {-4, 8}});
            p.drawLine(-5, -3, 4, 6);
            p.drawLine(2, 8, 10, 8);
            break;
        case Item::Color:
            p.translate(0,-2);
            p.setPen(QPen(QColor(145, 154, 169, 100), 1));
            p.setBrush(color);
            p.drawEllipse(QPointF(), 10.5, 10.5);
            if (selected) {
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen((dark && color.lightness() < 65) || (!dark && color.lightness() > 200) ? ink : color, 2));
                p.drawEllipse(QPointF(), 14.5, 14.5);
                p.setPen(QPen(qGray(color.rgb()) > 155 ? Qt::black : Qt::white, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                p.drawPolyline(QPolygonF{{-4, 0}, {-1, 3}, {4, -3}});
            }
            p.setPen(QPen((dark && color.lightness() < 65) || (!dark && color.lightness() > 200) ? ink : color,
                          qBound(1.0, lineWidth, 4.5), Qt::SolidLine, Qt::RoundCap));
            p.drawLine(-7,19,7,19);
            break;
        case Item::Width:
            p.setPen(QPen(fg, lineWidth * 1.65, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(-9, 4, 9, -4);
            break;
        case Item::Redo:
            p.scale(-1, 1);
            Q_FALLTHROUGH();
        case Item::Undo: {
            QPainterPath arrow;
            arrow.moveTo(-9, -3);
            arrow.lineTo(2, -3);
            arrow.cubicTo(11, -3, 11, 8, 2, 8);
            arrow.lineTo(-2, 8);
            p.drawPath(arrow);
            p.drawPolyline(QPolygonF{{-4, -8}, {-9, -3}, {-4, 2}});
            break;
        }
        case Item::Highlight:
            p.drawPolyline(QPolygonF{{3,-10}, {-6,-1}, {0,5}, {9,-4}});
            p.drawLine(-4, 2, -7, 5);
            p.setPen(QPen(QColor(238, 176, 23), 3, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(-9, 9, 9, 9);
            break;
        case Item::Underline: {
            QPainterPath u;
            u.moveTo(-6,-9);
            u.lineTo(-6,-1);
            u.cubicTo(-6,7,6,7,6,-1);
            u.lineTo(6,-9);
            p.drawPath(u);
            p.drawLine(-8,9,8,9);
            break;
        }
        case Item::Arrow:
            p.drawLine(-8,8,8,-8);
            p.drawPolyline(QPolygonF{{-2,-8}, {8,-8}, {8,2}});
            break;
        case Item::Box:
            p.drawRoundedRect(QRectF(-9,-7,18,14),2,2);
            break;
        case Item::Shapes:
            p.drawRoundedRect(QRectF(-10,-9,13,13),2,2);
            p.setBrush(dark ? QColor(36,41,52) : QColor(Qt::white));
            p.drawEllipse(QPointF(4,4),6,6);
            break;
        case Item::Line: p.drawLine(-8,8,8,-8); break;
        case Item::Oval: p.drawEllipse(QRectF(-10,-7,20,14)); break;
        case Item::Strike:
            p.drawText(QRect(-10,-12,20,24),Qt::AlignCenter,QStringLiteral("S"));
            p.drawLine(-8,0,8,0);
            break;
        case Item::Wave:
            p.drawLine(-8,-6,8,-6);
            p.drawLine(-8,-1,6,-1);
            p.drawPolyline(QPolygonF{{-9,7},{-6,4},{-3,7},{0,4},{3,7},{6,4},{9,7}});
            break;
        case Item::EraseMode: {
            QFont label = font();
            label.setPixelSize(12);
            label.setWeight(QFont::DemiBold);
            p.setFont(label);
            p.drawText(QRect(-21,-15,42,30),Qt::AlignCenter,penName);
            break;
        }
        case Item::Radius:
            p.setBrush(QColor(fg.red(),fg.green(),fg.blue(),40));
            p.drawEllipse(QPointF(),lineWidth,lineWidth);
            break;
        case Item::Include:
            p.drawRoundedRect(QRectF(-10,-8,20,13),2,2);
            p.drawLine(-6,-2,6,-2);
            p.setPen(QPen(QColor(238,176,23),3,Qt::SolidLine,Qt::RoundCap));
            p.drawLine(-7,9,7,9);
            break;
        case Item::Plus: p.drawLine(0,-8,0,8); Q_FALLTHROUGH();
        case Item::Minus: p.drawLine(-8,0,8,0); break;
        case Item::Fit:
            p.drawLine(-10,-8,-10,8);
            p.drawLine(10,-8,10,8);
            p.drawLine(-6,0,6,0);
            p.drawPolyline(QPolygonF{{-3,-3},{-6,0},{-3,3}});
            p.drawPolyline(QPolygonF{{3,-3},{6,0},{3,3}});
            break;
        case Item::Full:
            for (int i = 0; i < 4; ++i) {
                p.drawPolyline(QPolygonF{{-9,-4},{-9,-9},{-4,-9}});
                p.rotate(90);
            }
            break;
        case Item::Single: p.drawRoundedRect(QRectF(-7,-10,14,20),1,1); break;
        case Item::Facing:
            p.drawRoundedRect(QRectF(-10,-8,20,16),1,1);
            p.drawLine(0,-8,0,8);
            break;
        case Item::Turn:
            p.drawArc(QRectF(-8,-8,16,16), 40*16, 270*16);
            p.drawPolyline(QPolygonF{{1,-5},{7,-5},{7,-11}});
            break;
        case Item::Rotate:
            p.drawRoundedRect(QRectF(-10,-9,7,14),1.5,1.5);
            p.drawRoundedRect(QRectF(-1,3,12,6),1.5,1.5);
            p.drawArc(QRectF(-5,-9,14,14), 15*16, 72*16);
            p.drawPolyline(QPolygonF{{5,-4}, {9,-2}, {11,-6}});
            break;
        case Item::Fold:
            if (selected) {
                p.scale(1, -1);
            }
            p.drawPolyline(QPolygonF{{-6, -3}, {0, 3}, {6, -3}});
            break;
        }
    }
};

static void activateAnnotation(QAction *action)
{
    action->setProperty("floatingActivation", true);
    action->trigger();
    action->setProperty("floatingActivation", QVariant());
}

InkToolbar::InkToolbar(QWidget *viewport, PageViewAnnotator *annotator, QAction *browse, QAction *undo, QAction *redo, KActionCollection *actions)
    : QWidget(viewport), m_annotator(annotator), m_browse(browse)
{
    m_actions = actions;
    setObjectName(QStringLiteral("inkToolbar"));
    setAttribute(Qt::WA_NoMousePropagation);
    setAttribute(Qt::WA_AcceptTouchEvents);
    setCursor(Qt::ArrowCursor);
    hide();
    const bool zh = QLocale().language() == QLocale::Chinese;
    m_panel = new QWidget(viewport);
    m_panel->setObjectName(QStringLiteral("inkPanel"));
    m_panel->setAttribute(Qt::WA_NoMousePropagation);
    m_panel->setAttribute(Qt::WA_AcceptTouchEvents);
    m_panel->setCursor(Qt::ArrowCursor);
    m_panel->installEventFilter(this);
    m_panel->hide();
    InkButton *group = nullptr;
    const auto add = [this, &group](Item kind, const QString &name, const QString &label) {
        auto *b = new InkButton(kind, label, group ? m_panel : this);
        b->setObjectName(name);
        b->installEventFilter(this);
        if (group) {
            m_groups[group].append(b);
        } else {
            m_buttons.append(b);
        }
        return b;
    };
    const auto options = [&](const QString &section, const QString &hint) {
        auto *b = add(Item::Options,section,hint);
        connect(b,&QAbstractButton::clicked,this,[this,b,section] { openMenu(b,section); });
    };
    m_grip = add(Item::Grip, QStringLiteral("inkDrag"), zh ? QStringLiteral("拖动工具栏") : i18n("Move toolbar"));
    auto *area = add(Item::Select, QStringLiteral("inkSelect"), zh ? QStringLiteral("框选页面区域") : i18n("Area selection"));
    auto *selection = actions->action(QStringLiteral("mouse_select"));
    connect(area, &QAbstractButton::clicked, selection, &QAction::trigger);
    connect(selection, &QAction::toggled, area, [area](bool on) {
        area->selected = on;
        area->update();
    });
    area->selected = selection->isChecked();
    m_hand = add(Item::Hand, QStringLiteral("inkHand"), zh ? QStringLiteral("拖动页面") : i18n("Pan page"));
    connect(m_hand, &QAbstractButton::clicked, this, [this] { choose(Tool::Hand); });
    connect(browse, &QAction::triggered, this, [this] {
        m_tools[static_cast<int>(Device::Mouse)] = Tool::Hand;
        refresh();
    });
    auto *pen = add(Item::Pen, QStringLiteral("inkPen"), zh ? QStringLiteral("手写笔") : i18n("Stylus"));
    connect(pen, &QAbstractButton::clicked, this, &InkToolbar::selectPen);
    m_erase = add(Item::Erase, QStringLiteral("inkErase"), zh ? QStringLiteral("橡皮擦") : i18n("Eraser"));
    connect(m_erase, &QAbstractButton::clicked, this, [this] {
        choose(Tool::Erase);
    });
    auto *highlight = add(Item::Highlight, QStringLiteral("inkHighlight"), zh ? QStringLiteral("文本标记") : i18n("Text markup"));
    auto *shapes = add(Item::Shapes, QStringLiteral("inkShapes"), zh ? QStringLiteral("形状") : i18n("Shapes"));
    auto *notes = add(Item::Notes, QStringLiteral("inkNotes"), zh ? QStringLiteral("文字、便签与图章") : i18n("Text, notes and stamps"));
    connect(notes,&QAbstractButton::clicked,this,[this,notes] { openMenu(notes,QStringLiteral("notes")); });
    group = pen;
    for (int index = 0; index < 5; ++index) {
        auto *swatch = add(Item::Color, QStringLiteral("inkColor%1").arg(index), QString());
        m_pens.append(swatch);
        connect(swatch, &QAbstractButton::clicked, this, [this, swatch] {
            selectPen();
            m_annotator->setInkPreset(swatch->color, swatch->lineWidth);
            refresh();
        });
    }
    loadPens();
    for (const int width : {1, 2, 4}) {
        auto *sample = add(Item::Width, QStringLiteral("inkWidth%1").arg(width), zh ? QStringLiteral("笔迹粗细 %1").arg(width) : i18n("Pen width %1", width));
        sample->lineWidth = width;
        connect(sample, &QAbstractButton::clicked, this, [this, width] {
            selectPen();
            m_annotator->setInkPreset({}, width);
        });
    }
    auto *edit = add(Item::Settings, QStringLiteral("inkSettings"), zh ? QStringLiteral("编辑常用笔") : i18n("Edit pens"));
    connect(edit, &QAbstractButton::clicked, this, &InkToolbar::editPens);
    options(QStringLiteral("penOptions"),zh ? QStringLiteral("原生画笔与批注属性") : i18n("Freehand and annotation properties"));
    group = m_erase;
    m_mode = EraseMode(qBound(0,toolbarConfig().readEntry("EraseMode",0),2));
    const QStringList modes = zh ? QStringList{QStringLiteral("整笔"),QStringLiteral("局部"),QStringLiteral("区域")}
                                 : QStringList{i18n("Full"),i18n("Cut"),i18n("Box")};
    for (int i = 0; i < modes.size(); ++i) {
        auto *button = add(Item::EraseMode, QStringLiteral("eraseMode%1").arg(i),modes.at(i));
        button->penName = modes.at(i);
        button->setProperty("modeIndex",i);
        connect(button,&QAbstractButton::clicked,this,[this,i] {
            choose(Tool::Erase);
            m_mode = EraseMode(i);
            auto config = toolbarConfig();
            config.writeEntry("EraseMode",i);
            config.sync();
            refresh();
        });
    }
    m_radius = toolbarConfig().readEntry("EraseRadius", 6);
    if (m_radius != 3 && m_radius != 6 && m_radius != 12) {
        m_radius = 6;
    }
    for (int radius : {3, 6, 12}) {
        auto *size = add(Item::Radius, QStringLiteral("eraseRadius%1").arg(radius),
                         zh ? QStringLiteral("擦除半径 %1 像素").arg(radius) : i18n("Erase strokes within %1 pixels",radius));
        size->lineWidth = radius;
        connect(size, &QAbstractButton::clicked, this, [this,radius] {
            choose(Tool::Erase);
            m_radius = radius;
            auto config = toolbarConfig();
            config.writeEntry("EraseRadius",radius);
            config.sync();
            refresh();
        });
    }
    m_includeHighlights = toolbarConfig().readEntry("IncludeHighlights",true);
    auto *include = add(Item::Include, QStringLiteral("eraseHighlights"), zh ? QStringLiteral("同时擦除文本高亮") : i18n("Also erase text highlights"));
    connect(include, &QAbstractButton::clicked, this, [this] {
        choose(Tool::Erase);
        m_includeHighlights = !m_includeHighlights;
        auto config = toolbarConfig();
        config.writeEntry("IncludeHighlights",m_includeHighlights);
        config.sync();
        refresh();
    });
    const auto addTool = [&](Item kind, const QString &key, const QString &label) {
        auto *action = actions->action(key);
        if (!action) {
            return;
        }
        auto *button = add(kind, key, zh ? label : action->toolTip());
        button->command = action;
        const auto sync = [this, action, button, group] {
            button->setEnabled(action->isEnabled());
            button->selected = action->isChecked();
            button->update();
            if (group != m_hand) {
                if (action->isChecked()) {
                    group->command = action;
                }
                group->selected = group->command && group->command->isChecked();
                group->update();
            }
        };
        if (group != m_hand && !group->command) {
            group->command = action;
        }
        connect(action, &QAction::changed, button, sync);
        connect(button, &QAbstractButton::clicked, this, [this, action, group] {
            if (group == m_hand) {
                if (!action->isCheckable() || !action->isChecked()) {
                    action->trigger();
                }
            } else if (!action->isChecked()) {
                activateAnnotation(action);
            }
        });
        sync();
    };
    group = m_hand;
    addTool(Item::Minus, QStringLiteral("view_zoom_out"), QStringLiteral("缩小"));
    addTool(Item::Plus, QStringLiteral("view_zoom_in"), QStringLiteral("放大"));
    addTool(Item::Fit, QStringLiteral("view_fit_to_width"), QStringLiteral("适应宽度"));
    addTool(Item::Full, QStringLiteral("view_fit_to_page"), QStringLiteral("适应整页"));
    addTool(Item::Single, QStringLiteral("view_render_mode_single"), QStringLiteral("单页"));
    addTool(Item::Facing, QStringLiteral("view_render_mode_facing"), QStringLiteral("双页"));
    addTool(Item::Turn, QStringLiteral("view_orientation_rotate_cw"), QStringLiteral("顺时针旋转"));
    options(QStringLiteral("readingOptions"),zh ? QStringLiteral("页码、缩放与阅读布局") : i18n("Pages, zoom and layout"));
    group = highlight;
    addTool(Item::Highlight, QStringLiteral("annotation_highlighter"), QStringLiteral("文本高亮"));
    addTool(Item::Underline, QStringLiteral("annotation_underline"), QStringLiteral("下划线"));
    addTool(Item::Wave, QStringLiteral("annotation_squiggle"), QStringLiteral("波浪线"));
    addTool(Item::Strike, QStringLiteral("annotation_strike_out"), QStringLiteral("删除线"));
    options(QStringLiteral("markupOptions"),zh ? QStringLiteral("标记属性与收藏") : i18n("Markup properties and favorites"));
    group = shapes;
    addTool(Item::Arrow, QStringLiteral("annotation_arrow"), QStringLiteral("箭头"));
    addTool(Item::Box, QStringLiteral("annotation_rectangle"), QStringLiteral("矩形"));
    addTool(Item::Line, QStringLiteral("annotation_straight_line"), QStringLiteral("直线"));
    addTool(Item::Oval, QStringLiteral("annotation_ellipse"), QStringLiteral("椭圆"));
    addTool(Item::Poly, QStringLiteral("annotation_polygon"), QStringLiteral("多边形"));
    options(QStringLiteral("shapeOptions"),zh ? QStringLiteral("形状属性与收藏") : i18n("Shape properties and favorites"));
    group = area;
    for (const auto &key : {QStringLiteral("mouse_select"),QStringLiteral("mouse_textselect"),QStringLiteral("mouse_tableselect"),QStringLiteral("mouse_magnifier")}) {
        auto *action = actions->action(key);
        if (!action) {
            continue;
        }
        auto *b = add(Item::EraseMode,key,action->toolTip());
        b->penName = zh ? (key == QLatin1String("mouse_select") ? QStringLiteral("框选") : key == QLatin1String("mouse_textselect") ? QStringLiteral("文字") : key == QLatin1String("mouse_tableselect") ? QStringLiteral("表格") : QStringLiteral("放大"))
                        : (key == QLatin1String("mouse_select") ? QStringLiteral("Box") : key == QLatin1String("mouse_textselect") ? QStringLiteral("Text") : key == QLatin1String("mouse_tableselect") ? QStringLiteral("Table") : QStringLiteral("Lens"));
        b->setProperty("selection",true);
        connect(b,&QAbstractButton::clicked,action,&QAction::trigger);
        connect(action,&QAction::changed,b,[action,b] {
            b->selected = action->isChecked();
            b->setEnabled(action->isEnabled());
            b->update();
        });
        b->selected = action->isChecked();
    }
    group = nullptr;
    for (auto *category : {highlight, shapes}) {
        connect(category, &QAbstractButton::clicked, this, [category] {
            if (category->command && !category->command->isChecked()) {
                activateAnnotation(category->command);
            }
        });
    }
    for (auto *anchor : m_groups.keys()) {
        connect(anchor, &QAbstractButton::clicked, this, [this, anchor] { togglePanel(anchor); });
    }
    for (auto *action : {undo, redo}) {
        const bool back = action == undo;
        auto *b = add(back ? Item::Undo : Item::Redo, back ? QStringLiteral("inkUndo") : QStringLiteral("inkRedo"), action->toolTip());
        connect(b, &QAbstractButton::clicked, action, &QAction::trigger);
        connect(action, &QAction::changed, b, [b, action] { b->setEnabled(action->isEnabled()); });
        b->setEnabled(action->isEnabled());
    }
    const auto navigation = [&](Item kind, const QString &key, const QString &tip) {
        auto *button = add(kind, key, tip);
        auto *action = actions->action(key);
        if (action) {
            connect(button, &QAbstractButton::clicked, action, &QAction::trigger);
            connect(action, &QAction::changed, button, [button, action] { button->setEnabled(action->isEnabled()); });
        }
        button->setEnabled(action && action->isEnabled());
        return button;
    };
    navigation(Item::Previous, QStringLiteral("go_previous"), zh ? QStringLiteral("上一页") : i18n("Previous Page"));
    m_pageNumber = navigation(Item::PageNumber, QStringLiteral("go_goto_page"), zh ? QStringLiteral("跳转到页面") : i18n("Go to Page"));
    navigation(Item::Next, QStringLiteral("go_next"), zh ? QStringLiteral("下一页") : i18n("Next Page"));
    for (const char *key : {"bookmark_add", "annotation_favorites", "edit_find", "show_leftpanel"}) {
        const QString name = QString::fromLatin1(key);
        auto *action = actions->action(name);
        if (!action) {
            continue;
        }
        auto *button = add(Item::Shortcut, name, action->iconText());
        button->command = action;
        const auto sync = [button, action] {
            button->setEnabled(action->isEnabled());
            button->setToolTip(action->iconText());
            button->setAccessibleName(button->toolTip());
            button->selected = action->isChecked();
            button->update();
        };
        connect(action, &QAction::changed, button, sync);
        connect(button, &QAbstractButton::clicked, this, [this, button, action] {
            if (action->menu()) {
                openMenu(button, QStringLiteral("favorites"));
            } else {
                action->trigger();
            }
        });
        sync();
    }
    m_defaults = m_buttons.mid(1);
    m_more = add(Item::More, QStringLiteral("inkMore"), zh ? QStringLiteral("文件、导航和设置") : i18n("File, navigation and settings"));
    connect(m_more,&QAbstractButton::clicked,this,[this] { openMenu(m_more,QStringLiteral("more")); });
    m_collapsed = toolbarConfig().readEntry("Collapsed", false);
    m_vertical = toolbarConfig().readEntry("Vertical", false);
    m_position = m_vertical ? toolbarConfig().readEntry("VerticalPosition", QPointF(1, 0.5))
                            : toolbarConfig().readEntry("Position", QPointF(0.5, 1));
    m_rotate = add(Item::Rotate, QStringLiteral("inkRotate"), QString());
    connect(m_rotate, &QAbstractButton::clicked, this, [this] {
        m_vertical = !m_vertical;
        auto config = toolbarConfig();
        config.writeEntry("Vertical", m_vertical);
        config.sync();
        m_position = m_vertical ? config.readEntry("VerticalPosition", QPointF(1, 0.5))
                                : config.readEntry("Position", QPointF(0.5, 1));
        arrange();
    });
    m_fold = add(Item::Fold, QStringLiteral("inkFold"), QString());
    connect(m_fold, &QAbstractButton::clicked, this, [this] {
        m_collapsed = !m_collapsed;
        auto config = toolbarConfig();
        config.writeEntry("Collapsed", m_collapsed);
        config.sync();
        arrange();
    });
    connect(browse, &QAction::toggled, this, &InkToolbar::refresh);
    connect(Okular::Settings::self(), &Okular::Settings::builtinAnnotationToolsChanged, this, &InkToolbar::refresh);
    for (auto *b : std::as_const(m_buttons)) {
        if (!m_groups.contains(b) && b->kind != Item::Previous && b->kind != Item::Next && b != m_pageNumber) {
            connect(b, &QAbstractButton::pressed, this, &InkToolbar::closePanel);
        }
    }
    viewport->installEventFilter(this);
    installEventFilter(this);
    loadLayout();
    arrange();
    refresh();
}

void InkToolbar::focusDevice(Device device)
{
    if (device != m_device) {
        m_device = device;
        refresh();
    }
}

InkToolbar::Tool InkToolbar::tool(Device device) const
{
    return m_tools[static_cast<int>(device)];
}

void InkToolbar::choose(Tool next)
{
    if (!m_browse->isChecked()) {
        const auto previous = m_tools;
        m_browse->trigger();
        m_tools = previous;
    }
    m_tools[static_cast<int>(m_device)] = next;
    refresh();
}

void InkToolbar::selectPen()
{
    choose(Tool::Ink);
}

bool InkToolbar::erasing() const
{
    return isVisible() && m_browse->isChecked() && tool(m_device) == Tool::Erase;
}

void InkToolbar::refresh()
{
    const auto ink = m_annotator->builtinTool(PageViewAnnotator::InkToolId).firstChildElement().firstChildElement();
    const QColor color(ink.attribute(QStringLiteral("color")));
    const double width = ink.attribute(QStringLiteral("width")).toDouble();
    QList<InkButton *> controls = m_buttons;
    for (const auto &buttons : std::as_const(m_groups)) {
        controls.append(buttons);
    }
    for (auto *b : std::as_const(controls)) {
        switch (b->kind) {
        case Item::Pen: b->selected = m_browse->isChecked() && tool(m_device) == Tool::Ink; break;
        case Item::Hand: b->selected = m_browse->isChecked() && tool(m_device) == Tool::Hand; break;
        case Item::Erase: b->selected = erasing(); break;
        case Item::EraseMode:
            if (!b->property("selection").toBool()) {
                b->selected = b->property("modeIndex").toInt() == int(m_mode);
            }
            break;
        case Item::Radius:
            b->setEnabled(m_mode != EraseMode::Area);
            b->selected = b->isEnabled() && b->lineWidth == m_radius;
            break;
        case Item::Include: b->selected = m_includeHighlights; break;
        case Item::Color: b->selected = b->color == color && qFuzzyCompare(b->lineWidth, width); break;
        case Item::Width: b->selected = b->lineWidth == width; break;
        default: continue;
        }
        b->update();
    }
    update();
}

void InkToolbar::moveWithinPage(QPoint pos)
{
    const auto room = parentWidget()->size() - size();
    move(qBound(0, pos.x(), qMax(0, room.width())), qBound(0, pos.y(), qMax(0, room.height())));
    placePanel();
}

void InkToolbar::setPageNumber(int page, int total)
{
    m_pageNumber->setText(QStringLiteral("%1/%2").arg(page).arg(total));
    m_pageNumber->setAccessibleName(m_pageNumber->toolTip() + QLatin1Char(' ') + m_pageNumber->text());
}

void InkToolbar::arrange()
{
    const int available = (m_vertical ? parentWidget()->height() : parentWidget()->width()) - 2 * padding;
    const bool zh = QLocale().language() == QLocale::Chinese;
    m_rotate->setToolTip(m_vertical ? (zh ? QStringLiteral("切换为横向") : i18n("Switch to horizontal"))
                                  : (zh ? QStringLiteral("切换为竖向") : i18n("Switch to vertical")));
    m_rotate->setAccessibleName(m_rotate->toolTip());
    m_fold->selected = m_collapsed;
    m_fold->setToolTip(m_collapsed ? (zh ? QStringLiteral("展开工具栏") : i18n("Expand toolbar")) : (zh ? QStringLiteral("收起工具栏") : i18n("Collapse toolbar")));
    m_fold->setAccessibleName(m_fold->toolTip());
    // Keep related controls together when the long axis is too short.
    QList<QList<InkButton *>> lines(1);
    for (auto *b : std::as_const(m_buttons)) {
        const bool visible = m_collapsed ? (b == m_fold || b == m_grip) : !m_hidden.contains(b);
        if (b->kind == Item::Previous || b->kind == Item::Next) {
            b->setProperty("vertical", m_vertical);
            b->update();
        }
        b->setVisible(visible);
        if (!visible) {
            continue;
        }
        lines.last().append(b);
    }
    const auto group = [](Item kind) {
        switch (kind) {
        case Item::Grip: case Item::Select: case Item::Hand: case Item::Pen: case Item::Erase: return 0;
        case Item::Color: return 1;
        case Item::Width: return 2;
        case Item::Highlight: case Item::Shapes: case Item::Notes: return 0;
        case Item::Undo: case Item::Redo: return 4;
        case Item::Previous: case Item::PageNumber: case Item::Next: return 5;
        default: return 6;
        }
    };
    const auto length = [&](const QList<InkButton *> &line, int unit) {
        int extent = 0;
        int previous = -1;
        for (auto *b : line) {
            if (!m_collapsed && previous >= 0 && group(b->kind) != previous) {
                extent += gap;
            }
            previous = group(b->kind);
            extent += b == m_grip ? gripWidth : unit;
        }
        return extent;
    };
    // Balance narrow layouts even when the user moves or unpins Undo.
    const auto visibleButtons = lines.takeFirst();
    for (int rows = 1; rows <= visibleButtons.size(); ++rows) {
        lines.clear();
        bool fits = true;
        int start = 0;
        for (int row = 0; row < rows; ++row) {
            const int end = ((row + 1) * visibleButtons.size() + rows - 1) / rows;
            lines.append(visibleButtons.mid(start, end - start));
            fits = fits && length(lines.last(), 34) <= available;
            start = end;
        }
        if (fits) {
            break;
        }
    }
    int unit = cell;
    int longest = 0;
    do {
        longest = 0;
        for (const auto &line : std::as_const(lines)) {
            longest = qMax(longest, length(line, unit));
        }
        if (longest <= available || unit <= 28) {
            break;
        }
        --unit;
    } while (true);
    m_separators.clear();
    int cross = padding;
    for (const auto &line : std::as_const(lines)) {
        int along = padding + (longest - length(line, unit)) / 2;
        int previous = -1;
        for (auto *b : line) {
            if (!m_collapsed && previous >= 0 && group(b->kind) != previous) {
                const int mid = along + gap / 2;
                m_separators.append(m_vertical ? QLine(cross + 10, mid, cross + cell - 10, mid)
                                               : QLine(mid, cross + 10, mid, cross + cell - 10));
                along += gap;
            }
            previous = group(b->kind);
            const int size = b == m_grip ? gripWidth : unit;
            b->setGeometry(m_vertical ? QRect(cross, along, cell, size) : QRect(along, cross, size, cell));
            along += size;
        }
        cross += cell;
    }
    const QSize extent(longest + 2 * padding, cross + padding);
    resize(m_vertical ? extent.transposed() : extent);
    const auto room = parentWidget()->size() - size();
    moveWithinPage({qRound(room.width() * m_position.x()), qRound(room.height() * m_position.y())});
    update();
}

bool InkToolbar::eventFilter(QObject *obj, QEvent *e)
{
    if (obj == m_panel && e->type() == QEvent::Paint) {
        paintSurface(m_panel, m_panelLines);
        return true;
    }
    if (obj == this && e->type() == QEvent::Show) {
        QTimer::singleShot(0,this,&InkToolbar::syncLegacyBars);
    }
    if (obj == this && e->type() == QEvent::Hide) {
        closePanel();
        if (m_fileBar && isHidden()) {
            m_fileBar->hide();
            m_expandFiles->hide();
        }
    }
    if (obj == parentWidget()) {
        if (e->type() == QEvent::MouseButtonPress || e->type() == QEvent::TabletPress || e->type() == QEvent::TouchBegin) {
            closePanel();
        }
        if (e->type() == QEvent::Resize) {
            if (m_expandFiles) {
                m_expandFiles->move(qMax(0, parentWidget()->width() - m_expandFiles->width() - 6), 0);
            }
            arrange();
        }
        return false;
    }
    const bool tablet = e->type() == QEvent::TabletPress || e->type() == QEvent::TabletMove || e->type() == QEvent::TabletRelease;
    const bool touch = e->type() == QEvent::TouchBegin || e->type() == QEvent::TouchUpdate || e->type() == QEvent::TouchEnd;
    const bool mouse = e->type() == QEvent::MouseButtonPress || e->type() == QEvent::MouseMove || e->type() == QEvent::MouseButtonRelease;
    if (e->type() == QEvent::TouchCancel || e->type() == QEvent::WindowDeactivate || e->type() == QEvent::Hide) {
        if (m_pressed) {
            m_pressed->setDown(false);
            m_pressed = nullptr;
        }
        return false;
    }
    if (!tablet && !touch && !mouse) {
        return false;
    }
    auto *event = static_cast<QPointerEvent *>(e);
    event->accept();
    if (event->pointCount() != 1 || (busy && busy())) {
        if (m_pressed) {
            m_pressed->setDown(false);
            m_pressed = nullptr;
        }
        return true;
    }
    const Device source = tablet ? Device::Pen : (touch ? Device::Touch : Device::Mouse);
    if (m_pressed && (obj != m_pressed || m_device != source)) {
        return true;
    }
    const auto global = event->point(0).globalPosition().toPoint();
    if (event->isBeginEvent() && obj != this && obj != m_panel && !m_pressed) {
        if (!touch && !static_cast<QSinglePointEvent *>(event)->buttons().testFlag(Qt::LeftButton)) {
            return true;
        }
        focusDevice(source);
        m_pressed = static_cast<InkButton *>(obj);
        if (m_pressed == m_grip) {
            closePanel();
        }
        m_dragOffset = global - mapToGlobal(QPoint());
        m_pressed->setDown(true);
    }
    if (!m_pressed) {
        return true;
    }
    const bool inside = m_pressed->rect().contains(m_pressed->mapFromGlobal(global));
    if (m_pressed == m_grip) {
        moveWithinPage(parentWidget()->mapFromGlobal(global) - m_dragOffset);
    } else {
        m_pressed->setDown(inside);
    }
    if (event->isEndEvent()) {
        auto *button = m_pressed;
        m_pressed = nullptr;
        button->setDown(false);
        if (button == m_grip) {
            const auto room = parentWidget()->size() - size();
            m_position = QPointF(double(x()) / qMax(1, room.width()), double(y()) / qMax(1, room.height()));
            auto config = toolbarConfig();
            config.writeEntry(m_vertical ? "VerticalPosition" : "Position", m_position);
            config.sync();
        } else if (inside) {
            button->click();
        }
    }
    return true;
}

void InkToolbar::paintEvent(QPaintEvent *)
{
    paintSurface(this, m_separators);
}

void InkToolbar::paintSurface(QWidget *surface, const QList<QLine> &lines)
{
    QPainter p(surface);
    p.setRenderHint(QPainter::Antialiasing);
    const bool dark = palette().window().color().lightness() < 128;
    const QRectF body = QRectF(surface->rect()).adjusted(6, 6, -6, -6);
    p.setPen(Qt::NoPen);
    for (int i = 5; i >= 1; --i) {
        p.setBrush(QColor(12, 23, 45, 4 + (5-i)*2));
        p.drawRoundedRect(body.adjusted(-i, 1-i, i, 1+i), 17+i, 17+i);
    }
    const QColor border = dark ? QColor(75, 82, 95) : QColor(215, 222, 232);
    p.setPen(border);
    p.setBrush(dark ? QColor(36, 41, 52) : QColor(255,255,255));
    p.drawRoundedRect(body, 17, 17);
    p.drawLines(lines);
}

void InkToolbar::loadPens()
{
    const QList<QColor> defaults{Qt::black, QColor(38,102,226), QColor(221,59,66), QColor(9,145,104), QColor(134,79,222)};
    const auto config = toolbarConfig();
    for (int i = 0; i < m_pens.size(); ++i) {
        auto *button = m_pens.at(i);
        const QString key = QStringLiteral("Pen%1").arg(i);
        button->color = config.readEntry(key + QStringLiteral("Color"), defaults.at(i));
        button->lineWidth = qBound(0.5, config.readEntry(key + QStringLiteral("Width"), 2.0), 12.0);
        button->penName = config.readEntry(key + QStringLiteral("Name"), QString::number(i + 1));
        button->setToolTip(QStringLiteral("%1  ·  %2  ·  %3").arg(button->penName, button->color.name()).arg(button->lineWidth));
        button->setAccessibleName(button->toolTip());
        button->update();
    }
}

void InkToolbar::editPens()
{
    const bool zh = QLocale().language() == QLocale::Chinese;
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("inkPreferences"));
    dialog.setWindowTitle(zh ? QStringLiteral("浮动工具栏设置") : i18n("Floating toolbar settings"));
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(22, 18, 22, 18);
    layout->setSpacing(14);
    auto *title = new QLabel(zh ? QStringLiteral("常用笔") : i18n("Favorite pens"));
    QFont font = title->font();
    font.setBold(true);
    font.setPointSizeF(font.pointSizeF() + 3);
    title->setFont(font);
    layout->addWidget(title);
    layout->addWidget(new QLabel(zh ? QStringLiteral("选中一支笔，保存后立即使用。点击底栏色块可切换常用笔。")
                                   : i18n("Select a pen to use after saving. Tap a swatch to switch pens.")));
    auto *grid = new QGridLayout;
    grid->setSpacing(10);
    layout->addLayout(grid);
    const QStringList headers = zh ? QStringList{QStringLiteral("名称"), QStringLiteral("颜色"), QStringLiteral("粗细"), QStringLiteral("预览")}
                                   : QStringList{i18n("Name"), i18n("Color"), i18n("Width"), i18n("Preview")};
    for (int i = 0; i < headers.size(); ++i) {
        grid->addWidget(new QLabel(headers.at(i)), 0, i + 1);
    }
    struct Row {
        QRadioButton *use;
        QLineEdit *name;
        KColorButton *color;
        QDoubleSpinBox *width;
    };
    QList<Row> rows;
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    auto *copy = buttons->addButton(zh ? QStringLiteral("填入当前画笔") : i18n("Use current pen"), QDialogButtonBox::ActionRole);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    for (int i = 0; i < m_pens.size(); ++i) {
        auto *pen = m_pens.at(i);
        Row r{new QRadioButton, new QLineEdit(pen->penName), new KColorButton(pen->color), new QDoubleSpinBox};
        r.name->setMaxLength(24);
        r.name->setObjectName(QStringLiteral("penName%1").arg(i));
        r.color->setObjectName(QStringLiteral("penColor%1").arg(i));
        r.width->setObjectName(QStringLiteral("penWidth%1").arg(i));
        r.width->setRange(0.5, 12.0);
        r.width->setDecimals(1);
        r.width->setSingleStep(0.1);
        r.width->setValue(pen->lineWidth);
        auto *preview = new QLabel;
        int col = 0;
        for (auto *widget : QList<QWidget *>{r.use, r.name, r.color, r.width, preview}) {
            widget->setMinimumHeight(36);
            grid->addWidget(widget, i + 1, col++);
        }
        r.use->setChecked(i == 0 || pen->selected);
        const auto render = [r, preview] {
            const qreal scale = preview->devicePixelRatioF();
            QPixmap sample(qRound(104 * scale), qRound(36 * scale));
            sample.setDevicePixelRatio(scale);
            sample.fill(Qt::white);
            QPainter painter(&sample);
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setPen(QPen(r.color->color(), r.width->value(), Qt::SolidLine, Qt::RoundCap));
            QPainterPath path;
            path.moveTo(12,23);
            path.cubicTo(42,-7,54,42,92,12);
            painter.drawPath(path);
            painter.end();
            preview->setPixmap(sample);
        };
        render();
        const auto changed = [r, render] { r.use->setChecked(true); render(); };
        connect(r.width, &QDoubleSpinBox::valueChanged, &dialog, changed);
        connect(r.color, &KColorButton::changed, &dialog, changed);
        connect(r.name, &QLineEdit::textEdited, &dialog, [r] { r.use->setChecked(true); });
        connect(copy, &QPushButton::clicked, &dialog, [this, r] {
            if (r.use->isChecked()) {
                const auto ink = m_annotator->builtinTool(PageViewAnnotator::InkToolId).firstChildElement().firstChildElement();
                r.color->setColor(QColor(ink.attribute(QStringLiteral("color"))));
                r.width->setValue(ink.attribute(QStringLiteral("width")).toDouble());
            }
        });
        rows.append(r);
    }
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    auto config = toolbarConfig();
    int active = 0;
    for (int i = 0; i < rows.size(); ++i) {
        const auto &r = rows.at(i);
        const QString key = QStringLiteral("Pen%1").arg(i);
        const QString name = r.name->text().trimmed();
        config.writeEntry(key + QStringLiteral("Name"), name.isEmpty() ? QString::number(i + 1) : name);
        config.writeEntry(key + QStringLiteral("Color"), r.color->color());
        config.writeEntry(key + QStringLiteral("Width"), r.width->value());
        if (r.use->isChecked()) {
            active = i;
        }
    }
    config.sync();
    loadPens();
    m_pens.at(active)->click();
}

void InkToolbar::closePanel()
{
    if (!m_anchor) {
        return;
    }
    m_anchor->expanded = false;
    m_anchor->update();
    m_anchor = nullptr;
    m_panel->hide();
}

void InkToolbar::togglePanel(InkButton *anchor)
{
    const bool closing = m_anchor == anchor;
    closePanel();
    if (closing || m_collapsed) {
        return;
    }
    m_anchor = anchor;
    anchor->expanded = true;
    anchor->update();
    for (auto it = m_groups.cbegin(); it != m_groups.cend(); ++it) {
        for (auto *b : it.value()) {
            b->setVisible(it.key() == anchor);
        }
    }
    placePanel();
    m_panel->show();
    m_panel->raise();
}

void InkToolbar::placePanel()
{
    if (!m_anchor) {
        return;
    }
    const auto buttons = m_groups.value(m_anchor);
    const int span = m_vertical ? parentWidget()->height() : parentWidget()->width();
    const int unit = qBound(28, (span - 2 * padding - 2 * gap) / int(buttons.size()), cell);
    const int capacity = qMax(1, (span - 2 * padding - 2 * gap) / unit);
    int offset = padding;
    int cross = padding;
    int extent = 0;
    int count = 0;
    m_panelLines.clear();
    for (auto *b : buttons) {
        if (count == capacity) {
            cross += cell;
            count = 0;
            offset = padding;
        }
        if (count && ((b->kind == Item::Width && b->lineWidth == 1) || b->kind == Item::Settings
                      || (b->kind == Item::Radius && b->lineWidth == 3) || b->kind == Item::Include || b->kind == Item::Fit || b->kind == Item::Single)) {
            const int mid = offset + gap / 2;
            m_panelLines.append(m_vertical ? QLine(cross + 10, mid, cross + cell - 10, mid)
                                           : QLine(mid, cross + 10, mid, cross + cell - 10));
            offset += gap;
        }
        b->setGeometry(m_vertical ? QRect(cross, offset, cell, unit) : QRect(offset, cross, unit, cell));
        offset += unit;
        extent = qMax(extent, offset);
        ++count;
    }
    const QSize size(extent + padding, cross + cell + padding);
    m_panel->resize(m_vertical ? size.transposed() : size);
    const auto room = parentWidget()->size() - m_panel->size();
    const QPoint center = pos() + (m_hidden.contains(m_anchor) ? m_more : m_anchor)->geometry().center();
    int px = center.x() - m_panel->width() / 2;
    int py = center.y() - m_panel->height() / 2;
    if (m_vertical) {
        px = x() >= m_panel->width() ? x() - m_panel->width() : x() + width();
    } else {
        py = y() >= m_panel->height() ? y() - m_panel->height() : y() + height();
    }
    m_panel->move(qBound(0, px, qMax(0, room.width())), qBound(0, py, qMax(0, room.height())));
    m_panel->update();
}

void InkToolbar::syncLegacyBars()
{
    if (!isVisible()) {
        return;
    }
    loadLayout();
    arrange();
    updateFileBar();
    const bool legacy = toolbarConfig().readEntry("LegacyBars",false);
    for (auto *bar : window()->findChildren<QToolBar *>()) {
        const auto name = bar->objectName();
        if (name == QLatin1String("mainToolBar") || name == QLatin1String("annotationToolBar") || name == QLatin1String("quickAnnotationToolBar")) {
            bar->setVisible(legacy);
        }
    }
}

void InkToolbar::openMenu(InkButton *button, const QString &section)
{
    const bool zh = QLocale().language() == QLocale::Chinese;
    auto *menu = new QMenu(this);
    menu->setObjectName(section + QStringLiteral("Menu"));
    menu->setAttribute(Qt::WA_DeleteOnClose);
    const auto add = [&](const char *id) {
        const auto key = QString::fromLatin1(id);
        auto *a = findAction(key);
        if (!a) {
            return;
        }
        if (a->menu()) {
            auto *entry = menu->addAction(a->icon(),a->text());
            entry->setMenu(a->menu());
            entry->setEnabled(a->isEnabled());
            entry->setObjectName(key);
        } else if (key.startsWith(QLatin1String("annotation_"))) {
            auto *entry = menu->addAction(a->icon(),a->text());
            entry->setObjectName(key);
            entry->setCheckable(a->isCheckable());
            entry->setChecked(a->isChecked());
            entry->setEnabled(a->isEnabled());
            connect(entry,&QAction::triggered,a,[a] { activateAnnotation(a); });
        } else {
            menu->addAction(a);
        }
    };
    const auto properties = [&] {
        if (!menu->isEmpty()) {
            menu->addSeparator();
        }
        for (const char *name : {"annotation_settings_width","annotation_settings_color","annotation_settings_inner_color",
                                 "annotation_settings_opacity","annotation_settings_font","annotation_settings_advanced"}) {
            add(name);
        }
        menu->addSeparator();
        add("annotation_settings_pin");
        add("annotation_constrain_ratio_angle");
        add("annotation_bookmark");
        add("annotation_favorites");
    };
    if (section == QLatin1String("more")) {
        for (auto *tool : std::as_const(m_buttons)) {
            if (!m_hidden.contains(tool)) {
                continue;
            }
            if (tool->kind == Item::Shortcut) {
                add(tool->objectName().toLatin1().constData());
                continue;
            }
            auto *entry = menu->addAction(tool->toolTip());
            entry->setObjectName(tool->objectName());
            entry->setEnabled(tool->isEnabled());
            if (tool->selected) {
                entry->setCheckable(true);
                entry->setChecked(true);
            }
            connect(entry, &QAction::triggered, tool, &QAbstractButton::click);
        }
        if (!m_hidden.isEmpty()) {
            menu->addSeparator();
        }
        auto *customize = menu->addAction(zh ? QStringLiteral("自定义工具栏…") : i18n("Customize Toolbar…"), this, &InkToolbar::editToolbar);
        customize->setObjectName(QStringLiteral("customizeInkToolbar"));
        if (!m_fileBar || !m_fileBar->isVisible()) {
            menu->addSeparator();
            for (const char *key : {"file_open","file_open_recent","file_save","file_save_as","file_print"}) {
                add(key);
            }
        }
        menu->addSeparator();
        menu->addAction(zh ? QStringLiteral("常用笔设置…") : i18n("Favorite pens…"),this,&InkToolbar::editPens);
        add("options_configure");
        auto *toggle = menu->addAction(zh ? QStringLiteral("显示经典工具栏") : i18n("Show classic toolbars"));
        toggle->setObjectName(QStringLiteral("showLegacyBars"));
        toggle->setCheckable(true);
        toggle->setChecked(toolbarConfig().readEntry("LegacyBars",false));
        connect(toggle,&QAction::triggered,this,[this](bool on) {
            auto config = toolbarConfig();
            config.writeEntry("LegacyBars",on);
            config.sync();
            syncLegacyBars();
        });
        auto *all = menu->addMenu(zh ? QStringLiteral("完整菜单") : i18n("All menus"));
        if (auto *bar = window()->findChild<QMenuBar *>()) {
            for (auto *action : bar->actions()) {
                if (action->menu()) {
                    all->addAction(action);
                }
            }
        }
        if (auto *hamburger = qobject_cast<KHamburgerMenu *>(findAction(QStringLiteral("hamburger_menu")))) {
            hamburger->addToMenu(menu);
        }
        all->menuAction()->setVisible(!all->isEmpty());
    } else if (section == QLatin1String("favorites")) {
        menu->addActions(button->command->menu()->actions());
    } else if (section == QLatin1String("readingOptions")) {
        if (pageInfo) {
            menu->addSection(pageInfo());
        }
        if (jumpToLabel) {
            auto *jump = menu->addAction(zh ? QStringLiteral("按页码标签跳转…") : i18n("Go to Page Label…"));
            jump->setObjectName(QStringLiteral("go_page_label"));
            connect(jump, &QAction::triggered, this, jumpToLabel);
        }
        for (const char *id : {"first_page","last_page","go_goto_page","go_document_back","go_document_forward","show_leftpanel","show_bottombar"}) {
            add(id);
        }
        menu->addSeparator();
        auto *custom = menu->addAction(zh ? QStringLiteral("自定义缩放…") : i18n("Custom zoom…"));
        custom->setObjectName(QStringLiteral("zoomCustom"));
        connect(custom,&QAction::triggered,this,[this] { if (customZoom) customZoom(); });
        for (const char *id : {"zoom_to","view_actual_size","view_auto_fit","view_render_mode","view_continuous","view_orientation_rotate_ccw","view_orientation_original"}) {
            add(id);
        }
    } else {
        if (section == QLatin1String("notes")) {
            for (const char *id : {"annotation_typewriter","annotation_inline_note","annotation_popup_note","annotation_stamp","add_digital_signature"}) {
                add(id);
            }
        } else if (section == QLatin1String("penOptions")) {
            add("annotation_freehand_line");
            add("options_configure_annotations");
        }
        properties();
    }
    if (m_hidden.contains(button)) {
        button = m_more;
    }
    const auto anchor = button->mapToGlobal(QPoint());
    const QSize extent = menu->sizeHint();
    QPoint at = anchor;
    if (m_vertical) {
        at.rx() += x() > parentWidget()->width()/2 ? -extent.width() : button->width();
    } else {
        at.ry() += y() > parentWidget()->height()/2 ? -extent.height() : button->height();
    }
    menu->popup(at);
}

void InkToolbar::loadLayout()
{
    auto config = toolbarConfig();
    const auto order = config.readEntry("ToolOrder", QStringList());
    const auto hidden = config.readEntry("HiddenTools", QStringList());
    QList<InkButton *> remaining = m_defaults;
    m_buttons = {m_grip};
    m_hidden.clear();
    for (const auto &id : order) {
        for (int i = 0; i < remaining.size(); ++i) {
            if (remaining.at(i)->objectName() == id) {
                m_buttons.append(remaining.takeAt(i));
                break;
            }
        }
    }
    m_buttons.append(remaining);
    for (auto *button : std::as_const(m_defaults)) {
        if (hidden.contains(button->objectName()) || (button->kind == Item::Shortcut && !order.contains(button->objectName()))) {
            m_hidden.insert(button);
        }
    }
    m_buttons << m_more << m_rotate << m_fold;
}

void InkToolbar::editToolbar()
{
    closePanel();
    const bool zh = QLocale().language() == QLocale::Chinese;
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("inkLayoutDialog"));
    dialog.setWindowTitle(zh ? QStringLiteral("自定义工具栏") : i18n("Customize Toolbar"));
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(18, 16, 18, 16);
    layout->setSpacing(10);
    auto *hint = new QLabel(zh ? QStringLiteral("勾选的工具常驻浮动栏，其余放入“更多”。拖动列表项可调整顺序。")
                               : i18n("Check tools to keep them on the floating toolbar. Other tools appear in More. Drag rows to reorder."));
    hint->setWordWrap(true);
    layout->addWidget(hint);
    auto *list = new QListWidget;
    list->setObjectName(QStringLiteral("inkToolOrder"));
    list->setDragDropMode(QAbstractItemView::InternalMove);
    list->setDefaultDropAction(Qt::MoveAction);
    list->setAlternatingRowColors(true);
    layout->addWidget(list);
    const auto populate = [&](const QList<InkButton *> &tools, bool reset) {
        list->clear();
        for (auto *tool : tools) {
            if (!m_defaults.contains(tool)) {
                continue;
            }
            QString title = tool->toolTip();
            if (tool == m_pageNumber) {
                title = zh ? QStringLiteral("页码与跳转") : i18n("Page number and jump");
            } else if (tool->kind == Item::Undo || tool->kind == Item::Redo) {
                title = tool->kind == Item::Undo ? (zh ? QStringLiteral("撤销") : i18n("Undo")) : (zh ? QStringLiteral("重做") : i18n("Redo"));
            }
            auto *item = new QListWidgetItem(title, list);
            item->setData(Qt::UserRole, tool->objectName());
            const bool checked = reset ? tool->kind != Item::Shortcut : !m_hidden.contains(tool);
            item->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
            item->setFlags(item->flags() & ~Qt::ItemIsDropEnabled);
            item->setSizeHint(QSize(0, qMax(32, list->fontMetrics().height() + 12)));
        }
        list->setCurrentRow(0);
    };
    populate(m_buttons, false);
    auto *row = new QHBoxLayout;
    for (int delta : {-1, 1}) {
        auto *move = new QPushButton(delta < 0 ? (zh ? QStringLiteral("上移") : i18n("Move up")) : (zh ? QStringLiteral("下移") : i18n("Move down")));
        move->setObjectName(delta < 0 ? QStringLiteral("moveToolUp") : QStringLiteral("moveToolDown"));
        connect(move, &QPushButton::clicked, list, [list, delta] {
            const int current = list->currentRow();
            const int next = current + delta;
            if (current >= 0 && next >= 0 && next < list->count()) {
                list->insertItem(next, list->takeItem(current));
                list->setCurrentRow(next);
            }
        });
        row->addWidget(move);
    }
    row->addStretch();
    auto *reset = new QPushButton(zh ? QStringLiteral("恢复默认") : i18n("Restore Defaults"));
    reset->setObjectName(QStringLiteral("resetInkLayout"));
    row->addWidget(reset);
    layout->addLayout(row);
    auto *showFiles = new QCheckBox(zh ? QStringLiteral("显示顶部文件栏") : i18n("Show top file toolbar"));
    showFiles->setChecked(!toolbarConfig().readEntry("FileBarCollapsed", false));
    showFiles->setEnabled(!toolbarConfig().readEntry("LegacyBars", false));
    layout->addWidget(showFiles);
    connect(reset, &QPushButton::clicked, &dialog, [&] {
        populate(m_defaults, true);
        showFiles->setChecked(true);
    });
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog.resize(440, 690);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    QStringList order, hidden;
    for (int i = 0; i < list->count(); ++i) {
        auto *item = list->item(i);
        order << item->data(Qt::UserRole).toString();
        if (item->checkState() == Qt::Unchecked) {
            hidden << order.last();
        }
    }
    auto config = toolbarConfig();
    config.writeEntry("ToolOrder", order);
    config.writeEntry("HiddenTools", hidden);
    config.writeEntry("FileBarCollapsed", !showFiles->isChecked());
    config.sync();
    syncLegacyBars();
}

QAction *InkToolbar::findAction(const QString &key) const
{
    if (auto *action = m_actions->action(key)) {
        return action;
    }
    if (auto *shell = qobject_cast<KXmlGuiWindow *>(window())) {
        if (auto *action = shell->actionCollection()->action(key)) {
            return action;
        }
    }
    return window()->findChild<QAction *>(key);
}

void InkToolbar::setFileBarCollapsed(bool collapsed)
{
    auto config = toolbarConfig();
    config.writeEntry("FileBarCollapsed", collapsed);
    config.sync();
    updateFileBar();
}

void InkToolbar::updateFileBar()
{
    if (!m_fileBar) {
        auto *pageView = parentWidget()->parentWidget();
        auto *container = pageView->parentWidget();
        auto *layout = container ? qobject_cast<QVBoxLayout *>(container->layout()) : nullptr;
        if (!layout || layout->indexOf(pageView) < 0) {
            return;
        }
        const bool zh = QLocale().language() == QLocale::Chinese;
        m_fileBar = new QWidget(container);
        m_fileBar->setObjectName(QStringLiteral("inkFileBar"));
        auto *row = new QHBoxLayout(m_fileBar);
        row->setContentsMargins(4, 1, 6, 1);
        row->setSpacing(4);
        auto *bar = new QToolBar(m_fileBar);
        bar->setObjectName(QStringLiteral("inkFileActions"));
        bar->setIconSize(QSize(20, 20));
        bar->setMovable(false);
        bar->setFloatable(false);
        bar->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        row->addWidget(bar);
        for (const char *id : {"file_open", "file_open_recent", "file_save", "file_save_as", "file_print", "", "edit_find", "show_leftpanel", "bookmark_add", "", "view_zoom_out", "view_zoom_in", "view_fit_to_width", "view_fit_to_page"}) {
            if (!*id) {
                bar->addSeparator();
            } else if (auto *action = findAction(QString::fromLatin1(id))) {
                bar->addAction(action);
                if (auto *button = qobject_cast<QToolButton *>(bar->widgetForAction(action)); button && action->menu()) {
                    button->setPopupMode(QToolButton::InstantPopup);
                }
            }
        }
        auto *view = new QToolButton;
        view->setObjectName(QStringLiteral("inkViewMenu"));
        view->setAutoRaise(true);
        view->setText(zh ? QStringLiteral("视图") : i18n("View"));
        view->setIcon(QIcon::fromTheme(QStringLiteral("view-split-left-right")));
        view->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        view->setPopupMode(QToolButton::InstantPopup);
        auto *menu = new QMenu(view);
        view->setMenu(menu);
        if (auto *layoutAction = findAction(QStringLiteral("view_render_mode")); layoutAction && layoutAction->menu()) {
            menu->addActions(layoutAction->menu()->actions());
        }
        const auto addViewActions = [&](std::initializer_list<const char *> names) {
            menu->addSeparator();
            for (const char *name : names) {
                if (auto *action = findAction(QString::fromLatin1(name))) {
                    menu->addAction(action);
                }
            }
        };
        addViewActions({"view_fit_to_width", "view_fit_to_page", "view_auto_fit", "view_actual_size"});
        menu->addAction(zh ? QStringLiteral("自定义缩放…") : i18n("Custom zoom…"), this, [this] {
            if (customZoom) {
                customZoom();
            }
        });
        addViewActions({"view_orientation_rotate_ccw", "view_orientation_rotate_cw", "view_orientation_original", "rtl_page_layout"});
        row->addWidget(view);
        auto *settings = new QToolButton;
        settings->setObjectName(QStringLiteral("inkHeaderSettings"));
        settings->setIcon(QIcon::fromTheme(QStringLiteral("configure-toolbars"), QIcon::fromTheme(QStringLiteral("configure"))));
        settings->setToolTip(zh ? QStringLiteral("自定义工具栏") : i18n("Customize Toolbar"));
        settings->setAutoRaise(true);
        row->addWidget(settings);
        connect(settings, &QToolButton::clicked, this, &InkToolbar::editToolbar);
        auto *collapse = new QToolButton;
        collapse->setObjectName(QStringLiteral("inkCollapseFiles"));
        collapse->setArrowType(Qt::UpArrow);
        collapse->setToolTip(zh ? QStringLiteral("收起文件栏") : i18n("Collapse file toolbar"));
        collapse->setAutoRaise(true);
        collapse->setFixedSize(32, 30);
        row->addWidget(collapse);
        connect(collapse, &QToolButton::clicked, this, [this] { setFileBarCollapsed(true); });
        m_expandFiles = new QToolButton(parentWidget());
        m_expandFiles->setObjectName(QStringLiteral("inkExpandFiles"));
        m_expandFiles->setArrowType(Qt::DownArrow);
        m_expandFiles->setToolTip(zh ? QStringLiteral("展开文件栏") : i18n("Expand file toolbar"));
        m_expandFiles->setFixedSize(32, 24);
        m_expandFiles->setCursor(Qt::PointingHandCursor);
        m_expandFiles->setAttribute(Qt::WA_NoMousePropagation);
        connect(m_expandFiles, &QToolButton::clicked, this, [this] { setFileBarCollapsed(false); });
        layout->insertWidget(layout->indexOf(pageView), m_fileBar);
    }
    const auto config = toolbarConfig();
    const bool legacy = config.readEntry("LegacyBars", false);
    const bool collapsed = config.readEntry("FileBarCollapsed", false);
    m_fileBar->setVisible(!legacy && !collapsed);
    m_expandFiles->setVisible(!legacy && collapsed);
    m_expandFiles->move(qMax(0, parentWidget()->width() - m_expandFiles->width() - 6), 0);
    m_expandFiles->raise();
}
