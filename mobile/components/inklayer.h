// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "documentitem.h"
#include "part/annotationtools.h"
#include <QQuickPaintedItem>
#include <memory>
#include <vector>
#include <QElapsedTimer>

class InkLayer : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(DocumentItem *document MEMBER m_document REQUIRED)
    Q_PROPERTY(int tool MEMBER m_tool NOTIFY toolChanged)
    Q_PROPERTY(QColor inkColor MEMBER m_color NOTIFY inkColorChanged)
    Q_PROPERTY(QQuickItem *overlay MEMBER m_overlay NOTIFY optionsChanged)
    Q_PROPERTY(bool fingerInk MEMBER m_fingerInk NOTIFY fingerInkChanged)
    Q_PROPERTY(bool writing READ writing NOTIFY writingChanged)
    Q_PROPERTY(qreal thickness MEMBER m_width NOTIFY optionsChanged)
    Q_PROPERTY(QString label MEMBER m_label NOTIFY optionsChanged)
    Q_PROPERTY(int eraseRadius MEMBER m_radius NOTIFY optionsChanged)
    Q_PROPERTY(bool eraseHighlights MEMBER m_eraseHighlights NOTIFY optionsChanged)
    Q_PROPERTY(int barrelTool MEMBER m_barrelTool NOTIFY optionsChanged)
    Q_PROPERTY(bool hoverProtection MEMBER m_hoverProtection NOTIFY optionsChanged)
    Q_PROPERTY(int mouseMode MEMBER m_mouseMode NOTIFY optionsChanged)
    Q_PROPERTY(int stylusMode MEMBER m_stylusMode NOTIFY optionsChanged)
    Q_PROPERTY(bool polygonPending READ polygonPending NOTIFY polygonChanged)

public:
    enum Tool { Pan, Pen, Stroke, Partial, Area, Line, Arrow, Box, Oval, Polygon, Highlight, Underline, Strike, Squiggle, Select, FreeText, Note, Stamp };
    Q_ENUM(Tool)
    InkLayer();
    bool writing() const { return m_page >= 0; }
    bool polygonPending() const { return !m_vertices.isEmpty(); }
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void finishPolygon();
    Q_INVOKABLE void clearPreview();
    Q_INVOKABLE void setPenResponse(int sensitivity, int rounding);
    Q_SIGNAL void polygonChanged();
    void paint(QPainter *painter) override;

Q_SIGNALS:
    void optionsChanged();
    void pagePressed();
    void toolChanged();
    void fingerInkChanged();
    void writingChanged();
    void inkColorChanged();

protected:
    bool event(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void mouseUngrabEvent() override;
    void touchUngrabEvent() override;

private:
    bool overPage(const QPointF &position) const;
    bool handleInput(QPointerEvent *input, const QPointF &pos);
    void finishInput();
    void updateTextureSize();
    void addMark(const Okular::Page *page);
    void commit(Okular::Annotation *annotation);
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
    QString m_label;
    int m_radius = 12;
    int m_barrelTool = Stroke;
    int m_mouseMode = 0;
    int m_stylusMode = 0;
    bool m_eraseHighlights = true;
    bool m_hoverProtection = true;
    bool m_near = false;
    bool m_blockTouch = false;
    QElapsedTimer m_lastPen;
    QPolygonF m_vertices;
    std::vector<std::unique_ptr<SmoothPathEngine>> m_pending;
    QPolygonF m_trace;
    std::unique_ptr<SmoothPathEngine> m_engine;
};
