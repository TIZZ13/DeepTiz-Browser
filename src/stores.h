#pragma once

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>

struct HistoryEntry {
    qint64 id = 0;
    QString url;
    QString title;
    qint64 visitedAt = 0; // msecs since epoch
    int visitCount = 1;
};

class HistoryStore : public QObject
{
    Q_OBJECT
public:
    explicit HistoryStore(QObject* parent = nullptr);

    void load();
    void save();
    void addVisit(const QString& url, const QString& title);
    QList<HistoryEntry> all() const { return m_entries; }
    QList<HistoryEntry> search(const QString& query, int limit = 300) const;
    int count() const { return m_entries.size(); }
    void removeById(qint64 id);
    void clear();

signals:
    void changed();

private:
    void scheduleSave();

    QList<HistoryEntry> m_entries;
    qint64 m_nextId = 1;
    QTimer* m_saveTimer = nullptr;
};

struct SearchEntry {
    qint64 id = 0;
    QString query;
    QString engine;
    qint64 searchedAt = 0; // msecs since epoch
    int count = 1;
};

class SearchHistoryStore : public QObject
{
    Q_OBJECT
public:
    explicit SearchHistoryStore(QObject* parent = nullptr);

    void load();
    void save();
    void addSearch(const QString& query, const QString& engine);
    QList<SearchEntry> all() const { return m_entries; }
    QList<SearchEntry> search(const QString& query, int limit = 100) const;
    int count() const { return m_entries.size(); }
    void removeById(qint64 id);
    void clear();

signals:
    void changed();

private:
    void scheduleSave();

    QList<SearchEntry> m_entries;
    qint64 m_nextId = 1;
    QTimer* m_saveTimer = nullptr;
};

struct Bookmark {
    QString id;
    QString url;      // пусто у папки/разделителя
    QString title;
    qint64 addedAt = 0;
    int type = 0;     // 0 — закладка, 1 — папка, 2 — разделитель
    QString parentId; // пусто — корень панели закладок
};

class BookmarkStore : public QObject
{
    Q_OBJECT
public:
    enum ItemType { TypeBookmark = 0, TypeFolder = 1, TypeSeparator = 2 };
    explicit BookmarkStore(QObject* parent = nullptr);

    void load();
    void save();
    bool contains(const QString& url) const;
    bool toggle(const QString& url, const QString& title);
    void add(const QString& url, const QString& title);
    bool remove(const QString& url);
    QList<Bookmark> all() const { return m_items; }
    int count() const { return m_items.size(); }

    Bookmark findById(const QString& id) const;
    QList<Bookmark> children(const QString& parentId) const;
    QString addBookmark(const QString& url, const QString& title, const QString& parentId = QString());
    QString addFolder(const QString& title, const QString& parentId = QString());
    QString addSeparator(const QString& parentId = QString());
    bool renameItem(const QString& id, const QString& title);
    bool removeItem(const QString& id);
    bool moveItem(const QString& id, const QString& parentId);
    bool reorderItem(const QString& id, const QString& parentId, const QString& beforeId = QString());
    QString addSeparatorNear(const QString& referenceId, bool after);
    bool isDescendant(const QString& folderId, const QString& maybeChild) const;

    // Экспорт/импорт закладок: Netscape HTML (как в Firefox/Chrome) и JSON.
    QString exportNetscapeHtml() const;
    int importNetscapeHtml(const QString& html);
    QByteArray exportJson() const;
    int importJson(const QByteArray& data);

signals:
    void changed();

private:
    void scheduleSave();
    QString newId();

    QList<Bookmark> m_items;
    QTimer* m_saveTimer = nullptr;
};
