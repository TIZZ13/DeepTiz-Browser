#include "extensionmanager.h"
#include "appcore.h"
#include "util.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QUrl>
#include <QUrlQuery>

#include <cstring>

#include "third_party/miniz/miniz.h"

namespace {

constexpr qint64 kMaxArchiveBytes = 64 * 1024 * 1024;
constexpr qint64 kMaxSingleFileBytes = 24 * 1024 * 1024;
constexpr int kMaxFiles = 6000;

bool validId(const QString& id)
{
    static const QRegularExpression re(QStringLiteral("^[a-z0-9]{8,64}$"));
    return re.match(id).hasMatch();
}

bool validRelativePath(const QString& relIn)
{
    if (relIn.size() > 400 || relIn.isEmpty()) return false;
    QString p = relIn;
    p.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (p.startsWith(QLatin1Char('/')) || p.startsWith(QLatin1Char('~'))) return false;
    if (p.size() >= 2 && p.at(1) == QLatin1Char(':')) return false;
    if (p.contains(QChar(0))) return false;
    const QStringList parts = p.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (parts.isEmpty()) return false;
    for (const QString& part : parts) {
        if (part == QLatin1String(".") || part == QLatin1String("..")) return false;
    }
    return true;
}

QString normalizedZipPath(const QByteArray& raw)
{
    QString p = QString::fromUtf8(raw);
    p.replace(QLatin1Char('\\'), QLatin1Char('/'));
    while (p.startsWith(QLatin1String("./"))) p = p.mid(2);
    const QStringList parts = p.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    return parts.join(QLatin1Char('/'));
}

quint32 readLe32(const QByteArray& b, int off)
{
    return quint32(static_cast<unsigned char>(b.at(off)))
           | (quint32(static_cast<unsigned char>(b.at(off + 1))) << 8)
           | (quint32(static_cast<unsigned char>(b.at(off + 2))) << 16)
           | (quint32(static_cast<unsigned char>(b.at(off + 3))) << 24);
}

QByteArray zipPayloadFromCrx(const QByteArray& input, QString* error)
{
    if (input.size() < 4) {
        if (error) *error = QStringLiteral("Архив расширения пуст");
        return {};
    }
    if (input.startsWith("PK\x03\x04") || input.startsWith("PK\x05\x06")) return input;
    if (!input.startsWith("Cr24")) {
        if (error) *error = QStringLiteral("Ожидается .crx или .zip расширение");
        return {};
    }
    if (input.size() < 16) {
        if (error) *error = QStringLiteral("Повреждённый CRX-заголовок");
        return {};
    }
    const quint32 version = readLe32(input, 4);
    qint64 start = -1;
    if (version == 3) {
        const quint32 headerLen = readLe32(input, 8);
        if (headerLen <= quint32(input.size() - 12)) start = 12 + qint64(headerLen);
    } else if (version == 2) {
        const quint32 keyLen = readLe32(input, 8);
        const quint32 sigLen = readLe32(input, 12);
        if (qint64(keyLen) + qint64(sigLen) <= input.size() - 16) start = 16 + qint64(keyLen) + qint64(sigLen);
    } else {
        if (error) *error = QStringLiteral("Неподдерживаемая версия CRX");
        return {};
    }
    if (start >= 0 && start + 4 <= input.size() && input.mid(int(start), 2) == QByteArray("PK", 2)) {
        return input.mid(int(start));
    }
    // Некоторые сборки CRX имеют выравнивание/лишние поля — ищем начало ZIP.
    const int pk = input.indexOf(QByteArray("PK\x03\x04", 4), 12);
    if (pk >= 0) return input.mid(pk);
    if (error) *error = QStringLiteral("В CRX не найден ZIP-архив");
    return {};
}

bool writeFilesToDir(const QHash<QString, QByteArray>& files, const QString& dir, QString* error)
{
    QDir root(dir);
    if (root.exists() && !root.removeRecursively()) {
        if (error) *error = QStringLiteral("Не удалось очистить папку расширения");
        return false;
    }
    if (!QDir().mkpath(dir)) {
        if (error) *error = QStringLiteral("Не удалось создать папку расширения");
        return false;
    }
    for (auto it = files.constBegin(); it != files.constEnd(); ++it) {
        if (!validRelativePath(it.key())) continue;
        const QString path = root.filePath(it.key());
        QDir().mkpath(QFileInfo(path).absolutePath());
        QSaveFile f(path);
        if (!f.open(QIODevice::WriteOnly)) {
            if (error) *error = QStringLiteral("Не удалось записать файл расширения");
            return false;
        }
        f.write(it.value());
        if (!f.commit()) {
            if (error) *error = QStringLiteral("Не удалось сохранить файл расширения");
            return false;
        }
    }
    return true;
}

QString deriveIdFromName(const QString& name)
{
    return QString::fromLatin1(QCryptographicHash::hash(
        QStringLiteral("deeptiz-extension-v1:").toUtf8() + name.trimmed().toUtf8(),
        QCryptographicHash::Sha256).toHex().left(32));
}

bool parseManifestObject(const QJsonObject& m, QString* name, QString* version, QString* description, QString* error)
{
    const int mv = m.value(QStringLiteral("manifest_version")).toInt(0);
    if (mv != 2 && mv != 3) {
        if (error) *error = QStringLiteral("Поддерживаются только manifest v2/v3");
        return false;
    }
    *name = m.value(QStringLiteral("name")).toString().trimmed();
    *version = m.value(QStringLiteral("version")).toString().trimmed();
    *description = m.value(QStringLiteral("description")).toString().trimmed();
    if (name->isEmpty() || name->size() > 200) {
        if (error) *error = QStringLiteral("В manifest.json не указано имя расширения");
        return false;
    }
    if (version->isEmpty()) *version = QStringLiteral("0.0.0");
    return true;
}

QString jsQuote(const QString& s)
{
    QJsonArray a;
    a.append(s);
    const QByteArray json = QJsonDocument(a).toJson(QJsonDocument::Compact);
    return QString::fromUtf8(json.mid(1, json.size() - 2));
}


QString safeFileInDir(const QString& dir, const QString& rel)
{
    if (!validRelativePath(rel)) return {};
    const QString root = QFileInfo(dir).canonicalFilePath();
    if (root.isEmpty()) return {};
    const QString candidate = QDir(root).filePath(rel);
    const QFileInfo fi(candidate);
    if (!fi.exists() || fi.isSymLink() || !fi.isFile()) return {};
    const QString canonical = fi.canonicalFilePath();
    if (!canonical.startsWith(root + QLatin1Char('/'))) return {};
    return canonical;
}


QHash<QString, QString> loadLocaleMessages(const QString& dir, const QString& locale)
{
    QHash<QString, QString> out;
    if (locale.isEmpty()) return out;
    QFile f(QDir(dir).filePath(QStringLiteral("_locales/%1/messages.json").arg(locale)));
    if (!f.open(QIODevice::ReadOnly)) return out;
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) return out;
    const QJsonObject obj = doc.object();
    for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
        const QString msg = it.value().toObject().value(QStringLiteral("message")).toString();
        if (!msg.isEmpty()) out.insert(it.key().toLower(), msg);
    }
    return out;
}

QString resolveLocalizedString(const QString& input, const QHash<QString, QString>& msgs)
{
    if (!input.contains(QLatin1String("__MSG_"))) return input;
    static const QRegularExpression re(QStringLiteral("__MSG_([A-Za-z0-9_]+)__"),
                                       QRegularExpression::CaseInsensitiveOption);
    QString out;
    int last = 0;
    auto it = re.globalMatch(input);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        out += input.mid(last, m.capturedStart() - last);
        const QString key = m.captured(1).toLower();
        out += msgs.contains(key) ? msgs.value(key) : m.captured(0);
        last = m.capturedEnd();
    }
    out += input.mid(last);
    return out;
}

QJsonValue localizeJsonValue(const QJsonValue& value, const QHash<QString, QString>& msgs)
{
    if (value.isString()) return QJsonValue(resolveLocalizedString(value.toString(), msgs));
    if (value.isArray()) {
        QJsonArray arr;
        for (const QJsonValue& v : value.toArray()) arr.append(localizeJsonValue(v, msgs));
        return arr;
    }
    if (value.isObject()) {
        const QJsonObject src = value.toObject();
        QJsonObject dst;
        for (auto it = src.constBegin(); it != src.constEnd(); ++it)
            dst.insert(it.key(), localizeJsonValue(it.value(), msgs));
        return dst;
    }
    return value;
}

} // namespace

ExtensionManager::ExtensionManager(AppCore* core, QObject* parent)
    : QObject(parent), m_core(core)
{
    m_nam = new QNetworkAccessManager(this);
    m_storageToken = QString::number(QRandomGenerator::global()->generate64(), 16)
                     + QString::number(QRandomGenerator::global()->generate64(), 16);
    load();
}

void ExtensionManager::load()
{
    m_extensions.clear();
    m_meta.clear();
    m_storage.clear();
    QDir().mkpath(extensionsRoot());
    loadState();
}

QString ExtensionManager::extensionsRoot() const
{
    return dt::dataDir() + QStringLiteral("/extensions");
}

QString ExtensionManager::extensionDir(const QString& id) const
{
    return extensionsRoot() + QLatin1Char('/') + id;
}

void ExtensionManager::loadState()
{
    QFile f(extensionsRoot() + QStringLiteral("/state.json"));
    if (!f.open(QIODevice::ReadOnly)) return;
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) return;
    const QJsonObject exts = doc.object().value(QStringLiteral("extensions")).toObject();
    for (auto it = exts.constBegin(); it != exts.constEnd(); ++it) {
        const QString id = it.key();
        if (!validId(id)) continue;
        if (!QDir(extensionDir(id)).exists()) continue;
        const QJsonObject meta = it.value().toObject();
        const ExtensionInfo info = loadExtension(id, meta);
        if (info.id.isEmpty()) continue;
        m_extensions.insert(id, info);
        m_meta.insert(id, meta);
        m_storage.insert(id, meta.value(QStringLiteral("storage")).toObject());
    }
}

void ExtensionManager::saveState() const
{
    QJsonObject exts;
    for (auto it = m_meta.constBegin(); it != m_meta.constEnd(); ++it) {
        if (!m_extensions.contains(it.key())) continue;
        QJsonObject meta = it.value();
        meta[QStringLiteral("storage")] = m_storage.value(it.key());
        exts.insert(it.key(), meta);
    }
    QJsonObject root;
    root[QStringLiteral("version")] = 1;
    root[QStringLiteral("extensions")] = exts;
    QDir().mkpath(extensionsRoot());
    QSaveFile f(extensionsRoot() + QStringLiteral("/state.json"));
    if (!f.open(QIODevice::WriteOnly)) return;
    f.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    f.commit();
}

QString ExtensionManager::storageToken() const
{
    return m_storageToken;
}

QJsonObject ExtensionManager::storageFor(const QString& id) const
{
    const QJsonObject s = m_storage.value(id);
    if (!s.isEmpty()) return s;
    auto it = m_extensions.constFind(id);
    return it == m_extensions.constEnd() ? QJsonObject() : it->storage;
}

QList<ExtensionInfo> ExtensionManager::enabledExtensions() const
{
    QList<ExtensionInfo> out;
    for (auto it = m_extensions.constBegin(); it != m_extensions.constEnd(); ++it) {
        if (it->enabled) out.append(it.value());
    }
    std::sort(out.begin(), out.end(), [](const ExtensionInfo& a, const ExtensionInfo& b) {
        return a.name.localeAwareCompare(b.name) < 0;
    });
    return out;
}

bool ExtensionManager::isEnabled(const QString& id) const
{
    auto it = m_extensions.constFind(id);
    return it != m_extensions.constEnd() && it->enabled;
}

QString ExtensionManager::directoryFor(const QString& id) const
{
    if (!validId(id)) return {};
    return extensionDir(id);
}

QVariantList ExtensionManager::list() const
{
    QList<ExtensionInfo> all = m_extensions.values();
    std::sort(all.begin(), all.end(), [](const ExtensionInfo& a, const ExtensionInfo& b) {
        return a.name.localeAwareCompare(b.name) < 0;
    });
    QVariantList out;
    for (const ExtensionInfo& info : all) {
        QVariantMap m;
        m[QStringLiteral("id")] = info.id;
        m[QStringLiteral("name")] = info.name;
        m[QStringLiteral("version")] = info.version;
        m[QStringLiteral("description")] = info.description;
        m[QStringLiteral("enabled")] = info.enabled;
        m[QStringLiteral("builtIn")] = info.builtIn;
        m[QStringLiteral("source")] = info.source;
        m[QStringLiteral("sourceUrl")] = info.sourceUrl;
        m[QStringLiteral("unsupported")] = info.unsupported;
        m[QStringLiteral("hasContentScripts")] = !info.scripts.isEmpty();
        m[QStringLiteral("scriptCount")] = info.scripts.size();
        m[QStringLiteral("directory")] = info.directory;
        m[QStringLiteral("pinned")] = info.pinned;
        m[QStringLiteral("actionTitle")] = info.actionTitle;
        m[QStringLiteral("popupPath")] = info.popupPath;
        m[QStringLiteral("optionsPath")] = info.optionsPath;
        m[QStringLiteral("iconPath")] = info.iconPath;
        m[QStringLiteral("iconDataUrl")] = info.iconDataUrl;
        out.append(m);
    }
    return out;
}

QStringList ExtensionManager::unsupportedFeatures(const QJsonObject& manifest)
{
    QStringList out;
    if (manifest.contains(QStringLiteral("background"))) out << QStringLiteral("background service worker");
    if (manifest.contains(QStringLiteral("chrome_url_overrides"))) out << QStringLiteral("URL overrides");
    if (manifest.contains(QStringLiteral("web_accessible_resources")))
        out << QStringLiteral("web accessible resources");
    static const QSet<QString> unsupportedApis = {
        QStringLiteral("tabs"), QStringLiteral("webRequest"), QStringLiteral("webRequestBlocking"),
        QStringLiteral("nativeMessaging"), QStringLiteral("debugger"), QStringLiteral("management"),
        QStringLiteral("cookies"), QStringLiteral("downloads"), QStringLiteral("history"),
        QStringLiteral("bookmarks"), QStringLiteral("notifications"), QStringLiteral("contextMenus"),
        QStringLiteral("declarativeNetRequest"), QStringLiteral("proxy"), QStringLiteral("privacy"),
        QStringLiteral("identity"), QStringLiteral("alarms"), QStringLiteral("scripting"),
        QStringLiteral("webNavigation"), QStringLiteral("idle"), QStringLiteral("power"),
        QStringLiteral("tts"), QStringLiteral("offscreen")
    };
    const QJsonArray perms = manifest.value(QStringLiteral("permissions")).toArray();
    for (const QJsonValue& v : perms) {
        const QString p = v.toString();
        if (unsupportedApis.contains(p)) out << QStringLiteral("API: ") + p;
    }
    out.removeDuplicates();
    return out;
}

QList<ExtensionScriptSpec> ExtensionManager::parseScripts(const QJsonObject& manifest)
{
    QList<ExtensionScriptSpec> out;
    const QJsonArray scripts = manifest.value(QStringLiteral("content_scripts")).toArray();
    for (const QJsonValue& v : scripts) {
        const QJsonObject o = v.toObject();
        ExtensionScriptSpec spec;
        for (const QJsonValue& mv : o.value(QStringLiteral("matches")).toArray()) {
            const QString p = mv.toString().trimmed();
            if (!p.isEmpty()) spec.matches << p;
        }
        if (spec.matches.isEmpty()) continue;
        for (const QJsonValue& mv : o.value(QStringLiteral("exclude_matches")).toArray()) {
            const QString p = mv.toString().trimmed();
            if (!p.isEmpty()) spec.excludeMatches << p;
        }
        for (const QJsonValue& jv : o.value(QStringLiteral("js")).toArray()) {
            const QString p = jv.toString().trimmed();
            if (validRelativePath(p)) spec.jsFiles << p;
        }
        for (const QJsonValue& cv : o.value(QStringLiteral("css")).toArray()) {
            const QString p = cv.toString().trimmed();
            if (validRelativePath(p)) spec.cssFiles << p;
        }
        const QString runAt = o.value(QStringLiteral("run_at")).toString(QStringLiteral("document_idle"));
        if (runAt == QLatin1String("document_start") || runAt == QLatin1String("document_end")
            || runAt == QLatin1String("document_idle")) {
            spec.runAt = runAt;
        } else {
            spec.runAt = QStringLiteral("document_idle");
        }
        spec.allFrames = o.value(QStringLiteral("all_frames")).toBool(false);
        if (spec.jsFiles.isEmpty() && spec.cssFiles.isEmpty()) continue;
        out.append(spec);
    }
    return out;
}

ExtensionInfo ExtensionManager::loadExtension(const QString& id, const QJsonObject& meta) const
{
    ExtensionInfo info;
    const QString dir = extensionDir(id);
    QFile f(QDir(dir).filePath(QStringLiteral("manifest.json")));
    if (!f.open(QIODevice::ReadOnly)) return info;
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) return info;
    const QJsonObject rawManifest = doc.object();
    const QString defaultLocaleRaw = rawManifest.value(QStringLiteral("default_locale")).toString().trimmed();
    const QString defaultLocale = defaultLocaleRaw.isEmpty() ? QStringLiteral("en") : defaultLocaleRaw;
    QHash<QString, QString> msgs = loadLocaleMessages(dir, defaultLocale);
    if (defaultLocale != QLatin1String("en")) {
        const QHash<QString, QString> enMsgs = loadLocaleMessages(dir, QStringLiteral("en"));
        for (auto it = enMsgs.constBegin(); it != enMsgs.constEnd(); ++it)
            if (!msgs.contains(it.key())) msgs.insert(it.key(), it.value());
    }
    const QJsonObject manifest = localizeJsonValue(rawManifest, msgs).toObject();
    info.localeMessages = QJsonObject();
    for (auto it = msgs.constBegin(); it != msgs.constEnd(); ++it)
        info.localeMessages.insert(it.key(), it.value());
    QString error;
    if (!parseManifestObject(manifest, &info.name, &info.version, &info.description, &error)) return ExtensionInfo();
    info.id = id;
    info.directory = dir;
    info.manifest = manifest;
    info.enabled = meta.value(QStringLiteral("enabled")).toBool(true);
    info.source = meta.value(QStringLiteral("source")).toString(QStringLiteral("file"));
    info.sourceUrl = meta.value(QStringLiteral("sourceUrl")).toString();
    info.builtIn = meta.value(QStringLiteral("builtIn")).toBool(false);
    info.storage = meta.value(QStringLiteral("storage")).toObject();
    info.scripts = parseScripts(manifest);
    info.unsupported = unsupportedFeatures(manifest);
    info.pinned = meta.value(QStringLiteral("pinned")).toBool(false);
    QJsonObject actionObj;
    for (const QString& key : { QStringLiteral("action"), QStringLiteral("browser_action"), QStringLiteral("page_action") }) {
        if (manifest.value(key).isObject()) { actionObj = manifest.value(key).toObject(); break; }
    }
    info.actionTitle = actionObj.value(QStringLiteral("default_title")).toString().trimmed();
    if (info.actionTitle.isEmpty()) info.actionTitle = info.name;
    const QString popupRel = actionObj.value(QStringLiteral("default_popup")).toString().trimmed();
    if (!popupRel.isEmpty()) {
        const QString p = safeFileInDir(info.directory, popupRel);
        if (!p.isEmpty()) info.popupPath = QDir(info.directory).relativeFilePath(p);
    }
    QString optionsRel;
    if (manifest.value(QStringLiteral("options_ui")).isObject())
        optionsRel = manifest.value(QStringLiteral("options_ui")).toObject().value(QStringLiteral("page")).toString().trimmed();
    if (optionsRel.isEmpty())
        optionsRel = manifest.value(QStringLiteral("options_page")).toString().trimmed();
    if (!optionsRel.isEmpty()) {
        const QString p = safeFileInDir(info.directory, optionsRel);
        if (!p.isEmpty()) info.optionsPath = QDir(info.directory).relativeFilePath(p);
    }
    QString iconRel;
    const QJsonObject icons = manifest.value(QStringLiteral("icons")).toObject();
    const QStringList preferred = { QStringLiteral("48"), QStringLiteral("32"), QStringLiteral("16"), QStringLiteral("128") };
    for (const QString& k : preferred) {
        const QString rel = icons.value(k).toString().trimmed();
        if (rel.isEmpty()) continue;
        const QString p = safeFileInDir(info.directory, rel);
        if (!p.isEmpty()) { iconRel = QDir(info.directory).relativeFilePath(p); break; }
    }
    if (iconRel.isEmpty()) {
        for (auto it = icons.constBegin(); it != icons.constEnd(); ++it) {
            const QString p = safeFileInDir(info.directory, it.value().toString().trimmed());
            if (!p.isEmpty()) { iconRel = QDir(info.directory).relativeFilePath(p); break; }
        }
    }
    if (iconRel.isEmpty() && actionObj.value(QStringLiteral("default_icon")).isString()) {
        const QString p = safeFileInDir(info.directory, actionObj.value(QStringLiteral("default_icon")).toString().trimmed());
        if (!p.isEmpty()) iconRel = QDir(info.directory).relativeFilePath(p);
    }
    info.iconPath = iconRel;
    if (!iconRel.isEmpty()) {
        QFile iconFile(QDir(info.directory).filePath(iconRel));
        if (iconFile.size() <= 512 * 1024 && iconFile.open(QIODevice::ReadOnly)) {
            const QByteArray bytes = iconFile.readAll();
            const QString suffix = QFileInfo(iconRel).suffix().toLower();
            const QString mime = suffix == QLatin1String("svg") ? QStringLiteral("image/svg+xml")
                : suffix == QLatin1String("ico") ? QStringLiteral("image/x-icon")
                : (suffix == QLatin1String("jpg") || suffix == QLatin1String("jpeg")) ? QStringLiteral("image/jpeg")
                : suffix == QLatin1String("webp") ? QStringLiteral("image/webp") : QStringLiteral("image/png");
            info.iconDataUrl = QStringLiteral("data:") + mime + QStringLiteral(";base64,") + QString::fromLatin1(bytes.toBase64());
        }
    }
    return info;
}

bool ExtensionManager::extractCrxOrZip(const QByteArray& input, QHash<QString, QByteArray>& files, QString* error)
{
    files.clear();
    if (input.size() > kMaxArchiveBytes) {
        if (error) *error = QStringLiteral("Архив расширения слишком большой (максимум 64 МБ)");
        return false;
    }
    const QByteArray zipData = zipPayloadFromCrx(input, error);
    if (zipData.isEmpty()) return false;
    mz_zip_archive zip;
    std::memset(&zip, 0, sizeof(zip));
    if (!mz_zip_reader_init_mem(&zip, zipData.constData(), size_t(zipData.size()), 0)) {
        if (error) *error = QStringLiteral("Не удалось открыть ZIP-архив расширения");
        return false;
    }
    const mz_uint count = mz_zip_reader_get_num_files(&zip);
    if (count == 0 || count > mz_uint(kMaxFiles)) {
        mz_zip_reader_end(&zip);
        if (error) *error = QStringLiteral("Некорректное количество файлов в архиве");
        return false;
    }
    qint64 total = 0;
    bool ok = true;
    for (mz_uint i = 0; i < count && ok; ++i) {
        mz_zip_archive_file_stat st;
        if (!mz_zip_reader_file_stat(&zip, i, &st)) {
            if (error) *error = QStringLiteral("Повреждённая запись ZIP-архива");
            ok = false;
            break;
        }
        const QString name = normalizedZipPath(QByteArray(st.m_filename));
        if (st.m_is_directory || name.isEmpty()) continue;
        if (!validRelativePath(name)) {
            if (error) *error = QStringLiteral("Архив содержит небезопасный путь");
            ok = false;
            break;
        }
        if (!st.m_is_supported || st.m_is_encrypted) {
            if (error) *error = QStringLiteral("Архив содержит зашифрованные или неподдерживаемые файлы");
            ok = false;
            break;
        }
        if (qint64(st.m_uncomp_size) > kMaxSingleFileBytes) {
            if (error) *error = QStringLiteral("Файл расширения слишком большой");
            ok = false;
            break;
        }
        total += qint64(st.m_uncomp_size);
        if (total > kMaxArchiveBytes) {
            if (error) *error = QStringLiteral("Распакованный размер расширения слишком большой");
            ok = false;
            break;
        }
        size_t outSize = 0;
        void* raw = mz_zip_reader_extract_to_heap(&zip, i, &outSize, 0);
        if (!raw) {
            if (error) *error = QStringLiteral("Не удалось распаковать файл расширения");
            ok = false;
            break;
        }
        files.insert(name, QByteArray(static_cast<const char*>(raw), int(outSize)));
        mz_free(raw);
    }
    mz_zip_reader_end(&zip);
    if (!ok) {
        files.clear();
        return false;
    }
    if (!files.contains(QStringLiteral("manifest.json"))) {
        if (error) *error = QStringLiteral("В архиве нет manifest.json");
        files.clear();
        return false;
    }
    return true;
}

bool ExtensionManager::extractCrxOrZipToDir(const QByteArray& input, const QString& dir, const QString& forcedId,
                                            ExtensionInfo* info, QString* error)
{
    QHash<QString, QByteArray> files;
    if (!extractCrxOrZip(input, files, error)) return false;
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(files.value(QStringLiteral("manifest.json")), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) *error = QStringLiteral("Некорректный manifest.json");
        return false;
    }
    const QJsonObject manifest = doc.object();
    QString name, version, description;
    if (!parseManifestObject(manifest, &name, &version, &description, error)) return false;
    QString id = forcedId;
    if (!validId(id)) id = deriveIdFromName(name);
    if (!writeFilesToDir(files, dir, error)) return false;
    if (info) {
        *info = ExtensionInfo();
        info->id = id;
        info->name = name;
        info->version = version;
        info->description = description;
        info->directory = dir;
        info->manifest = manifest;
        info->scripts = parseScripts(manifest);
        info->unsupported = unsupportedFeatures(manifest);
        info->enabled = true;
    }
    return true;
}

QString ExtensionManager::cwsIdFromInput(const QString& input)
{
    const QString s = input.trimmed();
    static const QRegularExpression idRe(QStringLiteral("^[a-p]{32}$"));
    if (idRe.match(s).hasMatch()) return s;
    const QUrl url(s);
    if (!url.isValid()) return {};
    const QString host = url.host().toLower();
    if (host != QLatin1String("chromewebstore.google.com")
        && host != QLatin1String("chrome.google.com")
        && !host.endsWith(QLatin1String(".chromewebstore.google.com"))) {
        return {};
    }
    static const QRegularExpression pathRe(QStringLiteral("(?:^|/)([a-p]{32})(?:[/?#]|$)"));
    const QRegularExpressionMatch m = pathRe.match(url.path());
    return m.hasMatch() ? m.captured(1) : QString();
}

bool ExtensionManager::installData(const QByteArray& data, const QString& forcedId, const QString& source,
                                   const QString& sourceUrl, QString* outId, QString* outName, QString* error)
{
    QHash<QString, QByteArray> files;
    if (!extractCrxOrZip(data, files, error)) return false;
    QJsonParseError jerr{};
    const QJsonDocument doc = QJsonDocument::fromJson(files.value(QStringLiteral("manifest.json")), &jerr);
    if (jerr.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) *error = QStringLiteral("Некорректный manifest.json");
        return false;
    }
    const QJsonObject manifest = doc.object();
    QString name, version, description;
    if (!parseManifestObject(manifest, &name, &version, &description, error)) return false;
    QString id = forcedId;
    if (!validId(id)) id = deriveIdFromName(name);
    const QString dir = extensionDir(id);
    if (!writeFilesToDir(files, dir, error)) return false;

    ExtensionInfo info;
    info.id = id;
    info.name = name;
    info.version = version;
    info.description = description;
    info.directory = dir;
    info.manifest = manifest;
    info.enabled = true;
    info.source = source;
    info.sourceUrl = sourceUrl;
    info.storage = m_storage.value(id);
    info.scripts = parseScripts(manifest);
    info.unsupported = unsupportedFeatures(manifest);

    QJsonObject meta;
    meta[QStringLiteral("enabled")] = true;
    meta[QStringLiteral("source")] = source;
    meta[QStringLiteral("sourceUrl")] = sourceUrl;
    meta[QStringLiteral("installedAt")] = QDateTime::currentMSecsSinceEpoch();
    meta[QStringLiteral("storage")] = info.storage;

    m_extensions.insert(id, info);
    m_storage.insert(id, info.storage);
    meta[QStringLiteral("pinned")] = false;
    m_meta.insert(id, meta);
    const ExtensionInfo loaded = loadExtension(id, meta);
    if (!loaded.id.isEmpty()) m_extensions.insert(id, loaded);
    saveState();
    if (outId) *outId = id;
    if (outName) *outName = name;
    return true;
}

QVariantMap ExtensionManager::installFromFile(const QString& path, const QString& sourceUrl)
{
    QVariantMap out;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        out[QStringLiteral("ok")] = false;
        out[QStringLiteral("error")] = QStringLiteral("Не удалось открыть файл расширения");
        return out;
    }
    const QByteArray data = f.read(kMaxArchiveBytes + 1);
    if (data.size() > kMaxArchiveBytes) {
        out[QStringLiteral("ok")] = false;
        out[QStringLiteral("error")] = QStringLiteral("Файл расширения слишком большой (максимум 64 МБ)");
        return out;
    }
    QString id, name, error;
    if (!installData(data, QString(), QStringLiteral("file"), sourceUrl, &id, &name, &error)) {
        out[QStringLiteral("ok")] = false;
        out[QStringLiteral("error")] = error;
        return out;
    }
    out[QStringLiteral("ok")] = true;
    out[QStringLiteral("id")] = id;
    out[QStringLiteral("name")] = name;
    const ExtensionInfo info = m_extensions.value(id);
    out[QStringLiteral("unsupported")] = info.unsupported;
    emit installed(id, name);
    emit changed();
    return out;
}

QVariantMap ExtensionManager::installFromStore(const QString& input)
{
    QVariantMap out;
    const QString id = cwsIdFromInput(input);
    if (id.isEmpty()) {
        out[QStringLiteral("ok")] = false;
        out[QStringLiteral("error")] = QStringLiteral("Не удалось распознать ссылку или ID Chrome Web Store");
        return out;
    }
    if (m_pending.contains(id)) {
        out[QStringLiteral("ok")] = true;
        out[QStringLiteral("pending")] = true;
        out[QStringLiteral("id")] = id;
        return out;
    }
    const QString url = QStringLiteral("https://clients2.google.com/service/update2/crx?response=redirect&prodversion=140.0.0.0&acceptformat=crx2,crx3&x=id%3D")
                        + QString::fromLatin1(QUrl::toPercentEncoding(id)) + QStringLiteral("%26uc");
    QNetworkRequest req{QUrl(url)};
    req.setHeader(QNetworkRequest::UserAgentHeader, dt::defaultChromeUa(QStringLiteral("140.0.0.0")));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(45000);
    QNetworkReply* reply = m_nam->get(req);
    m_pending.insert(id, PendingInstall{id, {}});
    connect(reply, &QNetworkReply::finished, this, [this, reply, id, url]() {
        reply->deleteLater();
        m_pending.remove(id);
        const QByteArray data = reply->readAll();
        if (reply->error() != QNetworkReply::NoError) {
            const QString error = QStringLiteral("Chrome Web Store недоступен: %1").arg(reply->errorString());
            emit errorOccurred(error);
            return;
        }
        if (data.size() > kMaxArchiveBytes) {
            emit errorOccurred(QStringLiteral("CRX-файл слишком большой"));
            return;
        }
        QString outId, name, error;
        if (!installData(data, id, QStringLiteral("chrome-web-store"), url, &outId, &name, &error)) {
            emit errorOccurred(QStringLiteral("Не удалось установить расширение: %1").arg(error));
            return;
        }
        emit installed(outId, name);
        emit changed();
    });
    out[QStringLiteral("ok")] = true;
    out[QStringLiteral("pending")] = true;
    out[QStringLiteral("id")] = id;
    return out;
}

QVariantMap ExtensionManager::setEnabled(const QString& id, bool enabled)
{
    QVariantMap out;
    auto it = m_extensions.find(id);
    if (it == m_extensions.end()) {
        out[QStringLiteral("ok")] = false;
        out[QStringLiteral("error")] = QStringLiteral("Расширение не найдено");
        return out;
    }
    it->enabled = enabled;
    QJsonObject meta = m_meta.value(id);
    meta[QStringLiteral("enabled")] = enabled;
    m_meta.insert(id, meta);
    saveState();
    out[QStringLiteral("ok")] = true;
    emit changed();
    return out;
}

QVariantMap ExtensionManager::removeExtension(const QString& id)
{
    QVariantMap out;
    if (!m_extensions.contains(id)) {
        out[QStringLiteral("ok")] = false;
        out[QStringLiteral("error")] = QStringLiteral("Расширение не найдено");
        return out;
    }
    QDir(extensionDir(id)).removeRecursively();
    m_extensions.remove(id);
    m_meta.remove(id);
    m_storage.remove(id);
    saveState();
    out[QStringLiteral("ok")] = true;
    emit changed();
    return out;
}

void ExtensionManager::updateStorage(const QString& id, const QJsonObject& storage)
{
    if (!m_extensions.contains(id)) return;
    m_storage.insert(id, storage);
    m_extensions[id].storage = storage;
    QJsonObject meta = m_meta.value(id);
    meta[QStringLiteral("storage")] = storage;
    m_meta.insert(id, meta);
    saveState();
}

QVariantMap ExtensionManager::setPinned(const QString& id, bool pinned)
{
    QVariantMap out;
    if (!m_extensions.contains(id)) { out[QStringLiteral("ok")] = false; return out; }
    m_extensions[id].pinned = pinned;
    QJsonObject meta = m_meta.value(id);
    meta[QStringLiteral("pinned")] = pinned;
    m_meta.insert(id, meta);
    saveState();
    out[QStringLiteral("ok")] = true;
    emit changed();
    return out;
}

QString ExtensionManager::resolveResourcePath(const QString& id, const QString& rel, bool* ok) const
{
    if (ok) *ok = false;
    if (!validId(id) || !m_extensions.contains(id) || !m_extensions.value(id).enabled) return {};
    if (!validRelativePath(rel)) return {};
    const QString root = QFileInfo(extensionDir(id)).canonicalFilePath();
    if (root.isEmpty()) return {};
    const QString candidate = QDir(root).filePath(rel);
    const QFileInfo fi(candidate);
    if (!fi.exists() || fi.isSymLink() || !fi.isFile()) return {};
    const QString canonical = fi.canonicalFilePath();
    if (!canonical.startsWith(root + QLatin1Char('/'))) return {};
    if (fi.size() > 20LL * 1024 * 1024) return {};
    if (ok) *ok = true;
    return canonical;
}

QString ExtensionManager::buildInjectionScript(const ExtensionInfo& info, const ExtensionScriptSpec& spec) const
{
    const QString rootDir = QFileInfo(info.directory).canonicalFilePath();
    auto safeRead = [&rootDir](const QString& rel) -> QByteArray {
        if (rootDir.isEmpty() || rel.isEmpty()) return {};
        const QString candidate = QDir(rootDir).filePath(rel);
        const QFileInfo fi(candidate);
        if (!fi.exists() || !fi.isFile() || fi.isSymLink()) return {};
        const QString canon = fi.canonicalFilePath();
        if (canon.isEmpty() || !canon.startsWith(rootDir + QLatin1Char('/'))) return {};
        QFile f(canon);
        if (!f.open(QIODevice::ReadOnly)) return {};
        return f.readAll();
    };
    QString js;
    for (const QString& rel : spec.jsFiles) {
        const QByteArray data = safeRead(rel);
        if (data.isEmpty()) continue;
        js += QString::fromUtf8(data);
        js += QStringLiteral("\n;\n");
    }
    QString css;
    for (const QString& rel : spec.cssFiles) {
        const QByteArray data = safeRead(rel);
        if (data.isEmpty()) continue;
        css += QString::fromUtf8(data);
        css += QLatin1Char('\n');
    }
    if (js.trimmed().isEmpty() && css.trimmed().isEmpty()) return {};

    const QByteArray manifestJson = QJsonDocument(info.manifest).toJson(QJsonDocument::Compact);
    const QByteArray storageJson = QJsonDocument(info.storage).toJson(QJsonDocument::Compact);
    QJsonArray matches, excludes;
    for (const QString& s : spec.matches) matches.append(s);
    for (const QString& s : spec.excludeMatches) excludes.append(s);

    QString script;
    script.reserve(js.size() + 6000);
    script += QStringLiteral(
        "(function(){\n"
        "'use strict';\n"
        "var DEEP = {id:%1,name:%2,manifest:%3};\n"
        "var MATCHES = %4;\n"
        "var EXCLUDES = %5;\n"
        "function _reEsc(s){return String(s).replace(/[.*+?^${}()|[\\]\\\\]/g,'\\\\$&');}\n"
        "function _pat(p){\n"
        "  if(p==='<all_urls>') return /^(?:https?|file|ftp):\\/\\/.*/i;\n"
        "  var m=/^(\\*|https?|file|ftp):\\/\\/([^\\/]*)(\\/.*)?$/.exec(p);\n"
        "  if(!m) return null;\n"
        "  var sch=(m[1]==='*')?'https?':_reEsc(m[1]);\n"
        "  var host=m[2], path=m[3]||'/*', hostRe;\n"
        "  if(host==='*') hostRe='[^/]+';\n"
        "  else if(host.indexOf('*.')===0) hostRe='(?:[^/]+\\\\.)?'+_reEsc(host.slice(2));\n"
        "  else hostRe=_reEsc(host);\n"
        "  var pathRe=path.split('*').map(_reEsc).join('.*');\n"
        "  return new RegExp('^'+sch+':\\\\/\\\\/'+hostRe+'(?::\\\\d+)?'+pathRe,'i');\n"
        "}\n"
        "var _href = location.protocol + '//' + location.host + location.pathname + location.search;\n"
        "function _matchAny(list){\n"
        "  for(var i=0;i<list.length;i++){ var r=_pat(list[i]); if(r && r.test(_href)) return true; }\n"
        "  return false;\n"
        "}\n"
        "if(!_matchAny(MATCHES) || _matchAny(EXCLUDES)) return;\n"
        "var STORE = %6;\n"
        "var TOKEN = %7;\n"
        "function _clone(v){ try{return JSON.parse(JSON.stringify(v));}catch(e){return v;} }\n"
        "function _has(o,k){ return Object.prototype.hasOwnProperty.call(o,k); }\n"
        "var _listeners=[];\n"
        "function _mkEvent(){ return {addListener:function(fn){ if(typeof fn==='function' && _listeners.indexOf(fn)<0) _listeners.push(fn); }, removeListener:function(fn){ var i=_listeners.indexOf(fn); if(i>=0) _listeners.splice(i,1); }}; }\n"
        "function _saveStore(){ try{ if(typeof console!=='undefined') console.debug('__DT_EXT_STORAGE__'+TOKEN+JSON.stringify({id:DEEP.id,data:STORE})); }catch(e){} }\n"
        "function _storageArea(){\n"
        "  function get(keys, cb){ var res={}; if(keys==null) res=_clone(STORE); else if(typeof keys==='string'){ if(_has(STORE,keys)) res[keys]=_clone(STORE[keys]); } else if(Array.isArray(keys)){ for(var i=0;i<keys.length;i++){ if(_has(STORE,keys[i])) res[keys[i]]=_clone(STORE[keys[i]]); } } else if(typeof keys==='object'){ Object.keys(keys).forEach(function(k){ res[k]=_has(STORE,k)?_clone(STORE[k]):_clone(keys[k]); }); } if(typeof cb==='function'){ setTimeout(function(){try{cb(res);}catch(e){}},0); return; } return Promise.resolve(res); }\n"
        "  function set(items, cb){ if(items && typeof items==='object'){ Object.keys(items).forEach(function(k){ STORE[k]=_clone(items[k]); }); _saveStore(); } if(typeof cb==='function'){ setTimeout(function(){try{cb();}catch(e){}},0); return; } return Promise.resolve(); }\n"
        "  function remove(keys, cb){ var arr=Array.isArray(keys)?keys:[keys]; arr.forEach(function(k){ delete STORE[k]; }); _saveStore(); if(typeof cb==='function'){ setTimeout(function(){try{cb();}catch(e){}},0); return; } return Promise.resolve(); }\n"
        "  function clear(cb){ STORE={}; _saveStore(); if(typeof cb==='function'){ setTimeout(function(){try{cb();}catch(e){}},0); return; } return Promise.resolve(); }\n"
        "  return {get:get,set:set,remove:remove,clear:clear};\n"
        "}\n"
        "var _local=_storageArea();\n"
        "var chrome = {\n"
        "  runtime: {\n"
        "    id: DEEP.id, lastError: undefined,\n"
        "    getManifest: function(){ return _clone(DEEP.manifest); },\n"
        "    getURL: function(p){ return 'deeptiz://' + DEEP.id + '/' + String(p||'').replace(/^\\//,''); },\n"
        "    getPlatformInfo: function(cb){ var info={os:'linux',arch:'x86-64',nacl_arch:'x86-64'}; if(cb){setTimeout(function(){cb(info);},0);return;} return Promise.resolve(info); },\n"
        "    sendMessage: function(msg, cb){ var res; for(var i=0;i<_listeners.length;i++){ try{ var r=_listeners[i](_clone(msg), {id:DEEP.id}, function(x){ res=x; }); if(r!==undefined) res=r; }catch(e){} } if(typeof cb==='function'){ setTimeout(function(){try{cb(res);}catch(e){}},0); return; } return Promise.resolve(res); },\n"
        "    onMessage: _mkEvent(), onInstalled: _mkEvent(), onStartup: _mkEvent(), connect: function(){ return {postMessage:function(){},disconnect:function(){},onMessage:_mkEvent(),onDisconnect:_mkEvent()}; }\n"
        "  },\n"
        "  storage: { local: _local, sync: _mkEventStorage(), onChanged: _mkEvent() },\n"
        "  i18n: { getMessage: function(k){ return k ? '' : ''; }, getUILanguage: function(){ return 'en-US'; } }\n"
        "};\n"
        "function _mkEventStorage(){ return {get:function(k,cb){ return _local.get(k,cb); },set:function(v,cb){ return _local.set(v,cb); },remove:function(k,cb){ return _local.remove(k,cb); },clear:function(cb){ return _local.clear(cb); }}; }\n"
        "var browser = (typeof window!=='undefined' && window.browser) ? window.browser : chrome;\n"
        "try {\n%8\n} catch(e) { try{ console.error('[DeepTiz extension ' + DEEP.name + '] ' + e); }catch(_){} }\n"
        "var _css = %9;\n"
        "if(_css){ try{ var st=document.createElement('style'); st.setAttribute('data-deeptiz-ext', DEEP.id); st.textContent=_css; (document.head||document.documentElement).appendChild(st); }catch(e){} }\n"
        "})();\n")
        .arg(jsQuote(info.id), jsQuote(info.name), QString::fromUtf8(manifestJson),
             QString::fromUtf8(QJsonDocument(matches).toJson(QJsonDocument::Compact)),
             QString::fromUtf8(QJsonDocument(excludes).toJson(QJsonDocument::Compact)),
             QString::fromUtf8(storageJson), jsQuote(m_storageToken),
             js, jsQuote(css));
    return script;
}

QList<ExtensionInjectScript> ExtensionManager::injectionScripts() const
{
    QList<ExtensionInjectScript> out;
    const QList<ExtensionInfo> enabled = enabledExtensions();
    for (const ExtensionInfo& info : enabled) {
        int idx = 0;
        for (const ExtensionScriptSpec& spec : info.scripts) {
            const QString source = buildInjectionScript(info, spec);
            if (source.isEmpty()) continue;
            ExtensionInjectScript s;
            s.name = QStringLiteral("DeepTizExt:%1:%2").arg(info.id).arg(idx++);
            s.source = source;
            s.runAt = spec.runAt;
            s.allFrames = spec.allFrames;
            out.append(s);
        }
    }
    return out;
}


QString ExtensionManager::pageShimScript(const QString& id) const
{
    if (!m_extensions.contains(id)) return {};
    const ExtensionInfo& info = m_extensions.value(id);
    const QByteArray manifestJson = QJsonDocument(info.manifest).toJson(QJsonDocument::Compact);
    const QByteArray storageJson = QJsonDocument(info.storage).toJson(QJsonDocument::Compact);
    const QByteArray messagesJson = QJsonDocument(info.localeMessages).toJson(QJsonDocument::Compact);
    QString script = QStringLiteral(
        "(function(){\n"
        "'use strict';\n"
        "var DEEP={id:%1,name:%2,manifest:%3};\n"
        "var STORE=%4; var TOKEN=%5;\n"
        "var MESSAGES=%6;\n"
        "function _clone(v){ try{return JSON.parse(JSON.stringify(v));}catch(e){return v;} }\n"
        "function _has(o,k){ return Object.prototype.hasOwnProperty.call(o,k); }\n"
        "var _listeners=[];\n"
        "function _mkEvent(){ return {addListener:function(fn){ if(typeof fn==='function' && _listeners.indexOf(fn)<0) _listeners.push(fn); }, removeListener:function(fn){ var i=_listeners.indexOf(fn); if(i>=0) _listeners.splice(i,1); }}; }\n"
        "function _saveStore(){ try{ if(typeof console!=='undefined') console.debug('__DT_EXT_STORAGE__'+TOKEN+JSON.stringify({id:DEEP.id,data:STORE})); }catch(e){} }\n"
        "function get(keys, cb){ var res={}; if(keys==null) res=_clone(STORE); else if(typeof keys==='string'){ if(_has(STORE,keys)) res[keys]=_clone(STORE[keys]); } else if(Object.prototype.toString.call(keys)==='[object Array]'){ for(var i=0;i<keys.length;i++){ if(_has(STORE,keys[i])) res[keys[i]]=_clone(STORE[keys[i]]); } } else if(typeof keys==='object'){ Object.keys(keys).forEach(function(k){ res[k]=_has(STORE,k)?_clone(STORE[k]):_clone(keys[k]); }); } if(typeof cb==='function'){ setTimeout(function(){try{cb(res);}catch(e){}},0); return; } return Promise.resolve(res); }\n"
        "function set(items, cb){ if(items && typeof items==='object'){ Object.keys(items).forEach(function(k){ STORE[k]=_clone(items[k]); }); _saveStore(); } if(typeof cb==='function'){ setTimeout(function(){try{cb();}catch(e){}},0); return; } return Promise.resolve(); }\n"
        "function remove(keys, cb){ var arr=Object.prototype.toString.call(keys)==='[object Array]'?keys:[keys]; arr.forEach(function(k){ delete STORE[k]; }); _saveStore(); if(typeof cb==='function'){ setTimeout(function(){try{cb();}catch(e){}},0); return; } return Promise.resolve(); }\n"
        "function clear(cb){ STORE={}; _saveStore(); if(typeof cb==='function'){ setTimeout(function(){try{cb();}catch(e){}},0); return; } return Promise.resolve(); }\n"
        "var _local={get:get,set:set,remove:remove,clear:clear};\n"
        "function _msg(k, subs){ var key=String(k==null?'':k).toLowerCase(); var m=Object.prototype.hasOwnProperty.call(MESSAGES,key)?String(MESSAGES[key]):''; if(!m) return ''; if(subs!==undefined && subs!==null){ var arr=Object.prototype.toString.call(subs)==='[object Array]'?subs:[subs]; for(var i=0;i<arr.length;i++){ m=m.split('$'+(i+1)).join(String(arr[i])); } } return m; }\n"
        "var _perm={request:function(p,cb){ if(typeof cb==='function'){setTimeout(function(){try{cb(false);}catch(e){}},0);return;} return Promise.resolve(false); },contains:function(p,cb){ if(typeof cb==='function'){setTimeout(function(){try{cb(false);}catch(e){}},0);return;} return Promise.resolve(false); },remove:function(p,cb){ if(typeof cb==='function'){setTimeout(function(){try{cb(false);}catch(e){}},0);return;} return Promise.resolve(false); },getAll:function(cb){ var r={permissions:[],origins:[]}; if(typeof cb==='function'){setTimeout(function(){try{cb(r);}catch(e){}},0);return;} return Promise.resolve(r); }};\n"
        "var _mgmt={getSelf:function(cb){ var x={id:DEEP.id,name:DEEP.name,version:(DEEP.manifest&&DEEP.manifest.version)||'0',enabled:true}; if(typeof cb==='function'){setTimeout(function(){try{cb(x);}catch(e){}},0);return;} return Promise.resolve(x); }};\n"
        "var _tabs={query:function(q,cb){ var a=[]; if(typeof cb==='function'){setTimeout(function(){try{cb(a);}catch(e){}},0);return;} return Promise.resolve(a); },create:function(o,cb){ var t={id:0,url:(o&&o.url)||''}; if(typeof cb==='function'){setTimeout(function(){try{cb(t);}catch(e){}},0);return;} return Promise.resolve(t); },sendMessage:function(id,msg,cb){ if(typeof cb==='function'){setTimeout(function(){try{cb();}catch(e){}},0);return;} return Promise.resolve(); }};\n"
        "var _alarms={create:function(){},clear:function(n,cb){ if(typeof cb==='function'){setTimeout(function(){try{cb(true);}catch(e){}},0);return;} return Promise.resolve(true); },clearAll:function(cb){ if(typeof cb==='function'){setTimeout(function(){try{cb(true);}catch(e){}},0);return;} return Promise.resolve(true); },get:function(n,cb){ if(typeof cb==='function'){setTimeout(function(){try{cb(undefined);}catch(e){}},0);return;} return Promise.resolve(undefined); },getAll:function(cb){ var a=[]; if(typeof cb==='function'){setTimeout(function(){try{cb(a);}catch(e){}},0);return;} return Promise.resolve(a); },onAlarm:_mkEvent()};\n"
        "var chrome={runtime:{id:DEEP.id,lastError:undefined,getManifest:function(){return _clone(DEEP.manifest);},getURL:function(p){return 'deeptiz://'+DEEP.id+'/'+String(p||'').replace(/^\\//,'');},getPlatformInfo:function(cb){var inf={os:'linux',arch:'x86-64',nacl_arch:'x86-64'};if(typeof cb==='function'){setTimeout(function(){try{cb(inf);}catch(e){}},0);return;}return Promise.resolve(inf);},sendMessage:function(msg,cb){if(typeof cb==='function')setTimeout(function(){try{cb();}catch(e){}},0);},onMessage:_mkEvent(),onInstalled:_mkEvent(),onStartup:_mkEvent(),connect:function(){return {postMessage:function(){},disconnect:function(){},onMessage:_mkEvent(),onDisconnect:_mkEvent()};}},storage:{local:_local,sync:_local,onChanged:_mkEvent()},i18n:{getMessage:_msg,getUILanguage:function(){return (typeof navigator!=='undefined' && navigator.language) ? navigator.language : 'en-US';}},permissions:_perm,management:_mgmt,tabs:_tabs,alarms:_alarms};\n"
        "try{ if(!window.chrome) window.chrome=chrome; else { var _keys=['runtime','storage','i18n','permissions','management','tabs','alarms']; for(var _i=0;_i<_keys.length;_i++){ if(!window.chrome[_keys[_i]]) window.chrome[_keys[_i]]=chrome[_keys[_i]]; } } }catch(e){ window.chrome=chrome; }\n"
        "window.browser = window.browser || window.chrome;\n"
        "})();\n")
        .arg(jsQuote(id), jsQuote(info.name), QString::fromUtf8(manifestJson),
             QString::fromUtf8(storageJson), jsQuote(m_storageToken), QString::fromUtf8(messagesJson));
    return script;
}
