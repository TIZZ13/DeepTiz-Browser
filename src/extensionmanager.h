#pragma once

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class AppCore;
class QNetworkAccessManager;

struct ExtensionScriptSpec {
    QStringList jsFiles;
    QStringList cssFiles;
    QStringList matches;
    QStringList excludeMatches;
    QString runAt = QStringLiteral("document_start");
    bool allFrames = false;
};

struct ExtensionInfo {
    QString id;
    QString name;
    QString version;
    QString description;
    QString source;
    QString sourceUrl;
    QString directory;
    bool enabled = true;
    bool builtIn = false;
    QStringList unsupported;
    QJsonObject manifest;
    QList<ExtensionScriptSpec> scripts;
    QJsonObject storage;
    bool pinned = false;
    QString actionTitle;
    QJsonObject localeMessages;
    QString popupPath;
    QString optionsPath;
    QString iconPath;
    QString iconDataUrl;
};

struct ExtensionInjectScript {
    QString name;
    QString source;
    QString runAt;
    bool allFrames = false;
};

class ExtensionManager : public QObject
{
    Q_OBJECT
public:
    explicit ExtensionManager(AppCore* core, QObject* parent = nullptr);

    void load();
    void ensureLoaded();
    bool isLoaded() const { return m_loaded; }
    QString storageToken() const;
    QList<ExtensionInfo> enabledExtensions() const;
    QList<ExtensionInjectScript> injectionScripts() const;
    QVariantList list() const;
    QJsonObject storageFor(const QString& id) const;
    bool isEnabled(const QString& id) const;
    QJsonObject manifestFor(const QString& id) const;
    QString directoryFor(const QString& id) const;
    QString pageShimScript(const QString& id) const;
    QString backgroundPageHtml(const QString& id) const;

    QVariantMap installFromFile(const QString& path, const QString& sourceUrl = QString());
    QVariantMap installFromStore(const QString& input);
    QVariantMap setEnabled(const QString& id, bool enabled);
    QVariantMap setPinned(const QString& id, bool pinned);
    QVariantMap removeExtension(const QString& id);
    void updateStorage(const QString& id, const QJsonObject& storage);
    QString resolveResourcePath(const QString& id, const QString& rel, bool* ok = nullptr) const;

    static bool extractCrxOrZip(const QByteArray& input, QHash<QString, QByteArray>& files, QString* error);
    static bool extractCrxOrZipToDir(const QByteArray& input, const QString& dir, const QString& forcedId, ExtensionInfo* info, QString* error);
    static QString cwsIdFromInput(const QString& input);

signals:
    void changed();
    void errorOccurred(const QString& message);
    void installed(const QString& id, const QString& name);

private:
    struct PendingInstall {
        QString id;
        QByteArray data;
    };

    bool installData(const QByteArray& data, const QString& forcedId,
                     const QString& source, const QString& sourceUrl,
                     QString* outId, QString* outName, QString* error);
    void loadState();
    void saveState() const;
    QString extensionsRoot() const;
    QString extensionDir(const QString& id) const;
    static QStringList unsupportedFeatures(const QJsonObject& manifest);
    static QList<ExtensionScriptSpec> parseScripts(const QJsonObject& manifest);
    ExtensionInfo loadExtension(const QString& id, const QJsonObject& meta) const;
    QString buildInjectionScript(const ExtensionInfo& info, const ExtensionScriptSpec& spec) const;

    AppCore* m_core = nullptr;
    QNetworkAccessManager* m_nam = nullptr;
    QHash<QString, ExtensionInfo> m_extensions;
    QHash<QString, QJsonObject> m_storage;
    QHash<QString, QJsonObject> m_meta;
    QString m_storageToken;
    QHash<QString, PendingInstall> m_pending;
    bool m_loaded = false;
};
