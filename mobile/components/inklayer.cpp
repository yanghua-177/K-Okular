// SPDX-License-Identifier: GPL-2.0-or-later
#include "inklayer.h"
#include "core/page.h"
#include "part/inkcut.h"
#include <QPointerEvent>
#include <QQuickWindow>

static constexpr double radius = 12;

InkLayer::InkLayer()
{
    connect(this, &InkLayer::toolChanged, this, &InkLayer::cancel);
    connect(this, &InkLayer::fingerInkChanged, this, &InkLayer::cancel);
    connect(this, &QQuickItem::widthChanged, this, &InkLayer::cancel);
    connect(this, &QQuickItem::heightChanged, this, &InkLayer::cancel);
    connect(this, &QQuickItem::visibleChanged, this, &InkLayer::cancel);
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton | Qt::MiddleButton);
    setAcceptTouchEvents(true);
    setKeepMouseGrab(true);
    setKeepTouchGrab(true);
}

void InkLayer::cancel()
{
    if (!writing()) {
        return;
    }
    m_device = nullptr;
    m_page = -1;
    Q_EMIT writingChanged();
    m_engine.reset();
    m_trace.clear();
    update();
}

void InkLayer::mouseUngrabEvent()
{
    if (!m_touchStroke) {
        cancel();
    }
}

void InkLayer::touchUngrabEvent()
{
    if (m_touchStroke) {
        cancel();
    }
}

void InkLayer::itemChange(ItemChange change, const ItemChangeData &data)
{
    if (change == ItemSceneChange) {
        if (window()) {
            window()->removeEventFilter(this);
        }
        if (data.window) {
            data.window->installEventFilter(this);
        }
    }
    QQuickPaintedItem::itemChange(change, data);
}

// Quick may synthesize a plain mouse press for an unhandled tablet event.
// Capture the original pressure and buttons before that conversion.
bool InkLayer::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != window()) {
        return false;
    }
    if (event->type() == QEvent::WindowDeactivate) {
        cancel();
    }
    if (event->type() != QEvent::TabletPress && event->type() != QEvent::TabletMove && event->type() != QEvent::TabletRelease) {
        return false;
    }
    auto *tablet = static_cast<QTabletEvent *>(event);
    const auto pos = mapFromScene(tablet->position());
    if (event->type() == QEvent::TabletPress) {
        if (!isVisible() || !isEnabled() || !contains(pos)) {
            return false;
        }
        // Respect clipping and items above the page, including drawers and popups.
        for (auto *item = parentItem(); item; item = item->parentItem()) {
            const auto local = item->mapFromScene(tablet->position());
            if (item->clip() && !item->contains(local)) {
                return false;
            }
            const auto *hit = item->childAt(local.x(), local.y());
            if (hit && hit == m_overlay) {
                const auto overlayPos = hit->mapFromScene(tablet->position());
                if (hit->childAt(overlayPos.x(), overlayPos.y())) {
                    return false;
                }
                continue;
            }
            if (hit && hit != this && !hit->isAncestorOf(this) && hit->acceptedMouseButtons() != Qt::NoButton) {
                return false;
            }
        }
    } else if (m_device != tablet->pointingDevice()) {
        return false;
    }
    return handleInput(tablet, pos);
}

bool InkLayer::event(QEvent *event)
{
    switch (event->type()) {
    case QEvent::TouchCancel:
        touchUngrabEvent();
        return true;
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd:
    case QEvent::TabletPress:
    case QEvent::TabletMove:
    case QEvent::TabletRelease:
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonDblClick:
    case QEvent::MouseMove:
    case QEvent::MouseButtonRelease:
        break;
    default:
        return QQuickPaintedItem::event(event);
    }

    auto *input = static_cast<QPointerEvent *>(event);
    return handleInput(input, input->pointCount() ? input->point(0).position() : QPointF());
}

bool InkLayer::handleInput(QPointerEvent *input, const QPointF &pos)
{
    const auto *device = input->pointingDevice();
    const auto pointer = device->pointerType();
    const bool stylus = pointer == QPointingDevice::PointerType::Pen || pointer == QPointingDevice::PointerType::Eraser;
    const bool touch = dynamic_cast<QTouchEvent *>(input) != nullptr;
    const auto *mouse = dynamic_cast<QMouseEvent *>(input);
    // Qt Quick can also deliver a touch as a synthesized mouse press.
    const bool finger = touch || pointer == QPointingDevice::PointerType::Finger || (mouse && mouse->source() != Qt::MouseEventNotSynthesized && !stylus);
    if (stylus && m_touchStroke && input->type() == QEvent::TabletPress) {
        cancel();
    }
    if (writing() && device != m_device) {
        // A palm must neither finish the pen stroke nor move the page underneath it.
        input->accept();
        return true;
    }
    if (!stylus && (m_tool == Pan || (finger && !m_fingerInk))) {
        input->ignore();
        return false;
    }
    input->accept();
    if (input->pointCount() != 1 || !m_document || !m_document->canAnnotate() || width() <= 0 || height() <= 0) {
        cancel();
        return true;
    }
    const auto &point = input->point(0);
    const bool begin = point.state() == QEventPoint::Pressed;
    const bool end = point.state() == QEventPoint::Released;
    if (begin) {
        cancel();
        m_page = m_document->currentPage();
        m_device = device;
        m_touchStroke = touch;
        m_activeTool = m_tool == Pan ? Pen : m_tool;
        const auto *single = dynamic_cast<QSinglePointEvent *>(input);
        if (pointer == QPointingDevice::PointerType::Eraser || (single && (single->buttons() & (Qt::RightButton | Qt::MiddleButton)))) {
            m_activeTool = Stroke;
        }
        Q_EMIT writingChanged();
        if (m_activeTool == Pen) {
            QDomDocument xml;
            auto engine = xml.createElement(QStringLiteral("engine"));
            engine.setAttribute(QStringLiteral("color"), m_color.name());
            auto annotation = xml.createElement(QStringLiteral("annotation"));
            annotation.setAttribute(QStringLiteral("type"), QStringLiteral("Ink"));
            annotation.setAttribute(QStringLiteral("width"), m_width);
            engine.appendChild(annotation);
            m_engine = std::make_unique<SmoothPathEngine>(engine);
        }
    }
    if (m_page < 0 || m_document->currentPage() != m_page) {
        cancel();
        return true;
    }
    auto *doc = m_document->document();
    const auto *page = doc->page(m_page);
    if (m_engine) {
        AnnotatorEngine::Modifiers modifiers;
        modifiers.fixedInk = !stylus;
        modifiers.pressure = modifiers.fixedInk ? 1 : qBound(0., point.pressure(), 1.);
        auto type = begin ? AnnotatorEngine::Press : end ? AnnotatorEngine::Release : AnnotatorEngine::Move;
        const auto dirty = m_engine->event(type, AnnotatorEngine::Left, modifiers,
                                          qBound(0., pos.x() / width(), 1.), qBound(0., pos.y() / height(), 1.), width(), height(), page);
        update(dirty);
        if (end) {
            for (auto *annotation : m_engine->end()) {
                annotation->setCreationDate(QDateTime::currentDateTime());
                annotation->setModificationDate(annotation->creationDate());
                doc->addPageAnnotation(m_page, annotation);
            }
        }
    } else {
        m_trace.append(pos);
        update();
        if (end) {
            erase(page);
        }
    }
    if (end) {
        cancel();
    }
    return true;
}

void InkLayer::erase(const Okular::Page *page)
{
    auto *doc = m_document->document();
    const auto geometry = boundingRect().toRect();
    QList<Okular::Annotation *> removed, pieces;
    for (auto *annotation : page->annotations()) {
        auto *ink = dynamic_cast<Okular::InkAnnotation *>(annotation);
        if (!ink || !doc->canRemovePageAnnotation(ink)) {
            continue;
        }
        if (m_activeTool == Area) {
            if (InkCut::touches(ink, geometry, QRectF(m_trace.first(), m_trace.last()).normalized())) {
                removed.append(ink);
            }
            continue;
        }
        InkCut::Paths paths;
        if (m_activeTool == Partial && !doc->canModifyPageAnnotation(ink)) {
            continue;
        }
        if (InkCut::clip(ink, geometry, m_trace, radius, paths)) {
            removed.append(ink);
            if (m_activeTool == Partial && !paths.isEmpty()) {
                pieces.append(InkCut::remainder(ink, paths, page->width(), page->height()));
            }
        }
    }
    if (!removed.isEmpty()) {
        doc->replacePageInk(m_page, removed, pieces);
    }
}

void InkLayer::paint(QPainter *painter)
{
    painter->setRenderHint(QPainter::Antialiasing);
    if (m_engine) {
        m_engine->paint(painter, width(), height(), boundingRect().toRect());
    } else if (!m_trace.isEmpty()) {
        painter->setPen(QPen(QColor(34, 117, 199), 1));
        painter->setBrush(QColor(34, 117, 199, 45));
        if (m_activeTool == Area) {
            painter->drawRect(QRectF(m_trace.first(), m_trace.last()).normalized());
        } else {
            painter->drawEllipse(m_trace.last(), radius, radius);
        }
    }
}
