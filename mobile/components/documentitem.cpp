/*
    SPDX-FileCopyrightText: 2012 Marco Martin <mart@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "documentitem.h"

#include <QMimeDatabase>
#include <QTemporaryFile>
#include <QSaveFile>
#include <QDir>
#include <QQmlEngine>

#ifdef Q_OS_ANDROID
#include <QCoreApplication>
#include <QJniObject>
#endif

#include <core/annotations.h>
#include <core/bookmarkmanager.h>
#include <core/document_p.h>
#include <core/page.h>

#include "gui/signatureguiutils.h"

DocumentItem::DocumentItem(QObject *parent)
    : QObject(parent)
    , m_thumbnailObserver(nullptr)
    , m_pageviewObserver(nullptr)
    , m_searchInProgress(false)
{
    qmlRegisterUncreatableType<TOCModel>("org.kde.okular.private", 1, 0, "TOCModel", QStringLiteral("Do not create objects of this type."));
    qmlRegisterUncreatableType<SignatureModel>("org.kde.okular.private", 1, 0, "SignatureModel", QStringLiteral("Do not create objects of this type."));
    Okular::Settings::instance(QStringLiteral("okularproviderrc"));
    m_document = new Okular::Document(nullptr);
    connect(m_document, &Okular::Document::canUndoChanged, this, &DocumentItem::historyChanged);
    connect(m_document, &Okular::Document::canRedoChanged, this, &DocumentItem::historyChanged);
    connect(m_document, &Okular::Document::undoHistoryCleanChanged, this, &DocumentItem::historyChanged);
    m_tocModel = new TOCModel(m_document, this);
    m_signaturesModel = new SignatureModel(m_document, this);

    connect(m_document, &Okular::Document::searchFinished, this, &DocumentItem::searchFinished);
    connect(m_document->bookmarkManager(), &Okular::BookmarkManager::bookmarksChanged, this, &DocumentItem::bookmarkedPagesChanged);
    connect(m_document->bookmarkManager(), &Okular::BookmarkManager::bookmarksChanged, this, &DocumentItem::bookmarksChanged);
    connect(m_document, &Okular::Document::error, this, &DocumentItem::error);
    connect(m_document, &Okular::Document::warning, this, &DocumentItem::warning);
    connect(m_document, &Okular::Document::notice, this, &DocumentItem::notice);
}

DocumentItem::~DocumentItem()
{
    delete m_signaturesModel;
    delete m_document;
}

bool DocumentItem::canAnnotate() const
{
    return isOpened() && m_document->isAllowed(Okular::AllowNotes)
        && m_document->canSaveChanges(Okular::Document::SaveAnnotationsCapability);
}

QStringList DocumentItem::pageNotes() const
{
    QStringList notes;
    if (isOpened() && currentPage() >= 0 && currentPage() < pageCount()) {
        for (const auto *ann : m_document->page(currentPage())->annotations()) {
            if (ann->subType() == Okular::Annotation::AText && !(ann->flags() & Okular::Annotation::Hidden)) {
                notes.append(ann->contents());
            }
        }
    }
    return notes;
}

bool DocumentItem::saveCopy(const QUrl &destination)
{
    if (!canAnnotate() || destination.isEmpty() || destination == m_source) {
        Q_EMIT error(tr("请选择新的 PDF 文件"), 4000);
        return false;
    }
    QTemporaryFile scratch(QDir::tempPath() + QStringLiteral("/kokular-XXXXXX.pdf"));
    if (!scratch.open()) {
        Q_EMIT error(scratch.errorString(), 4000);
        return false;
    }
    scratch.close();
    QString message;
    if (!m_document->saveChanges(scratch.fileName(), &message)) {
        Q_EMIT error(message, 4000);
        return false;
    }
    QFile input(scratch.fileName());
    QSaveFile local(destination.toLocalFile());
    QFile content(destination.toString(QUrl::FullyEncoded));
    QFileDevice *out = destination.isLocalFile() ? static_cast<QFileDevice *>(&local) : &content;
    if (!input.open(QIODevice::ReadOnly) || !out->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        Q_EMIT error(tr("无法写入 PDF，请选择其他位置"), 4000);
        return false;
    }
    while (!input.atEnd()) {
        const auto bytes = input.read(256 * 1024);
        if (bytes.isEmpty() || out->write(bytes) != bytes.size()) {
            Q_EMIT error(tr("保存未完成，请重试"), 4000);
            return false;
        }
    }
    if (destination.isLocalFile() ? !local.commit() : !content.flush()) {
        Q_EMIT error(out->errorString(), 4000);
        return false;
    }
    m_document->setHistoryClean(true);
    Q_EMIT notice(tr("已保存 PDF 副本"), 3000);
    return true;
}

void DocumentItem::setUrl(const QUrl &url)
{
    openUrl(url, {});
}

void DocumentItem::openUrl(const QUrl &url, const QString &password)
{
    m_source = url;
    m_document->closeDocument();
    QMimeDatabase db;

    QUrl realUrl = url; // NOLINT(performance-unnecessary-copy-initialization) because of the ifdef below this can't be const &

#ifdef Q_OS_ANDROID
    realUrl = /* cppcheck-suppress redundantInitialization */
        QUrl(QJniObject(QNativeInterface::QAndroidApplication::context()).callObjectMethod("contentUrlToFd", "(Ljava/lang/String;)Ljava/lang/String;", QJniObject::fromString(url.toString(QUrl::FullyEncoded)).object<jstring>()).toString());
#endif

    const QString path = realUrl.isLocalFile() ? realUrl.toLocalFile() : QStringLiteral("-");

    const auto res = realUrl.isEmpty() ? Okular::Document::OpenError : m_document->openDocument(path, realUrl, db.mimeTypeForUrl(realUrl), password);
    if (res == Okular::Document::OpenError && !url.isEmpty()) {
        Q_EMIT error(tr("无法打开文件，请重新选择 PDF"), 4000);
    }

    m_tocModel->clear();
    m_tocModel->fill(m_document->documentSynopsis());
    m_tocModel->setCurrentViewport(m_document->viewport());

    m_matchingPages.clear();
    for (uint i = 0; i < m_document->pages(); ++i) {
        m_matchingPages << (int)i;
    }
    m_needsPassword = res == Okular::Document::OpenNeedsPassword;
    Q_EMIT matchingPagesChanged();
    Q_EMIT urlChanged();
    Q_EMIT pageCountChanged();
    Q_EMIT openedChanged();
    Q_EMIT needsPasswordChanged();
    Q_EMIT supportsSearchingChanged();
    Q_EMIT windowTitleForDocumentChanged();
    Q_EMIT bookmarkedPagesChanged();

    KMessageWidget::MessageType messageType;
    QString message;
    std::tie(messageType, message) = SignatureGuiUtils::documentSignatureMessageWidgetText(m_document);
    if (!message.isEmpty()) {
        if (messageType == KMessageWidget::Information) {
            Q_EMIT notice(message, -1);
        } else if (messageType == KMessageWidget::Warning) {
            Q_EMIT warning(message, -1);
        } else {
            qWarning() << "Unexpected message type" << messageType;
        }
    }
}

QString DocumentItem::windowTitleForDocument() const
{
    // If 'DocumentTitle' should be used, check if the document has one. If
    // either case is false, use the file name.
    QString title = Okular::Settings::displayDocumentNameOrPath() == Okular::Settings::EnumDisplayDocumentNameOrPath::Path ? m_source.toDisplayString(QUrl::PreferLocalFile) : m_source.fileName();

    if (Okular::Settings::displayDocumentTitle()) {
        const QString docTitle = m_document->metaData(QStringLiteral("DocumentTitle")).toString();

        if (!docTitle.isEmpty() && !docTitle.trimmed().isEmpty()) {
            title = docTitle;
        }
    }

    return title;
}

QUrl DocumentItem::url() const
{
    return m_source;
}

void DocumentItem::setCurrentPage(int page)
{
    m_document->setViewportPage(page);
    m_tocModel->setCurrentViewport(m_document->viewport());
    Q_EMIT currentPageChanged();
}

int DocumentItem::currentPage() const
{
    return m_document->currentPage();
}

bool DocumentItem::isOpened() const
{
    return m_document->isOpened();
}

int DocumentItem::pageCount() const
{
    return m_document->pages();
}

QVariantList DocumentItem::matchingPages() const
{
    return m_matchingPages;
}

TOCModel *DocumentItem::tableOfContents() const
{
    return m_tocModel;
}

SignatureModel *DocumentItem::signaturesModel() const
{
    return m_signaturesModel;
}

QVariantList DocumentItem::bookmarkedPages() const
{
    QList<int> list;
    QSet<int> pages;
    const KBookmark::List bMarks = m_document->bookmarkManager()->bookmarks();
    for (const KBookmark &bookmark : bMarks) {
        Okular::DocumentViewport viewport(bookmark.url().fragment());
        pages << viewport.pageNumber;
    }
    list = pages.values();
    std::sort(list.begin(), list.end());

    QVariantList variantList;
    for (const int page : std::as_const(list)) {
        variantList << page;
    }
    return variantList;
}

QStringList DocumentItem::bookmarks() const
{
    QStringList list;
    const KBookmark::List bMarks = m_document->bookmarkManager()->bookmarks();
    for (const KBookmark &bookmark : bMarks) {
        list << bookmark.url().toString();
    }
    return list;
}

bool DocumentItem::supportsSearching() const
{
    return m_document->supportsSearching();
}

bool DocumentItem::isSearchInProgress() const
{
    return m_searchInProgress;
}

void DocumentItem::searchText(const QString &text)
{
    if (text.isEmpty()) {
        resetSearch();
        return;
    }
    m_document->cancelSearch();
    m_document->resetSearch(PAGEVIEW_SEARCH_ID);
    m_document->searchText(PAGEVIEW_SEARCH_ID, text, true, Qt::CaseInsensitive, Okular::Document::AllDocument, true, QColor(100, 100, 200, 40));

    if (!m_searchInProgress) {
        m_searchInProgress = true;
        Q_EMIT searchInProgressChanged();
    }
}

void DocumentItem::resetSearch()
{
    m_document->resetSearch(PAGEVIEW_SEARCH_ID);
    m_matchingPages.clear();
    for (uint i = 0; i < m_document->pages(); ++i) {
        m_matchingPages << (int)i;
    }
    if (m_searchInProgress) {
        m_searchInProgress = false;
        Q_EMIT searchInProgressChanged();
    }

    Q_EMIT matchingPagesChanged();
}

void DocumentItem::setPassword(const QString &password)
{
    openUrl(m_source, password);
}

Okular::Document *DocumentItem::document()
{
    return m_document;
}

Observer *DocumentItem::thumbnailObserver()
{
    if (!m_thumbnailObserver) {
        m_thumbnailObserver = new Observer(this);
    }

    return m_thumbnailObserver;
}

Observer *DocumentItem::pageviewObserver()
{
    if (!m_pageviewObserver) {
        m_pageviewObserver = new Observer(this);
    }

    return m_pageviewObserver;
}

void DocumentItem::searchFinished(int id, Okular::Document::SearchStatus endStatus)
{
    Q_UNUSED(endStatus)

    if (id != PAGEVIEW_SEARCH_ID) {
        return;
    }

    m_matchingPages.clear();
    for (uint i = 0; i < m_document->pages(); ++i) {
        if (m_document->page(i)->hasHighlights(id)) {
            m_matchingPages << (int)i;
        }
    }

    if (m_searchInProgress) {
        m_searchInProgress = false;
        Q_EMIT searchInProgressChanged();
    }
    Q_EMIT matchingPagesChanged();
}

// Observer

Observer::Observer(DocumentItem *parent)
    : QObject(parent)
    , m_document(parent)
{
    parent->document()->addObserver(this);
}

Observer::~Observer()
{
}

void Observer::notifyPageChanged(int page, int flags)
{
    Q_EMIT pageChanged(page, flags);
}

#include "moc_documentitem.cpp"
