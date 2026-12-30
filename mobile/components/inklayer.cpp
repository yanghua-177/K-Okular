// SPDX-License-Identifier: GPL-2.0-or-later
#include "inklayer.h"
#include "core/misc.h"
#include "core/page.h"
#include "core/textpage.h"
#include "part/inkcut.h"
#include <QClipboard>
#include <QGuiApplication>
#include <QPainterPathStroker>
#include <QPointerEvent>
#include <QQuickWindow>

InkLayer::InkLayer()
{
    connect(this, &InkLayer::toolChanged, this, &InkLayer::cancel);
    connect(this, &InkLayer::fingerInkChanged, this, &InkLayer::cancel);
    connect(this, &QQuickItem::widthChanged, this, &InkLayer::cancel);
    connect(this, &QQuickItem::heightChanged, this, &InkLayer::cancel);
    connect(this, &QQuickItem::visibleChanged, this, &InkLayer::cancel);
    connect(this, &QQuickItem::widthChanged, this, &InkLayer::updateTextureSize);
    connect(this, &QQuickItem::heightChanged, this, &InkLayer::updateTextureSize);
    connect(this, &QQuickItem::windowChanged, this, &InkLayer::updateTextureSize);
    qApp->installEventFilter(this);
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton | Qt::MiddleButton);
    setAcceptTouchEvents(true);
    setKeepMouseGrab(true);
    setKeepTouchGrab(true);
}

void InkLayer::updateTextureSize()
{
    if (window() && width() > 0 && height() > 0) {
        const qreal dpr = window()->effectiveDevicePixelRatio();
        const auto scale = std::min({1.0, 4096 / (dpr * qMax(width(), height())), std::sqrt(4000000 / (width() * height())) / dpr});
        setTextureSize(QSize(qMax(1, qRound(width() * scale)), qMax(1, qRound(height() * scale))));
    }
}

void InkLayer::setPenResponse(int sensitivity, int rounding)
{
    Okular::Settings::setPenSensitivity(qBound(0, sensitivity, 200));
    Okular::Settings::setPenRoundness(qBound(0, rounding, 100));
}

void InkLayer::clearPreview()
{
    if (!m_pending.empty()) {
        m_pending.clear();
        update();
    }
}

void InkLayer::cancel()
{
    if (!m_vertices.isEmpty()) {
        m_vertices.clear();
        Q_EMIT polygonChanged();
        update();
    }
    finishInput();
}

void InkLayer::finishInput()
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
    if (writing() && !m_touchStroke) {
        cancel();
    }
}

void InkLayer::touchUngrabEvent()
{
    if (writing() && m_touchStroke) {
        cancel();
    }
}

bool InkLayer::overPage(const QPointF &position) const
{
    if (!isVisible() || !isEnabled() || !contains(mapFromScene(position))) {
        return false;
    }
    // Respect clipping and items above the page, including drawers and popups.
    for (auto *item = parentItem(); item; item = item->parentItem()) {
        const auto local = item->mapFromScene(position);
        if (item->clip() && !item->contains(local)) {
            return false;
        }
        const auto *hit = item->childAt(local.x(), local.y());
        if (hit && hit == m_overlay) {
            const auto overlayPos = hit->mapFromScene(position);
            if (hit->childAt(overlayPos.x(), overlayPos.y())) {
                return false;
            }
            continue;
        }
        if (hit && hit != this && !hit->isAncestorOf(this) && (hit->acceptedMouseButtons() != Qt::NoButton || hit->property("blocksInk").toBool())) {
            return false;
        }
    }
    return true;
}

// Quick may synthesize a plain mouse press for an unhandled tablet event.
// Capture the original pressure and buttons before that conversion.
bool InkLayer::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::TabletEnterProximity) {
        m_near = true;
    } else if (event->type() == QEvent::TabletLeaveProximity) {
        m_near = false;
        m_lastPen.start();
    }
    if (!window() || watched != window()) {
        return false;
    }
    if (event->type() == QEvent::WindowDeactivate) {
        cancel();
        m_near = m_blockTouch = false;
    }
    if (event->type() == QEvent::TouchBegin) {
        auto *touch = static_cast<QTouchEvent *>(event);
        m_blockTouch = touch->pointCount() && overPage(touch->point(0).position())
            && ((writing() && !m_touchStroke) || (m_hoverProtection && (m_near || (m_lastPen.isValid() && m_lastPen.elapsed() < 180))));
    }
    if (m_blockTouch && (event->type() == QEvent::TouchBegin || event->type() == QEvent::TouchUpdate
                        || event->type() == QEvent::TouchEnd || event->type() == QEvent::TouchCancel)) {
        m_blockTouch = event->type() == QEvent::TouchBegin || event->type() == QEvent::TouchUpdate;
        event->accept();
        return true;
    }
    if (event->type() != QEvent::TabletPress && event->type() != QEvent::TabletMove && event->type() != QEvent::TabletRelease) {
        return false;
    }
    auto *tablet = static_cast<QTabletEvent *>(event);
    const auto pos = mapFromScene(tablet->position());
    if (event->type() == QEvent::TabletPress) {
        if (!overPage(tablet->position())) {
            return false;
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
    const auto *single = dynamic_cast<QSinglePointEvent *>(input);
    const bool erasing = pointer == QPointingDevice::PointerType::Eraser || (single && (single->buttons() & (Qt::RightButton | Qt::MiddleButton)));
    const int mode = stylus ? m_stylusMode : finger ? 0 : m_mouseMode;
    if (!writing() && !erasing && (mode == 1 || (mode == 0 && !stylus && (m_tool == Pan || (finger && !m_fingerInk))))) {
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
    if (stylus) {
        m_lastPen.start();
    }
    if (begin) {
        finishInput();
        Q_EMIT pagePressed();
        m_page = m_document->currentPage();
        m_device = device;
        m_touchStroke = touch;
        m_activeTool = mode == 2 ? Pen : mode == 3 ? Stroke : m_tool == Pan ? Pen : m_tool;
        if (erasing) {
            m_activeTool = m_barrelTool;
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
        if (dirty.isValid()) {
            update(dirty);
        }
        if (end) {
            for (auto *annotation : m_engine->end()) {
                commit(annotation);
            }
            // Keep the just-finished stroke visible until the page catches up.
            if (m_pending.size() >= 32) {
                m_pending.erase(m_pending.begin());
            }
            m_pending.push_back(std::move(m_engine));
        }
    } else {
        const QPointF tip(qBound(0., pos.x(), width()), qBound(0., pos.y(), height()));
        const auto prev = m_trace.isEmpty() ? tip : m_trace.last();
        if (m_activeTool == Stroke || m_activeTool == Partial) {
            m_trace.append(tip);
            const int pad = m_radius + 3;
            update(QRectF(prev, tip).normalized().adjusted(-pad, -pad, pad, pad).toAlignedRect());
        } else {
            if (m_trace.size() == 2) {
                m_trace.removeLast();
            }
            m_trace.append(tip);
            update();
        }
        if (end) {
            if (m_activeTool <= Area) {
                erase(page);
            } else if (m_activeTool == Polygon) {
                if (m_vertices.size() >= 3 && QLineF(tip, m_vertices.first()).length() < 16) {
                    finishPolygon();
                } else {
                    m_vertices.append(tip);
                    Q_EMIT polygonChanged();
                }
            } else {
                addMark(page);
            }
        }
    }
    if (end) {
        finishInput();
    }
    return true;
}

void InkLayer::commit(Okular::Annotation *annotation)
{
    annotation->setCreationDate(QDateTime::currentDateTime());
    annotation->setModificationDate(annotation->creationDate());
    m_document->document()->addPageAnnotation(m_document->currentPage(), annotation);
}

void InkLayer::finishPolygon()
{
    if (m_vertices.size() >= 3 && m_document && m_document->canAnnotate()) {
        addMark(m_document->document()->page(m_document->currentPage()));
        cancel();
    }
}

void InkLayer::addMark(const Okular::Page *page)
{
    using namespace Okular;
    const auto &points = m_activeTool == Polygon ? m_vertices : m_trace;
    if (points.size() < 2 || width() <= 0 || height() <= 0) {
        return;
    }
    const auto norm = [this](QPointF p) { return NormalizedPoint(p.x() / width(), p.y() / height()); };
    const auto a = norm(points.first()), b = norm(points.last());
    QRectF bounds = points.boundingRect();
    if (m_activeTool >= FreeText) {
        if (m_label.trimmed().isEmpty()) {
            Q_EMIT m_document->notice(tr("请先在更多中设置文字或图章"), 2000);
            return;
        }
        const double scale = width() / page->width();
        if (m_activeTool == Note || qMin(bounds.width(), bounds.height()) < 4) {
            const QSizeF size = m_activeTool == Note ? QSizeF(22, 22) :
                m_activeTool == Stamp ? QSizeF(120, 38) : QSizeF(175, 55);
            bounds = QRectF(points.first(), size * scale);
            if (bounds.right() > width()) bounds.moveRight(width());
            if (bounds.bottom() > height()) bounds.moveBottom(height());
            bounds = bounds.intersected(boundingRect());
        }
        Annotation *annotation = nullptr;
        if (m_activeTool == Stamp) {
            auto *stamp = new StampAnnotation;
            stamp->setStampIconName(m_label);
            annotation = stamp;
        } else {
            auto *text = new TextAnnotation;
            text->setTextType(m_activeTool == Note ? TextAnnotation::Linked : TextAnnotation::InPlace);
            text->setContents(m_label);
            if (m_activeTool == Note) {
                text->setTextIcon(QStringLiteral("Note"));
                text->style().setColor(QColor(255, 220, 75));
            } else {
                text->setInplaceIntent(TextAnnotation::TypeWriter);
                text->setTextColor(m_color);
                text->style().setWidth(0);
                QFont font;
                font.setPointSizeF(12);
                text->setTextFont(font);
            }
            annotation = text;
        }
        annotation->setBoundingRectangle(NormalizedRect(bounds.toAlignedRect(), width(), height()));
        commit(annotation);
        return;
    }
    if (qMax(bounds.width(), bounds.height()) < 2) {
        return;
    }
    Annotation *mark = nullptr;
    if (m_activeTool >= Highlight) {
        if (!page->hasTextPage()) {
            m_document->document()->requestTextPage(page->number());
        }
        auto selection = page->textArea(TextSelection(a, b));
        if (m_activeTool == Select) {
            if (selection && !selection->isEmpty() && m_document->document()->isAllowed(AllowCopy)) {
                QGuiApplication::clipboard()->setText(page->text(selection.get()));
                Q_EMIT m_document->notice(tr("已复制选中文字"), 1800);
            } else {
                Q_EMIT m_document->notice(tr("无法复制所选区域的文字"), 1800);
            }
            return;
        }
        auto *ha = new HighlightAnnotation;
        ha->setHighlightType(m_activeTool == Underline ? HighlightAnnotation::Underline :
                             m_activeTool == Strike ? HighlightAnnotation::StrikeOut :
                             m_activeTool == Squiggle ? HighlightAnnotation::Squiggly : HighlightAnnotation::Highlight);
        const auto append = [ha](const NormalizedRect &r) {
            HighlightAnnotation::Quad q;
            q.setCapStart(false);
            q.setCapEnd(false);
            q.setFeather(1);
            q.setPoint(NormalizedPoint(r.left, r.bottom), 0);
            q.setPoint(NormalizedPoint(r.right, r.bottom), 1);
            q.setPoint(NormalizedPoint(r.right, r.top), 2);
            q.setPoint(NormalizedPoint(r.left, r.top), 3);
            ha->highlightQuads().append(q);
        };
        if (selection && !selection->isEmpty()) {
            NormalizedRect box = selection->first();
            for (const auto &r : std::as_const(*selection)) {
                append(r);
                box |= r;
            }
            ha->setBoundingRectangle(box);
        } else {
            // Scanned pages have no text runs. Use the dragged band.
            bounds.adjust(0, -4, 0, 4);
            bounds = bounds.intersected(boundingRect());
            const NormalizedRect box(bounds.toAlignedRect(), width(), height());
            append(box);
            ha->setBoundingRectangle(box);
        }
        mark = ha;
    } else {
        if (m_activeTool == Box || m_activeTool == Oval) {
            if (qMin(bounds.width(), bounds.height()) < 2) {
                return;
            }
            auto *geom = new GeomAnnotation;
            geom->setGeometricalType(m_activeTool == Oval ? GeomAnnotation::InscribedCircle : GeomAnnotation::InscribedSquare);
            mark = geom;
        } else {
            auto *line = new LineAnnotation;
            QList<NormalizedPoint> vertices;
            for (const auto &pt : points) {
                vertices.append(norm(pt));
            }
            line->setLinePoints(vertices);
            line->setLineClosed(m_activeTool == Polygon);
            if (m_activeTool == Arrow) {
                line->setLineEndStyle(LineAnnotation::ClosedArrow);
            }
            const double pad = qMax(2., m_width * width() / page->width() * (m_activeTool == Arrow ? 6 : 1));
            bounds = bounds.adjusted(-pad, -pad, pad, pad).intersected(boundingRect());
            mark = line;
        }
        mark->setBoundingRectangle(NormalizedRect(bounds.toAlignedRect(), width(), height()));
    }
    mark->style().setColor(m_color);
    mark->style().setWidth(m_width);
    commit(mark);
}

void InkLayer::erase(const Okular::Page *page)
{
    auto *doc = m_document->document();
    const auto geometry = boundingRect().toRect();
    QList<Okular::Annotation *> removed, pieces;
    const QRectF box = QRectF(m_trace.first(), m_trace.last()).normalized();
    if (m_activeTool == Area && (box.width() < 3 || box.height() < 3)) {
        return;
    }
    QPainterPath sweep;
    if (m_activeTool == Area) {
        sweep.addRect(box);
    } else {
        QPainterPath axis;
        axis.addPolygon(m_trace);
        QPainterPathStroker pen;
        pen.setWidth(2 * m_radius);
        pen.setCapStyle(Qt::RoundCap);
        pen.setJoinStyle(Qt::RoundJoin);
        sweep = pen.createStroke(axis);
        if (sweep.isEmpty()) {
            sweep.addEllipse(m_trace.first(), m_radius, m_radius);
        }
    }
    for (auto *annotation : page->annotations()) {
        if ((annotation->flags() & Okular::Annotation::Hidden) || !doc->canRemovePageAnnotation(annotation)) {
            continue;
        }
        if (annotation->subType() == Okular::Annotation::AGeom || annotation->subType() == Okular::Annotation::ALine) {
            const auto stroke = qMax(1., annotation->style().width() * width() / page->width());
            bool filled = false;
            const auto outline = InkCut::shapeOutline(annotation, geometry, stroke, filled);
            QPainterPathStroker pen;
            pen.setWidth(stroke);
            if (sweep.intersects(pen.createStroke(outline)) || (filled && sweep.intersects(outline))) {
                removed.append(annotation);
            }
            continue;
        }
        if (auto *ha = dynamic_cast<Okular::HighlightAnnotation *>(annotation)) {
            if (m_eraseHighlights) {
                for (const auto &quad : std::as_const(*ha).highlightQuads()) {
                    QPainterPath run;
                    run.moveTo(InkCut::pixel(quad.transformedPoint(0), geometry));
                    for (int i = 1; i < 4; ++i) {
                        run.lineTo(InkCut::pixel(quad.transformedPoint(i), geometry));
                    }
                    run.closeSubpath();
                    if (sweep.intersects(run)) {
                        removed.append(ha);
                        break;
                    }
                }
            }
            continue;
        }
        if (annotation->subType() == Okular::Annotation::AText || annotation->subType() == Okular::Annotation::AStamp) {
            if (m_activeTool == Area && box.contains(annotation->transformedBoundingRectangle().geometry(geometry.width(), geometry.height()))) {
                removed.append(annotation);
            }
            continue;
        }
        auto *ink = dynamic_cast<Okular::InkAnnotation *>(annotation);
        if (!ink) {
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
        if (InkCut::clip(ink, geometry, m_trace, m_radius, paths)) {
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
    painter->save();
    for (const auto &stroke : m_pending) {
        stroke->paint(painter, width(), height(), boundingRect().toRect());
    }
    painter->restore();
    if (m_engine) {
        m_engine->paint(painter, width(), height(), boundingRect().toRect());
        return;
    }
    painter->setPen(QPen(m_color, qMax(1., m_width), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    if (!m_vertices.isEmpty()) {
        painter->drawPolyline(m_vertices);
        painter->drawEllipse(m_vertices.first(), 5, 5);
    }
    if (m_trace.isEmpty()) {
        return;
    }
    const QPointF start = m_trace.first(), tip = m_trace.last();
    const QRectF box = QRectF(start, tip).normalized();
    if (m_activeTool == Box) {
        painter->drawRect(box);
    } else if (m_activeTool == Oval) {
        painter->drawEllipse(box);
    } else if (m_activeTool == Polygon) {
        if (!m_vertices.isEmpty()) {
            painter->drawLine(m_vertices.last(), tip);
        }
    } else if (m_activeTool == Arrow || m_activeTool == Line) {
        painter->drawLine(start, tip);
        QLineF axis(tip, start);
        if (m_activeTool == Arrow && axis.length() > 0) {
            axis.setLength(qMin(axis.length(), qMax(10., m_width * 6)));
            axis.setAngle(axis.angle() + 25);
            painter->drawLine(axis);
            axis.setAngle(axis.angle() - 50);
            painter->drawLine(axis);
        }
    } else if (m_activeTool >= Highlight) {
        QColor color = m_color;
        color.setAlpha(90);
        painter->fillRect(box.adjusted(0, -4, 0, 4), color);
    } else {
        if (m_activeTool != Area) {
            painter->setPen(QPen(QColor(34, 117, 199, 65), 2 * m_radius, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            painter->drawPolyline(m_trace);
        }
        painter->setPen(QPen(QColor(34, 117, 199), 1));
        painter->setBrush(QColor(34, 117, 199, 45));
        if (m_activeTool == Area) {
            painter->drawRect(box);
        } else {
            painter->drawEllipse(tip, m_radius, m_radius);
        }
    }
}
