#pragma once
#include <QObject>
#include <QHash>
#include <QSet>
#include <QPointer>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>
#include <QNetworkRequest>
class QNetworkAccessManager;
class QNetworkReply;

namespace dt {
// Only explicitly recognized first-party, public resources. Never send the saved URL.
class BookmarkUpdates final : public QObject {
    Q_OBJECT
public:
    explicit BookmarkUpdates(QString path, QObject *parent=nullptr,QNetworkAccessManager *testTransport=nullptr);
    static QString keyFor(const QUrl&);
    static QString localKeyFor(const QUrl&);
    static QString bookmarkKey(const QUrl&);
    static bool publicResponse(const QMultiMap<QByteArray,QByteArray>&);
    void compareLocal(const QUrl&,const QString& summary,bool foreground);
    quint64 generation() const { return m_generation; }
    static QUrl endpoint(const QString&);
    static QNetworkRequest requestFor(const QString&);
    static bool decode(const QString&,const QByteArray&,QString&value,QString&label);
    void setEnabled(bool);
    void setSessionAllowed(bool normalOnly);
    void setBookmarks(const QSet<QString>&);
    bool mayObserve(const QUrl&) const;
    void observe(const QUrl&, bool publicPage, bool markRead);
    QVariantMap unread(const QUrl&) const;
    void markRead(const QUrl&);
    QVariantList publicUpdates() const;
    void shutdown();
signals:
    void changed();
private:
    friend class BookmarkUpdatesTest;
    struct LocalRow { QString fingerprint; bool unread=false; };
    QHash<QString,LocalRow> m_local; quint64 m_generation=0;
    struct Row { QString value,label; qint64 due=0; int failures=0; bool unread=false; };
    void save() const; void load(); void schedule(); void cancel(); void fetchDue();
    bool active() const { return m_enabled && m_normalOnly; }
    QString m_path, m_current; QTimer m_timer; QHash<QString,Row> m_rows;
    QSet<QString> m_saved; bool m_enabled=false,m_normalOnly=false,m_loaded=false;
    qint64 m_earliest=0;
    QNetworkAccessManager *m_net=nullptr;
    QPointer<QNetworkReply> m_reply;
};
}
