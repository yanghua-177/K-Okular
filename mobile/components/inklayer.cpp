// SPDX-License-Identifier: GPL-2.0-or-later
#include "inklayer.h"
#include "core/page.h"
#include "part/inkcut.h"
#include <QPointerEvent>

static constexpr double radius = 12;

InkLayer::InkLayer()
{
    connect(this, &InkLayer::toolChanged, this, &InkLayer::cancel);
    connect(this, &QQuickItem::visibleChanged, this, &InkLayer::cancel);
    setAcceptedMouseButtons(Qt::LeftButton);
    setAcceptTouchEvents(true);
    setKeepMouseGrab(true);
    setKeepTouchGrab(true);
}

void InkLayer::cancel()
{
    m_page = -1;
    m_engine.reset();
    m_trace.clear();
    update();
}

void InkLayer::mouseUngrabEvent()
{
    cancel();
}

void InkLayer::touchUngrabEvent()
{
    cancel();
}

bool InkLayer::event(QEvent *event)
{
    switch (event->type()) {
    case QEvent::TouchCancel:
        cancel();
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
    input->accept();
    if (input->pointCount() != 1 || !m_document || !m_document->canAnnotate() || width() <= 0 || height() <= 0) {
        cancel();
        return true;
    }
    const auto &point = input->point(0);
    const auto pos = point.position();
    const bool begin = point.state() == QEventPoint::Pressed;
    const bool end = point.state() == QEventPoint::Released;
    if (begin) {
        cancel();
        m_page = m_document->currentPage();
        m_activeTool = m_tool;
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
        modifiers.fixedInk = input->pointingDevice()->pointerType() != QPointingDevice::PointerType::Pen;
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
