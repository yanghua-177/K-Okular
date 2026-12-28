// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "documentitem.h"
#include "part/annotationtools.h"
#include <QQuickPaintedItem>
#include <memory>

class InkLayer : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(DocumentItem *document MEMBER m_document REQUIRED)
    Q_PROPERTY(int tool MEMBER m_tool NOTIFY toolChanged)
    Q_PROPERTY(QColor inkColor MEMBER m_color NOTIFY inkColorChanged)
    Q_PROPERTY(QQuickItem *overlay MEMBER m_overlay)
    Q_PROPERTY(bool fingerInk MEMBER m_fingerInk NOTIFY fingerInkChanged)
    Q_PROPERTY(bool writing READ writing NOTIFY writingChanged)
    Q_PROPERTY(qreal thickness MEMBER m_width)

public:
    enum Tool { Pan, Pen, Stroke, Partial, Area };
    Q_ENUM(Tool)
    InkLayer();
    bool writing() const { return m_page >= 0; }
    Q_INVOKABLE void cancel();
    void paint(QPainter *painter) override;

Q_SIGNALS:
    void toolChanged();
    void fingerInkChanged();
    void writingChanged();
    void inkColorChanged();

protected:
    bool event(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void itemChange(ItemChange change, const ItemChangeData &data) override;
    void mouseUngrabEvent() override;
    void touchUngrabEvent() override;

private:
    bool handleInput(QPointerEvent *input, const QPointF &pos);
    void erase(const Okular::Page *page);
    QQuickItem *m_overlay = nullptr;
    bool m_fingerInk = true;
    bool m_touchStroke = false;
    const QPointingDevice *m_device = nullptr;
    DocumentItem *m_document = nullptr;
    int m_tool = Pan;
    QColor m_color = Qt::black;
    qreal m_width = 2;
    int m_page = -1;
    int m_activeTool = Pan;
    QPolygonF m_trace;
    std::unique_ptr<SmoothPathEngine> m_engine;
};
