#include "stores.h"
#include "util.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <functional>
#include <QSet>
#include <QUuid>
#include "i18n.h"

HistoryStore::HistoryStore(QObject* parent)
    : QObject(parent)
{
    m_saveTimer = new QTimer(this);
    m_saveTimer->setSingleShot(true);
    m_saveTimer->setInterval(800);
    connect(m_saveTimer, &QTimer::timeout, this, &HistoryStore::save);
    load();
}

void HistoryStore::load()
{
    m_entries.clear();
    m_nextId = 1;
    QFile f(dt::configDir() + QStringLiteral("/history.json"));
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        const QJsonArray arr = doc.array();
        for (const QJsonValue& v : arr) {
            const QJsonObject o = v.toObject();
            HistoryEntry e;
            e.id = static_cast<qint64>(o.value(QStringLiteral("id")).toDouble());
            e.url = o.value(QStringLiteral("url")).toString();
            e.title = o.value(QStringLiteral("title")).toString();
            e.visitedAt = static_cast<qint64>(o.value(QStringLiteral("visitedAt")).toDouble());
            e.visitCount = o.value(QStringLiteral("visitCount")).toInt(1);
            if (e.id <= 0) e.id = m_nextId++;
            else m_nextId = qMax(m_nextId, e.id + 1);
            if (!e.url.isEmpty()) m_entries.append(e);
        }
    }
}

void HistoryStore::save()
{
    if (m_saveTimer) m_saveTimer->stop();
    QDir().mkpath(dt::configDir());
    QJsonArray arr;
    for (const HistoryEntry& e : std::as_const(m_entries)) {
        QJsonObject o;
        o[QStringLiteral("id")] = static_cast<double>(e.id);
        o[QStringLiteral("url")] = e.url;
        o[QStringLiteral("title")] = e.title;
        o[QStringLiteral("visitedAt")] = static_cast<double>(e.visitedAt);
        o[QStringLiteral("visitCount")] = e.visitCount;
        arr.append(o);
    }
    QSaveFile f(dt::configDir() + QStringLiteral("/history.json"));
    if (!f.open(QIODevice::WriteOnly)) return;
    f.write(QJsonDocument(arr).toJson(QJsonDocument::Compact));
    f.commit();
}

void HistoryStore::scheduleSave()
{
    if (m_saveTimer) m_saveTimer->start();
}

void HistoryStore::addVisit(const QString& url, const QString& title)
{
    if (url.isEmpty() || !dt::isWebUrl(QUrl(url))) return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (int i = 0; i < m_entries.size(); ++i) {
        if (m_entries.at(i).url == url) {
            HistoryEntry e = m_entries.takeAt(i);
            if (!title.isEmpty()) e.title = title;
            e.visitedAt = now;
            e.visitCount += 1;
            m_entries.prepend(e);
            scheduleSave();
            emit changed();
            return;
        }
    }
    HistoryEntry e;
    e.id = m_nextId++;
    e.url = url;
    e.title = title.isEmpty() ? url : title;
    e.visitedAt = now;
    e.visitCount = 1;
    m_entries.prepend(e);
    while (m_entries.size() > 5000) m_entries.removeLast();
    scheduleSave();
    emit changed();
}

QList<HistoryEntry> HistoryStore::search(const QString& query, int limit) const
{
    const QString q = query.trimmed();
    QList<HistoryEntry> out;
    for (const HistoryEntry& e : m_entries) {
        if (q.isEmpty()
            || e.title.contains(q, Qt::CaseInsensitive)
            || e.url.contains(q, Qt::CaseInsensitive)) {
            out.append(e);
            if (out.size() >= limit) break;
        }
    }
    return out;
}

void HistoryStore::removeById(qint64 id)
{
    for (int i = 0; i < m_entries.size(); ++i) {
        if (m_entries.at(i).id == id) {
            m_entries.removeAt(i);
            scheduleSave();
            emit changed();
            return;
        }
    }
}

void HistoryStore::clear()
{
    if (m_entries.isEmpty()) return;
    m_entries.clear();
    save();
    emit changed();
}

SearchHistoryStore::SearchHistoryStore(QObject* parent)
    : QObject(parent)
{
    m_saveTimer = new QTimer(this);
    m_saveTimer->setSingleShot(true);
    m_saveTimer->setInterval(600);
    connect(m_saveTimer, &QTimer::timeout, this, &SearchHistoryStore::save);
    load();
}

void SearchHistoryStore::load()
{
    m_entries.clear();
    m_nextId = 1;
    QFile f(dt::configDir() + QStringLiteral("/search_history.json"));
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        const QJsonArray arr = doc.array();
        for (const QJsonValue& v : arr) {
            const QJsonObject o = v.toObject();
            SearchEntry e;
            e.id = static_cast<qint64>(o.value(QStringLiteral("id")).toDouble());
            e.query = o.value(QStringLiteral("query")).toString().trimmed();
            e.engine = o.value(QStringLiteral("engine")).toString();
            e.searchedAt = static_cast<qint64>(o.value(QStringLiteral("searchedAt")).toDouble());
            e.count = qMax(1, o.value(QStringLiteral("count")).toInt(1));
            if (e.id <= 0) e.id = m_nextId++;
            else m_nextId = qMax(m_nextId, e.id + 1);
            if (!e.query.isEmpty()) m_entries.append(e);
        }
    }
}

void SearchHistoryStore::save()
{
    if (m_saveTimer) m_saveTimer->stop();
    QDir().mkpath(dt::configDir());
    QJsonArray arr;
    for (const SearchEntry& e : std::as_const(m_entries)) {
        QJsonObject o;
        o[QStringLiteral("id")] = static_cast<double>(e.id);
        o[QStringLiteral("query")] = e.query;
        o[QStringLiteral("engine")] = e.engine;
        o[QStringLiteral("searchedAt")] = static_cast<double>(e.searchedAt);
        o[QStringLiteral("count")] = e.count;
        arr.append(o);
    }
    QSaveFile f(dt::configDir() + QStringLiteral("/search_history.json"));
    if (!f.open(QIODevice::WriteOnly)) return;
    f.write(QJsonDocument(arr).toJson(QJsonDocument::Compact));
    f.commit();
}

void SearchHistoryStore::scheduleSave()
{
    if (m_saveTimer) m_saveTimer->start();
}

void SearchHistoryStore::addSearch(const QString& query, const QString& engine)
{
    const QString q = query.trimmed();
    if (q.isEmpty()) return;
    const QString eng = engine.trimmed().isEmpty() ? QStringLiteral("google") : engine.trimmed();
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (int i = 0; i < m_entries.size(); ++i) {
        if (m_entries.at(i).query.compare(q, Qt::CaseInsensitive) == 0) {
            SearchEntry e = m_entries.takeAt(i);
            e.query = q;
            e.engine = eng;
            e.searchedAt = now;
            e.count += 1;
            m_entries.prepend(e);
            scheduleSave();
            emit changed();
            return;
        }
    }
    SearchEntry e;
    e.id = m_nextId++;
    e.query = q;
    e.engine = eng;
    e.searchedAt = now;
    e.count = 1;
    m_entries.prepend(e);
    while (m_entries.size() > 1000) m_entries.removeLast();
    scheduleSave();
    emit changed();
}

QList<SearchEntry> SearchHistoryStore::search(const QString& query, int limit) const
{
    const QString q = query.trimmed();
    QList<SearchEntry> out;
    for (const SearchEntry& e : m_entries) {
        if (q.isEmpty() || e.query.contains(q, Qt::CaseInsensitive)
            || e.engine.contains(q, Qt::CaseInsensitive)) {
            out.append(e);
            if (out.size() >= limit) break;
        }
    }
    return out;
}

void SearchHistoryStore::removeById(qint64 id)
{
    for (int i = 0; i < m_entries.size(); ++i) {
        if (m_entries.at(i).id == id) {
            m_entries.removeAt(i);
            scheduleSave();
            emit changed();
            return;
        }
    }
}

void SearchHistoryStore::clear()
{
    if (m_entries.isEmpty()) return;
    m_entries.clear();
    save();
    emit changed();
}

/* ----------------------------- Bookmarks ----------------------------- */

BookmarkStore::BookmarkStore(QObject* parent)
    : QObject(parent)
{
    m_saveTimer = new QTimer(this);
    m_saveTimer->setSingleShot(true);
    m_saveTimer->setInterval(400);
    connect(m_saveTimer, &QTimer::timeout, this, &BookmarkStore::save);
    load();
}

void BookmarkStore::load()
{
    m_items.clear();
    QFile f(dt::configDir() + QStringLiteral("/bookmarks.json"));
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        const QJsonArray arr = doc.array();
        for (const QJsonValue& v : arr) {
            const QJsonObject o = v.toObject();
            Bookmark b;
            b.id = o.value(QStringLiteral("id")).toString();
            b.url = o.value(QStringLiteral("url")).toString();
            b.title = o.value(QStringLiteral("title")).toString();
            b.addedAt = static_cast<qint64>(o.value(QStringLiteral("addedAt")).toDouble());
            b.type = o.value(QStringLiteral("type")).toInt(TypeBookmark);
            b.parentId = o.value(QStringLiteral("parentId")).toString();
            if (b.type < TypeBookmark || b.type > TypeSeparator) b.type = TypeBookmark;
            if (b.type == TypeBookmark) {
                if (b.url.isEmpty()) continue;
                if (b.title.isEmpty()) b.title = b.url;
            } else if (b.type == TypeFolder && b.title.isEmpty()) {
                b.title = I18n::t(QStringLiteral("Папка"));
            } else if (b.type == TypeSeparator) {
                b.url.clear();
                b.title.clear();
            }
            if (b.id.isEmpty()) b.id = newId();
            m_items.append(b);
        }
    }
}

void BookmarkStore::save()
{
    if (m_saveTimer) m_saveTimer->stop();
    QDir().mkpath(dt::configDir());
    QJsonArray arr;
    for (const Bookmark& b : std::as_const(m_items)) {
        QJsonObject o;
        o[QStringLiteral("id")] = b.id;
        o[QStringLiteral("type")] = b.type;
        o[QStringLiteral("parentId")] = b.parentId;
        if (b.type == TypeBookmark) o[QStringLiteral("url")] = b.url;
        if (b.type != TypeSeparator) o[QStringLiteral("title")] = b.title;
        o[QStringLiteral("addedAt")] = static_cast<double>(b.addedAt);
        arr.append(o);
    }
    QSaveFile f(dt::configDir() + QStringLiteral("/bookmarks.json"));
    if (!f.open(QIODevice::WriteOnly)) return;
    f.write(QJsonDocument(arr).toJson(QJsonDocument::Compact));
    f.commit();
}

void BookmarkStore::scheduleSave()
{
    if (m_saveTimer) m_saveTimer->start();
}

QString BookmarkStore::newId()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

Bookmark BookmarkStore::findById(const QString& id) const
{
    for (const Bookmark& b : m_items) {
        if (b.id == id) return b;
    }
    return Bookmark{};
}

QList<Bookmark> BookmarkStore::children(const QString& parentId) const
{
    QList<Bookmark> out;
    for (const Bookmark& b : m_items) {
        if (b.parentId == parentId) out.append(b);
    }
    return out;
}

QString BookmarkStore::addBookmark(const QString& url, const QString& title, const QString& parentId)
{
    if (url.isEmpty()) return {};
    for (const Bookmark& b : m_items) {
        if (b.type == TypeBookmark && b.url == url) return b.id;
    }
    Bookmark b;
    b.id = newId();
    b.url = url;
    b.title = title.trimmed().isEmpty() ? url : title.trimmed();
    b.addedAt = QDateTime::currentMSecsSinceEpoch();
    b.type = TypeBookmark;
    b.parentId = parentId;
    m_items.append(b);
    scheduleSave();
    emit changed();
    return b.id;
}

QString BookmarkStore::addFolder(const QString& title, const QString& parentId)
{
    Bookmark b;
    b.id = newId();
    b.title = title.trimmed().isEmpty() ? I18n::t(QStringLiteral("Папка")) : title.trimmed();
    b.addedAt = QDateTime::currentMSecsSinceEpoch();
    b.type = TypeFolder;
    b.parentId = parentId;
    m_items.append(b);
    scheduleSave();
    emit changed();
    return b.id;
}

QString BookmarkStore::addSeparator(const QString& parentId)
{
    Bookmark b;
    b.id = newId();
    b.addedAt = QDateTime::currentMSecsSinceEpoch();
    b.type = TypeSeparator;
    b.parentId = parentId;
    m_items.append(b);
    scheduleSave();
    emit changed();
    return b.id;
}

bool BookmarkStore::renameItem(const QString& id, const QString& title)
{
    const QString t = title.trimmed();
    for (Bookmark& b : m_items) {
        if (b.id != id || b.type == TypeSeparator) continue;
        b.title = t.isEmpty() ? (b.type == TypeFolder ? I18n::t(QStringLiteral("Папка")) : b.url) : t;
        scheduleSave();
        emit changed();
        return true;
    }
    return false;
}

bool BookmarkStore::isDescendant(const QString& folderId, const QString& maybeChild) const
{
    QString cur = maybeChild;
    int guard = 0;
    while (!cur.isEmpty() && guard++ < 64) {
        if (cur == folderId) return true;
        const Bookmark b = findById(cur);
        if (b.id.isEmpty()) break;
        cur = b.parentId;
    }
    return false;
}

bool BookmarkStore::removeItem(const QString& id)
{
    const Bookmark target = findById(id);
    if (target.id.isEmpty()) return false;
    QSet<QString> removeIds{ id };
    bool changedSet = true;
    while (changedSet) {
        changedSet = false;
        for (const Bookmark& b : m_items) {
            if (removeIds.contains(b.parentId) && !removeIds.contains(b.id)) {
                removeIds.insert(b.id);
                changedSet = true;
            }
        }
    }
    int before = m_items.size();
    m_items.erase(std::remove_if(m_items.begin(), m_items.end(), [&](const Bookmark& b) {
        return removeIds.contains(b.id);
    }), m_items.end());
    if (m_items.size() != before) {
        scheduleSave();
        emit changed();
        return true;
    }
    return false;
}

bool BookmarkStore::moveItem(const QString& id, const QString& parentId)
{
    if (!parentId.isEmpty()) {
        const Bookmark parent = findById(parentId);
        if (parent.id.isEmpty() || parent.type != TypeFolder) return false;
        if (id == parentId || isDescendant(id, parentId)) return false;
    }
    for (Bookmark& b : m_items) {
        if (b.id != id) continue;
        if (b.type == TypeSeparator && !parentId.isEmpty()) return false;
        if (b.parentId == parentId) return true;
        b.parentId = parentId;
        scheduleSave();
        emit changed();
        return true;
    }
    return false;
}

bool BookmarkStore::reorderItem(const QString& id, const QString& parentId, const QString& beforeId)
{
    if (!parentId.isEmpty()) {
        const Bookmark parent = findById(parentId);
        if (parent.id.isEmpty() || parent.type != TypeFolder) return false;
        if (id == parentId || isDescendant(id, parentId)) return false;
    }
    const int idx = [&]() {
        for (int i = 0; i < m_items.size(); ++i) if (m_items.at(i).id == id) return i;
        return -1;
    }();
    if (idx < 0) return false;
    Bookmark item = m_items.takeAt(idx);
    item.parentId = parentId;
    int insertAt = m_items.size();
    if (!beforeId.isEmpty() && beforeId != id) {
        for (int i = 0; i < m_items.size(); ++i) {
            if (m_items.at(i).id == beforeId) { insertAt = i; break; }
        }
    }
    m_items.insert(insertAt, item);
    scheduleSave();
    emit changed();
    return true;
}

QString BookmarkStore::addSeparatorNear(const QString& referenceId, bool after)
{
    int idx = m_items.size();
    QString parentId;
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items.at(i).id == referenceId) {
            idx = i + (after ? 1 : 0);
            parentId = m_items.at(i).parentId;
            break;
        }
    }
    Bookmark b;
    b.id = newId();
    b.addedAt = QDateTime::currentMSecsSinceEpoch();
    b.type = TypeSeparator;
    b.parentId = parentId;
    m_items.insert(idx, b);
    scheduleSave();
    emit changed();
    return b.id;
}

bool BookmarkStore::contains(const QString& url) const
{
    for (const Bookmark& b : m_items) {
        if (b.type == TypeBookmark && b.url == url) return true;
    }
    return false;
}

void BookmarkStore::add(const QString& url, const QString& title)
{
    addBookmark(url, title, QString());
}

bool BookmarkStore::remove(const QString& url)
{
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items.at(i).type == TypeBookmark && m_items.at(i).url == url) {
            m_items.removeAt(i);
            scheduleSave();
            emit changed();
            return true;
        }
    }
    return false;
}

bool BookmarkStore::toggle(const QString& url, const QString& title)
{
    if (contains(url)) {
        remove(url);
        return false;
    }
    add(url, title);
    return true;
}

namespace {

QString htmlEscapeText(const QString& s)
{
    QString o = s;
    o.replace(QLatin1Char('&'), QStringLiteral("&amp;"));
    o.replace(QLatin1Char('<'), QStringLiteral("&lt;"));
    o.replace(QLatin1Char('>'), QStringLiteral("&gt;"));
    o.replace(QLatin1Char('"'), QStringLiteral("&quot;"));
    return o;
}

QString htmlUnescapeText(QString s)
{
    s.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
    s.replace(QStringLiteral("&lt;"), QStringLiteral("<"));
    s.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
    s.replace(QStringLiteral("&quot;"), QStringLiteral("\""));
    s.replace(QStringLiteral("&#39;"), QStringLiteral("'"));
    s.replace(QStringLiteral("&apos;"), QStringLiteral("'"));
    return s.trimmed();
}

} // namespace

QString BookmarkStore::exportNetscapeHtml() const
{
    QString out;
    out += QStringLiteral("<!DOCTYPE NETSCAPE-Bookmark-file-1>\n");
    out += QStringLiteral("<!-- This is an automatically generated file. It will be read and overwritten. DO NOT EDIT! -->\n");
    out += QStringLiteral("<META HTTP-EQUIV=\"Content-Type\" CONTENT=\"text/html; charset=UTF-8\">\n");
    out += QStringLiteral("<TITLE>Bookmarks</TITLE>\n<H1>Bookmarks</H1>\n<DL><p>\n");
    std::function<void(const QString&, int)> writeLevel = [&](const QString& parentId, int depth) {
        const QString indent = QString(depth * 4, QLatin1Char(' '));
        const QList<Bookmark> kids = children(parentId);
        for (const Bookmark& b : kids) {
            if (b.type == TypeSeparator) {
                out += indent + QStringLiteral("<HR>\n");
            } else if (b.type == TypeFolder) {
                out += indent + QStringLiteral("<DT><H3>") + htmlEscapeText(b.title) + QStringLiteral("</H3>\n");
                out += indent + QStringLiteral("<DL><p>\n");
                writeLevel(b.id, depth + 1);
                out += indent + QStringLiteral("</DL><p>\n");
            } else if (!b.url.isEmpty()) {
                out += indent + QStringLiteral("<DT><A HREF=\"") + htmlEscapeText(b.url)
                     + QStringLiteral("\" ADD_DATE=\"") + QString::number(b.addedAt / 1000)
                     + QStringLiteral("\">") + htmlEscapeText(b.title.isEmpty() ? b.url : b.title) + QStringLiteral("</A>\n");
            }
        }
    };
    writeLevel(QString(), 1);
    out += QStringLiteral("</DL><p>\n");
    return out;
}

int BookmarkStore::importNetscapeHtml(const QString& html)
{
    int added = 0;
    QStringList stack;
    QString pendingFolder;
    bool hasPending = false;
    auto currentParent = [&]() { return stack.isEmpty() ? QString() : stack.last(); };
    const QRegularExpression re(QStringLiteral("<(/?)(DL|H3|A)\\b([^>]*)>([^<]*)"),
                                QRegularExpression::CaseInsensitiveOption);
    const QRegularExpression hrefRe(QStringLiteral("HREF\\s*=\\s*(?:\"([^\"]*)\"|'([^']*)')"),
                                    QRegularExpression::CaseInsensitiveOption);
    auto it = re.globalMatch(html);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        const QString close = m.captured(1);
        const QString tag = m.captured(2).toUpper();
        if (tag == QLatin1String("DL")) {
            if (close == QLatin1String("/")) {
                if (!stack.isEmpty()) stack.removeLast();
            } else {
                stack.append(hasPending ? pendingFolder : QString());
                hasPending = false;
                pendingFolder.clear();
            }
        } else if (tag == QLatin1String("H3") && close.isEmpty()) {
            const QString title = htmlUnescapeText(m.captured(4));
            pendingFolder = addFolder(title.isEmpty() ? QStringLiteral("Bookmarks") : title, currentParent());
            hasPending = true;
        } else if (tag == QLatin1String("A") && close.isEmpty()) {
            const QRegularExpressionMatch hm = hrefRe.match(m.captured(3));
            QString href = hm.hasMatch() ? (hm.captured(1).isEmpty() ? hm.captured(2) : hm.captured(1)) : QString();
            href = htmlUnescapeText(href);
            if (href.startsWith(QStringLiteral("javascript:"), Qt::CaseInsensitive)) continue;
            if (href.isEmpty()) continue;
            const QString title = htmlUnescapeText(m.captured(4));
            const bool existed = contains(href);
            addBookmark(href, title, currentParent());
            if (!existed) ++added;
        }
    }
    if (added > 0) {
        scheduleSave();
        emit changed();
    }
    return added;
}

QByteArray BookmarkStore::exportJson() const
{
    QJsonArray arr;
    for (const Bookmark& b : m_items) {
        QJsonObject o;
        o[QStringLiteral("id")] = b.id;
        o[QStringLiteral("type")] = b.type;
        o[QStringLiteral("parentId")] = b.parentId;
        if (!b.url.isEmpty()) o[QStringLiteral("url")] = b.url;
        if (b.type != TypeSeparator) o[QStringLiteral("title")] = b.title;
        o[QStringLiteral("addedAt")] = static_cast<double>(b.addedAt);
        arr.append(o);
    }
    return QJsonDocument(arr).toJson(QJsonDocument::Indented);
}

int BookmarkStore::importJson(const QByteArray& data)
{
    const QJsonDocument doc = QJsonDocument::fromJson(data);
    if (!doc.isArray()) return 0;
    const QJsonArray arr = doc.array();
    QHash<QString, QString> idMap;
    int added = 0;
    // Сначала папки (чтобы вложенность восстановилась), затем закладки/разделители.
    for (int pass = 0; pass < 2; ++pass) {
        for (const QJsonValue& v : arr) {
            const QJsonObject o = v.toObject();
            const int type = o.value(QStringLiteral("type")).toInt(TypeBookmark);
            if (pass == 0 && type != TypeFolder) continue;
            if (pass == 1 && type == TypeFolder) continue;
            const QString oldId = o.value(QStringLiteral("id")).toString();
            const QString oldParent = o.value(QStringLiteral("parentId")).toString();
            const QString parentId = idMap.value(oldParent, oldParent.isEmpty() ? QString() : QString());
            if (type == TypeFolder) {
                const QString nid = addFolder(o.value(QStringLiteral("title")).toString(), parentId);
                if (!oldId.isEmpty()) idMap.insert(oldId, nid);
                ++added;
            } else if (type == TypeSeparator) {
                addSeparator(parentId);
                ++added;
            } else {
                const QString url = o.value(QStringLiteral("url")).toString();
                if (url.isEmpty()) continue;
                const bool existed = contains(url);
                addBookmark(url, o.value(QStringLiteral("title")).toString(), parentId);
                if (!existed) ++added;
            }
        }
    }
    if (added > 0) {
        scheduleSave();
        emit changed();
    }
    return added;
}
