/*
    SPDX-FileCopyrightText: 2012 Marco Martin <mart@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "pageitem.h"
#include "documentitem.h"

#include <QPainter>
#include <QQuickWindow>
#include <QSGSimpleTextureNode>
#include <QStyleOptionGraphicsItem>
#include <QTimer>

#include <core/bookmarkmanager.h>
#include <core/generator.h>
#include <core/page.h>

#include "gui/pagepainter.h"
#include "gui/priorities.h"
#include "settings.h"

#include <cmath>

static constexpr int REDRAW_TIMEOUT = 45;

PageItem::PageItem(QQuickItem *parent)
    : QQuickItem(parent)
    , Okular::View(QStringLiteral("PageView"))
    , m_page(nullptr)
    , m_bookmarked(false)
    , m_isThumbnail(false)
{
    setFlag(QQuickItem::ItemHasContents, true);

    m_viewPort.rePos.enabled = true;

    m_redrawTimer = new QTimer(this);
    m_redrawTimer->setInterval(REDRAW_TIMEOUT);
    m_redrawTimer->setSingleShot(true);
    connect(m_redrawTimer, &QTimer::timeout, this, &PageItem::requestPixmap);
    connect(this, &QQuickItem::visibleChanged, this, [this]() {
        if (isVisible()) {
            m_redrawTimer->start();
        } else {
            m_redrawTimer->stop();
            m_buffer = {};
            update();
        }
    });
    connect(this, &QQuickItem::windowChanged, m_redrawTimer, [this]() { m_redrawTimer->start(); });
}

PageItem::~PageItem()
{
}

void PageItem::setFlickable(QQuickItem *flickable)
{
    if (m_flickable.data() == flickable) {
        return;
    }

    // check the object can act as a flickable
    if (!flickable->property("contentX").isValid() || !flickable->property("contentY").isValid()) {
        return;
    }

    if (m_flickable) {
        disconnect(m_flickable.data(), nullptr, this, nullptr);
    }

    // check the object can act as a flickable
    if (!flickable->property("contentX").isValid() || !flickable->property("contentY").isValid()) {
        m_flickable.clear();
        return;
    }

    m_flickable = flickable;

    if (flickable) {
        // NOLINTBEGIN(clazy-old-style-connect);
        // QQuickFlickable is not exported so we need the old-style connects here
        connect(flickable, SIGNAL(contentXChanged()), this, SLOT(contentXChanged())); // clazy:exclude=old-style-connect
        connect(flickable, SIGNAL(contentYChanged()), this, SLOT(contentYChanged())); // clazy:exclude=old-style-connect
        // NOLINTEND(clazy-old-style-connect);
    }

    Q_EMIT flickableChanged();
}

QQuickItem *PageItem::flickable() const
{
    return m_flickable.data();
}

DocumentItem *PageItem::document() const
{
    return m_documentItem.data();
}

void PageItem::setDocument(DocumentItem *doc)
{
    if (doc == m_documentItem.data() || !doc) {
        return;
    }

    m_page = nullptr;
    if (m_documentItem) {
        disconnect(m_documentItem, nullptr, this, nullptr);
        disconnect(m_isThumbnail ? m_documentItem->thumbnailObserver() : m_documentItem->pageviewObserver(), nullptr, this, nullptr);
        disconnect(m_documentItem->document()->bookmarkManager(), nullptr, this, nullptr);
    }
    m_documentItem = doc;
    Observer *observer = m_isThumbnail ? m_documentItem.data()->thumbnailObserver() : m_documentItem.data()->pageviewObserver();
    connect(observer, &Observer::pageChanged, this, &PageItem::pageHasChanged);
    connect(doc->document()->bookmarkManager(), &Okular::BookmarkManager::bookmarksChanged, this, &PageItem::checkBookmarksChanged);
    setPageNumber(qMax(0, m_viewPort.pageNumber));
    Q_EMIT documentChanged();
    m_redrawTimer->start();

    connect(doc, &DocumentItem::urlChanged, this, &PageItem::refreshPage);
}

int PageItem::pageNumber() const
{
    return m_viewPort.pageNumber;
}

void PageItem::setPageNumber(int number)
{
    if ((m_page && m_viewPort.pageNumber == number) || number < 0) {
        return;
    }

    m_viewPort.pageNumber = number;
    if (!m_documentItem || !m_documentItem->isOpened()) {
        return;
    }
    refreshPage();
    Q_EMIT pageNumberChanged();
    checkBookmarksChanged();
}

void PageItem::refreshPage()
{
    // Never carry a frame across pages or documents, even at the same size.
    m_buffer = {};
    update();
    if (uint(m_viewPort.pageNumber) < m_documentItem.data()->document()->pages()) {
        m_page = m_documentItem.data()->document()->page(m_viewPort.pageNumber);
    } else {
        m_page = nullptr;
    }

    Q_EMIT implicitWidthChanged();
    Q_EMIT implicitHeightChanged();

    m_redrawTimer->start();
}

int PageItem::customImplicitWidth() const
{
    if (m_page) {
        return m_page->width();
    }
    return 0;
}

int PageItem::customImplicitHeight() const
{
    if (m_page) {
        return m_page->height();
    }
    return 0;
}

bool PageItem::isBookmarked()
{
    return m_bookmarked;
}

void PageItem::setBookmarked(bool bookmarked)
{
    if (!m_documentItem) {
        return;
    }

    if (bookmarked == m_bookmarked) {
        return;
    }

    if (bookmarked) {
        m_documentItem.data()->document()->bookmarkManager()->addBookmark(m_viewPort);
    } else {
        m_documentItem.data()->document()->bookmarkManager()->removeBookmark(m_viewPort.pageNumber);
    }
    m_bookmarked = bookmarked;
    Q_EMIT bookmarkedChanged();
}

QStringList PageItem::bookmarks() const
{
    QStringList list;
    const KBookmark::List pageMarks = m_documentItem.data()->document()->bookmarkManager()->bookmarks(m_viewPort.pageNumber);
    for (const KBookmark &bookmark : pageMarks) {
        list << bookmark.url().toString();
    }
    return list;
}

void PageItem::goToBookmark(const QString &bookmark)
{
    Okular::DocumentViewport viewPort(QUrl::fromUserInput(bookmark).fragment(QUrl::FullyDecoded));
    setPageNumber(viewPort.pageNumber);

    // Are we in a flickable?
    if (m_flickable) {
        // normalizedX is a proportion, so contentX will be the difference between document and viewport times normalizedX
        m_flickable.data()->setProperty("contentX", qMax((qreal)0, width() - m_flickable.data()->width()) * viewPort.rePos.normalizedX);

        m_flickable.data()->setProperty("contentY", qMax((qreal)0, height() - m_flickable.data()->height()) * viewPort.rePos.normalizedY);
    }
}

QPointF PageItem::bookmarkPosition(const QString &bookmark) const
{
    Okular::DocumentViewport viewPort(QUrl::fromUserInput(bookmark).fragment(QUrl::FullyDecoded));

    if (viewPort.pageNumber != m_viewPort.pageNumber) {
        return QPointF(-1, -1);
    }

    return QPointF(qMax((qreal)0, width() - m_flickable.data()->width()) * viewPort.rePos.normalizedX, qMax((qreal)0, height() - m_flickable.data()->height()) * viewPort.rePos.normalizedY);
}

void PageItem::setBookmarkAtPos(qreal x, qreal y)
{
    Okular::DocumentViewport viewPort(m_viewPort);
    viewPort.rePos.normalizedX = x;
    viewPort.rePos.normalizedY = y;

    m_documentItem.data()->document()->bookmarkManager()->addBookmark(viewPort);

    if (!m_bookmarked) {
        m_bookmarked = true;
        Q_EMIT bookmarkedChanged();
    }

    Q_EMIT bookmarksChanged();
}

void PageItem::removeBookmarkAtPos(qreal x, qreal y)
{
    Okular::DocumentViewport viewPort(m_viewPort);
    viewPort.rePos.enabled = true;
    viewPort.rePos.normalizedX = x;
    viewPort.rePos.normalizedY = y;

    m_documentItem.data()->document()->bookmarkManager()->addBookmark(viewPort);

    if (m_bookmarked && m_documentItem.data()->document()->bookmarkManager()->bookmarks(m_viewPort.pageNumber).count() == 0) {
        m_bookmarked = false;
        Q_EMIT bookmarkedChanged();
    }

    Q_EMIT bookmarksChanged();
}

void PageItem::removeBookmark(const QString &bookmark)
{
    m_documentItem.data()->document()->bookmarkManager()->removeBookmark(Okular::DocumentViewport(bookmark));
    Q_EMIT bookmarksChanged();
}

// Reimplemented
void PageItem::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size() && !newGeometry.isEmpty()) {
        // Resize the existing texture immediately, independently of PDF rendering.
        update();
        m_redrawTimer->start();
    }
}

QSGNode *PageItem::updatePaintNode(QSGNode *node, QQuickItem::UpdatePaintNodeData *)
{
    if (!window() || m_buffer.isNull()) {
        delete node;
        return nullptr;
    }
    auto *n = static_cast<QSGSimpleTextureNode *>(node);
    if (m_textureDirty || !n) {
        auto *texture = window()->createTextureFromImage(m_buffer);
        if (!texture) {
            return n;
        }
        if (!n) {
            n = new QSGSimpleTextureNode();
            n->setOwnsTexture(true);
            n->setFiltering(QSGTexture::Linear);
        }
        n->setTexture(texture);
        m_textureDirty = false;
    }
    n->setRect(boundingRect());
    return n;
}

QSize PageItem::renderSize() const
{
    if (!window() || !(width() > 0 && height() > 0) || !qIsFinite(width()) || !qIsFinite(height())) {
        return {};
    }
    // A full-page PDF image, its replacement and the GPU texture coexist.
    // Bound the raster, not the logical page or the annotation coordinates.
    const qreal scale = std::min({window()->effectiveDevicePixelRatio(), 4096.0 / qMax(width(), height()),
                                  std::sqrt(6000000.0 / (width() * height()))});
    return QSize(qMax(1, qRound(width() * scale)), qMax(1, qRound(height() * scale)));
}

void PageItem::requestPixmap()
{
    const QSize size = renderSize();
    if (!isVisible() || !m_documentItem || !m_page || size.isEmpty()) {
        return;
    }
    auto *observer = m_isThumbnail ? m_documentItem->thumbnailObserver() : m_documentItem->pageviewObserver();
    if (m_page->hasPixmap(observer, size.width(), size.height())) {
        paint();
        return;
    }
    auto *request = new Okular::PixmapRequest(observer, pageNumber(), size.width(), size.height(), 1,
                                              m_isThumbnail ? THUMBNAILS_PRIO : PAGEVIEW_PRIO, Okular::PixmapRequest::Asynchronous);
    request->setNormalizedRect(Okular::NormalizedRect(0, 0, 1, 1));
    m_documentItem->document()->requestPixmaps({request}, Okular::Document::NoOption);
}

void PageItem::paint()
{
    const QSize size = renderSize();
    if (!isVisible() || !m_documentItem || !m_page || size.isEmpty()) {
        return;
    }
    auto *observer = m_isThumbnail ? m_documentItem->thumbnailObserver() : m_documentItem->pageviewObserver();
    // PagePainter draws a white placeholder for missing pixels. Ignore partial
    // renders and late completions for an earlier zoom instead of publishing it.
    if (!m_page->hasPixmap(observer, size.width(), size.height())) {
        return;
    }
    QImage next(size, QImage::Format_ARGB32_Premultiplied);
    if (next.isNull()) {
        return;
    }
    QPainter painter(&next);
    PagePainter::paintPageOnPainter(&painter, m_page, observer,
        PagePainter::Accessibility | PagePainter::Highlights | PagePainter::Annotations,
        size.width(), size.height(), next.rect());
    painter.end();
    m_buffer.swap(next);
    m_textureDirty = true;
    m_redrawTimer->stop();
    Q_EMIT frameReady();
    update();
}

void PageItem::pageHasChanged(int page, int flags)
{
    if (page != pageNumber() || !m_page || !m_documentItem) {
        return;
    }
    if (flags & Okular::DocumentObserver::Pixmap) {
        paint();
    } else if (flags & (Okular::DocumentObserver::Annotations | Okular::DocumentObserver::Highlights)) {
        // Coalesce bursts. Poppler also queues a forced refresh for native annotations.
        if (!m_redrawTimer->isActive()) {
            m_redrawTimer->start();
        }
    }
}

void PageItem::checkBookmarksChanged()
{
    if (!m_documentItem) {
        return;
    }

    bool newBookmarked = m_documentItem.data()->document()->bookmarkManager()->isBookmarked(m_viewPort.pageNumber);
    if (m_bookmarked != newBookmarked) {
        m_bookmarked = newBookmarked;
        Q_EMIT bookmarkedChanged();
    }

    // TODO: check the page
    Q_EMIT bookmarksChanged();
}

void PageItem::contentXChanged()
{
    if (!m_flickable || !m_flickable.data()->property("contentX").isValid()) {
        return;
    }

    m_viewPort.rePos.normalizedX = m_flickable.data()->property("contentX").toReal() / (width() - m_flickable.data()->width());
}

void PageItem::contentYChanged()
{
    if (!m_flickable || !m_flickable.data()->property("contentY").isValid()) {
        return;
    }

    m_viewPort.rePos.normalizedY = m_flickable.data()->property("contentY").toReal() / (height() - m_flickable.data()->height());
}

void PageItem::setIsThumbnail(bool thumbnail)
{
    if (thumbnail == m_isThumbnail) {
        return;
    }

    m_isThumbnail = thumbnail;
}

#include "moc_pageitem.cpp"
