#pragma once

#include <QObject>
#include <QTimer>
#include <QVariant>
#include <QVariantMap>
#include <QStringList>

class Settings : public QObject
{
    Q_OBJECT
public:
    explicit Settings(QObject* parent = nullptr);

    static QVariantMap defaults();
    // Keep an explicit saved mode. Only a new/missing setting uses the
    // platform's initial choice, so upgrades never silently bypass a proxy.
    static QString normalizedProxyMode(const QString& mode);
    static bool hasConfiguredSystemProxy();
    static QVariantMap peek();
    static bool requiresRestart(const QString& key);
    static QStringList restartKeys();
    static QStringList buildChromiumFlags(const QVariantMap& values);
    static void applyChromiumFlags(const QVariantMap& values);
    static void setInternalProxyPort(quint16 port);

    QVariant get(const QString& key) const;
    bool flag(const QString& key) const;
    QString str(const QString& key) const;
    int num(const QString& key, int fallback = 0) const;
    QStringList list(const QString& key) const;
    QVariantMap all() const;

    void setValue(const QString& key, const QVariant& value);
    void applyPrivacyPreset(const QString& name);
    void resetAll();
    void saveNow();

signals:
    void changed(const QString& key, const QVariant& value);
    void bulkChanged();

private:
    void scheduleSave();
    QVariant coerce(const QString& key, const QVariant& value) const;

    QVariantMap m_values;
    QTimer* m_saveTimer = nullptr;
};
