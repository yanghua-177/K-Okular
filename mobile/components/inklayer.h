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
    Q_PROPERTY(qreal thickness MEMBER m_width)

public:
    enum Tool { Pan, Pen, Stroke, Partial, Area };
    Q_ENUM(Tool)
    InkLayer();
    void paint(QPainter *painter) override;

Q_SIGNALS:
    void toolChanged();
    void inkColorChanged();

protected:
    bool event(QEvent *event) override;
    void mouseUngrabEvent() override;
    void touchUngrabEvent() override;

private:
    void cancel();
    void erase(const Okular::Page *page);
    DocumentItem *m_document = nullptr;
    int m_tool = Pan;
    QColor m_color = Qt::black;
    qreal m_width = 2;
    int m_page = -1;
    int m_activeTool = Pan;
    QPolygonF m_trace;
    std::unique_ptr<SmoothPathEngine> m_engine;
};
