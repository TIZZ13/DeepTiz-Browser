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
}

void ExtensionManager::load()
{
    m_extensions.clear();
    m_meta.clear();
    m_storage.clear();
    QDir().mkpath(extensionsRoot());
    loadState();
    m_loaded = true;
}

void ExtensionManager::ensureLoaded()
{
    if (m_loaded) return;
    load();
    // Уведомляем окно/контекст после отложенной загрузки, чтобы иконки
    // расширений и content-скрипты появились без блокировки первого кадра.
    emit changed();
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

QJsonObject ExtensionManager::manifestFor(const QString& id) const
{
    const auto it=m_extensions.constFind(id);
    return it!=m_extensions.cend() && it->enabled ? it->manifest : QJsonObject{};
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
    if (manifest.contains(QStringLiteral("chrome_url_overrides"))) out << QStringLiteral("URL overrides");
    if (manifest.contains(QStringLiteral("web_accessible_resources")))
        out << QStringLiteral("web accessible resources");
    static const QSet<QString> unsupportedApis = {
        QStringLiteral("webRequest"), QStringLiteral("webRequestBlocking"),
        QStringLiteral("nativeMessaging"), QStringLiteral("debugger"), QStringLiteral("management"),
        QStringLiteral("cookies"), QStringLiteral("downloads"), QStringLiteral("history"),
        QStringLiteral("bookmarks"), QStringLiteral("notifications"), QStringLiteral("contextMenus"),
        QStringLiteral("declarativeNetRequest"), QStringLiteral("privacy"),
        QStringLiteral("identity"),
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
    ensureLoaded();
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
    ensureLoaded();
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
    ensureLoaded();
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
    ensureLoaded();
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
    ensureLoaded();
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
    ensureLoaded();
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
        "if((location.protocol!=='http:'&&location.protocol!=='https:')||!_matchAny(MATCHES)||_matchAny(EXCLUDES)) return;\n"
        "var STORE = %6;\n"
        "var TOKEN = %7;\n"
        "function _clone(v){ try{return JSON.parse(JSON.stringify(v));}catch(e){return v;} }\n"
        "function _has(o,k){ return Object.prototype.hasOwnProperty.call(o,k); }\n"
        "function _emit(prefix,obj){ try{ if(typeof console!=='undefined') console.debug(prefix+TOKEN+JSON.stringify(obj)); }catch(e){} }\n"
        "function _ensureBus(){\n"
        "  var b = window.__dtContentBus;\n"
        "  if(b && b.token===TOKEN && typeof b.deliver==='function') return b;\n"
        "  b = { token:TOKEN, ext:{},\n"
        "    register:function(extId,fn){ if(typeof fn!=='function') return; var e=this.ext[extId]||(this.ext[extId]={listeners:[]}); if(e.listeners.indexOf(fn)<0) e.listeners.push(fn); },\n"
        "    unregister:function(extId,fn){ var e=this.ext[extId]; if(!e) return; var i=e.listeners.indexOf(fn); if(i>=0) e.listeners.splice(i,1); },\n"
        "    deliver:function(extId,reqId,msg,sender){\n"
        "      var e=this.ext[extId]; if(!e || !e.listeners.length) return false;\n"
        "      var ls=e.listeners.slice(); var responded=false;\n"
        "      function sendResponse(v){ if(responded) return; responded=true; _emit('__DT_EXT_CONTENT_REPLY__',{id:extId,reqId:reqId,response:(v===undefined?null:v)}); }\n"
        "      var async=false;\n"
        "      for(var i=0;i<ls.length;i++){\n"
        "        try{\n"
        "          var r=ls[i](_clone(msg),sender||{},sendResponse);\n"
        "          if(r && typeof r.then==='function'){ async=true; r.then(sendResponse,function(){}); }\n"
        "          else if(r===true){ async=true; }\n"
        "          else if(r!==undefined){ sendResponse(r); return true; }\n"
        "        }catch(err){}\n"
        "      }\n"
        "      if(!async && !responded) sendResponse(null);\n"
        "      return true;\n"
        "    }\n"
        "  };\n"
        "  window.__dtContentBus=b; return b;\n"
        "}\n"
        "var _bus=_ensureBus();\n"
        "function _saveStore(){ _emit('__DT_EXT_STORAGE__',{id:DEEP.id,data:STORE}); }\n"
        "function _storageArea(){\n"
        "  function get(keys, cb){ var res={}; if(keys==null) res=_clone(STORE); else if(typeof keys==='string'){ if(_has(STORE,keys)) res[keys]=_clone(STORE[keys]); } else if(Array.isArray(keys)){ for(var i=0;i<keys.length;i++){ if(_has(STORE,keys[i])) res[keys[i]]=_clone(STORE[keys[i]]); } } else if(typeof keys==='object'){ Object.keys(keys).forEach(function(k){ res[k]=_has(STORE,k)?_clone(STORE[k]):_clone(keys[k]); }); } if(typeof cb==='function'){ setTimeout(function(){try{cb(res);}catch(e){}},0); return; } return Promise.resolve(res); }\n"
        "  function set(items, cb){ if(items && typeof items==='object'){ Object.keys(items).forEach(function(k){ STORE[k]=_clone(items[k]); }); _saveStore(); } if(typeof cb==='function'){ setTimeout(function(){try{cb();}catch(e){}},0); return; } return Promise.resolve(); }\n"
        "  function remove(keys, cb){ var arr=Array.isArray(keys)?keys:[keys]; arr.forEach(function(k){ delete STORE[k]; }); _saveStore(); if(typeof cb==='function'){ setTimeout(function(){try{cb();}catch(e){}},0); return; } return Promise.resolve(); }\n"
        "  function clear(cb){ STORE={}; _saveStore(); if(typeof cb==='function'){ setTimeout(function(){try{cb();}catch(e){}},0); return; } return Promise.resolve(); }\n"
        "  return {get:get,set:set,remove:remove,clear:clear};\n"
        "}\n"
        "var _local=_storageArea();\n"
        "var _pendingMsg={}; var _msgSeq=0;\n"
        "function _sendBgMessage(msg,cb){ var reqId='c'+(++_msgSeq)+'_'+Date.now()+'_'+Math.random().toString(36).slice(2); var p=new Promise(function(resolve){ _pendingMsg[reqId]={resolve:resolve}; _emit('__DT_EXT_MSG__',{id:DEEP.id,reqId:reqId,message:msg,fromContent:true}); }); if(typeof cb==='function'){ p.then(function(r){ try{ cb(r); }catch(e){} },function(){ try{ cb(); }catch(e){} }); return; } return p; }\n"
        "window.__dtContentRuntimeReply=function(reqId,val){ var p=_pendingMsg[reqId]; if(p){ delete _pendingMsg[reqId]; p.resolve(val); } };\n"
        "var _onMessage={ addListener:function(fn){ if(typeof fn==='function') _bus.register(DEEP.id,fn); }, removeListener:function(fn){ _bus.unregister(DEEP.id,fn); }, hasListener:function(fn){ var e=_bus.ext[DEEP.id]; return !!(e && e.listeners.indexOf(fn)>=0); } };\n"
        "var chrome = {\n"
        "  runtime: {\n"
        "    id: DEEP.id, lastError: undefined,\n"
        "    getManifest: function(){ return _clone(DEEP.manifest); },\n"
        "    getURL: function(p){ return 'deeptiz://' + DEEP.id + '/' + String(p||'').replace(/^\\//,''); },\n"
        "    getPlatformInfo: function(cb){ var info={os:'linux',arch:'x86-64',nacl_arch:'x86-64'}; if(cb){setTimeout(function(){cb(info);},0);return;} return Promise.resolve(info); },\n"
        "    sendMessage: _sendBgMessage,\n"
        "    onMessage: _onMessage, onConnect: {addListener:function(){},removeListener:function(){}}, connect: function(){ return {postMessage:function(){},disconnect:function(){},onMessage:{addListener:function(){},removeListener:function(){}},onDisconnect:{addListener:function(){},removeListener:function(){}}}; }\n"
        "  },\n"
        "  storage: { local: _local, sync: _mkEventStorage(), onChanged: {addListener:function(){},removeListener:function(){}} },\n"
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


QString ExtensionManager::backgroundPageHtml(const QString& id) const
{
    if (!m_extensions.contains(id)) return {};
    const ExtensionInfo& info = m_extensions.value(id);
    if (!info.enabled) return {};
    const QJsonObject bg = info.manifest.value(QStringLiteral("background")).toObject();
    QStringList scripts;
    const QString sw = bg.value(QStringLiteral("service_worker")).toString();
    if (!sw.isEmpty()) scripts << sw;
    for (const QJsonValue& v : bg.value(QStringLiteral("scripts")).toArray()) {
        if (v.isString()) scripts << v.toString();
    }
    if (scripts.isEmpty()) return {};
    QString html = QStringLiteral("<!doctype html><html><head><meta charset=\"utf-8\"></head><body>");
    for (QString s : scripts) {
        while (s.startsWith(QLatin1Char('/'))) s.remove(0, 1);
        QString esc = s;
        esc.replace(QLatin1Char('&'), QStringLiteral("&amp;"));
        esc.replace(QLatin1Char('"'), QStringLiteral("&quot;"));
        esc.replace(QLatin1Char('<'), QStringLiteral("&lt;"));
        esc.replace(QLatin1Char('>'), QStringLiteral("&gt;"));
        html += QStringLiteral("<script src=\"/%1\"></script>").arg(esc);
    }
    html += QStringLiteral("</body></html>");
    return html;
}

QString ExtensionManager::pageShimScript(const QString& id) const
{
    if (!m_extensions.contains(id)) return {};
    const ExtensionInfo& info = m_extensions.value(id);
    const QByteArray manifestJson = QJsonDocument(info.manifest).toJson(QJsonDocument::Compact);
    const QByteArray storageJson = QJsonDocument(info.storage).toJson(QJsonDocument::Compact);
    const QByteArray messagesJson = QJsonDocument(info.localeMessages).toJson(QJsonDocument::Compact);
    QString script = QStringLiteral(R"DTJS(
(function(){
'use strict';
// A profile script is considered for every navigation in this window.
// Only provision the native extension API in its owner's own document.
if (location.protocol !== 'deeptiz:' || location.hostname !== @@ID@@ ||
    (location.port && location.port !== '443')) return;
try{ if(typeof self!=='undefined' && typeof self.importScripts!=='function'){ self.importScripts=function(){ for(var _ii=0;_ii<arguments.length;_ii++){ try{ var _xr=new XMLHttpRequest(); _xr.open('GET',String(arguments[_ii]),false); _xr.send(); if(_xr.responseText){ try{ (0,eval)(_xr.responseText); }catch(_ee){ try{console.error(_ee);}catch(_){} } } }catch(_ex){ try{console.error(_ex);}catch(_){} } } }; } }catch(_){}
var DEEP={id:@@ID@@,name:@@NAME@@,manifest:@@MANIFEST@@};
var STORE=@@STORE@@; var TOKEN=@@TOKEN@@; var MESSAGES=@@MESSAGES@@;
function _clone(v){ try{return JSON.parse(JSON.stringify(v));}catch(e){return v;} }
function _has(o,k){ return Object.prototype.hasOwnProperty.call(o,k); }
function _emit(prefix,obj){ try{ if(typeof console!=='undefined') console.debug(prefix+TOKEN+JSON.stringify(obj)); }catch(e){} }
function _ev(){ var ls=[]; return { _ls:ls, addListener:function(fn){ if(typeof fn==='function' && ls.indexOf(fn)<0) ls.push(fn); }, removeListener:function(fn){ var i=ls.indexOf(fn); if(i>=0) ls.splice(i,1); }, hasListener:function(fn){ return ls.indexOf(fn)>=0; }, _fire:function(){ var args=arguments; ls.slice().forEach(function(fn){ try{ fn.apply(null,args); }catch(e){ try{ console.error(e); }catch(_){} } }); } }; }
function _done(cb,val){ if(typeof cb==='function'){ setTimeout(function(){ try{ cb(val); }catch(e){} },0); return; } return Promise.resolve(val); }
function _storageOnChangedFire(changes,area){ if(changes && Object.keys(changes).length){ setTimeout(function(){ try{ _storageOnChanged._fire(changes, area||'local'); }catch(e){} },0); } }
var _storageOnChanged=_ev();
function _diff(oldS,newS){ var changes={}; var keys={}; Object.keys(oldS||{}).forEach(function(k){keys[k]=1;}); Object.keys(newS||{}).forEach(function(k){keys[k]=1;}); Object.keys(keys).forEach(function(k){ var had=_has(oldS,k), has=_has(newS,k); if(had!==has || JSON.stringify(oldS[k])!==JSON.stringify(newS[k])){ changes[k]={oldValue:had?_clone(oldS[k]):undefined,newValue:has?_clone(newS[k]):undefined}; } }); return changes; }
function _saveStore(){ _emit('__DT_EXT_STORAGE__',{id:DEEP.id,data:STORE}); }
window.__dtApplyStorage=function(data){ var old=STORE; STORE=(data&&typeof data==='object')?_clone(data):{}; _storageOnChangedFire(_diff(old,STORE),'local'); };
function _storageArea(){
  function get(keys, cb){ var res={}; if(keys==null) res=_clone(STORE); else if(typeof keys==='string'){ if(_has(STORE,keys)) res[keys]=_clone(STORE[keys]); } else if(Object.prototype.toString.call(keys)==='[object Array]'){ for(var i=0;i<keys.length;i++){ if(_has(STORE,keys[i])) res[keys[i]]=_clone(STORE[keys[i]]); } } else if(typeof keys==='object'){ Object.keys(keys).forEach(function(k){ res[k]=_has(STORE,k)?_clone(STORE[k]):_clone(keys[k]); }); } if(typeof cb==='function'){ setTimeout(function(){try{cb(res);}catch(e){}},0); return; } return Promise.resolve(res); }
  function set(items, cb){ if(items && typeof items==='object'){ var old=_clone(STORE); Object.keys(items).forEach(function(k){ STORE[k]=_clone(items[k]); }); _saveStore(); _storageOnChangedFire(_diff(old,STORE),'local'); } return _done(cb); }
  function remove(keys, cb){ var old=_clone(STORE); var arr=Object.prototype.toString.call(keys)==='[object Array]'?keys:[keys]; arr.forEach(function(k){ delete STORE[k]; }); _saveStore(); _storageOnChangedFire(_diff(old,STORE),'local'); return _done(cb); }
  function clear(cb){ var old=_clone(STORE); STORE={}; _saveStore(); _storageOnChangedFire(_diff(old,STORE),'local'); return _done(cb); }
  return {get:get,set:set,remove:remove,clear:clear};
}
var _local=_storageArea();
function _i18nMsg(k,subs){ var key=String(k==null?'':k).toLowerCase(); var m=_has(MESSAGES,key)?String(MESSAGES[key]):''; if(!m) return ''; if(subs!==undefined && subs!==null){ var arr=Object.prototype.toString.call(subs)==='[object Array]'?subs:[subs]; for(var i=0;i<arr.length;i++){ m=m.split('$'+(i+1)).join(String(arr[i])); } } return m; }
var _proxyValue={mode:'direct'};
var _proxyOnChange=_ev(); var _proxyOnError=_ev();
var _proxyPending={}; var _proxySeq=0;
function _proxyCreds(){ try{ var a=STORE.account; if(a && a.type==='logined'){ var c=a.loginData&&a.loginData.credentials; if(a.email&&c&&c.access_token) return {user:String(a.email),pass:String(c.access_token)}; } }catch(e){} return {user:'',pass:''}; }
function _proxyRequest(action,value,cb){ var reqId='p'+(++_proxySeq)+'_'+Date.now()+'_'+Math.random().toString(36).slice(2); var p=new Promise(function(resolve){ _proxyPending[reqId]=resolve; _emit('__DT_EXT_PROXY__',{id:DEEP.id,reqId:reqId,action:action,value:value,creds:_proxyCreds()}); }); if(typeof cb==='function'){ p.then(function(r){ try{cb(r);}catch(e){} },function(){ try{cb();}catch(e){} }); } return p; }
window.__dtProxyReply=function(reqId,val){ var f=_proxyPending[reqId]; if(f){ delete _proxyPending[reqId]; f(val); } };
function _proxyChanged(){ var v={value:_proxyValue,levelOfControl:'controlled_by_this_extension'}; try{ _proxyOnChange._fire(v); }catch(e){} }
var _proxySettings={ get:function(details,cb){ if(typeof details==='function'){cb=details;details={};} return _proxyRequest('get',details,cb).then(function(r){ if(r&&r.value) _proxyValue=r.value; return r; }); }, set:function(details,cb){ var p=_proxyRequest('set',details,cb); p.then(function(){ try{ if(details&&details.value) _proxyValue=details.value; }catch(e){} _proxyChanged(); }); return p; }, clear:function(details,cb){ var p=_proxyRequest('clear',details,cb); p.then(function(){ _proxyValue={mode:'direct'}; _proxyChanged(); }); return p; }, onChange:_proxyOnChange };
var _pendingMsg={}; var _msgSeq=0;
var _onMessage=_ev(); var _onInstalled=_ev(); var _onStartup=_ev(); var _onConnect=_ev(); var _onUpdateAvailable=_ev();
function _sendMessage(msg,cb){ var reqId='m'+(++_msgSeq)+'_'+Date.now()+'_'+Math.random().toString(36).slice(2); var p=new Promise(function(resolve){ _pendingMsg[reqId]={resolve:resolve}; _emit('__DT_EXT_MSG__',{id:DEEP.id,reqId:reqId,message:msg}); }); if(typeof cb==='function'){ p.then(function(r){ try{cb(r);}catch(e){} },function(){ try{cb();}catch(e){} }); return; } return p; }
window.__dtRuntimeReply=function(reqId,val){ var p=_pendingMsg[reqId]; if(p){ delete _pendingMsg[reqId]; p.resolve(val); } };
window.__dtRuntimeMessage=function(reqId,msgJson,senderJson){ var msg; try{ msg=typeof msgJson==='string'?JSON.parse(msgJson):msgJson; }catch(e){ msg=msgJson; } var sender={}; try{ sender=JSON.parse(senderJson)||{}; }catch(e){} if(!sender.id) sender.id=DEEP.id; var responded=false; var waiting=false; function reply(v){ if(responded) return; responded=true; _emit('__DT_EXT_REPLY__',{id:DEEP.id,reqId:reqId,response:(v===undefined?null:v)}); } var ls=_onMessage._ls.slice(); if(!ls.length){ reply(null); return; } for(var i=0;i<ls.length;i++){ try{ var r=ls[i](_clone(msg),sender,reply); if(r && typeof r.then==='function'){ waiting=true; r.then(reply,function(){}); } else if(r===true){ waiting=true; } else if(r!==undefined){ reply(r); } }catch(e){ try{ console.error(e); }catch(_){} } } if(!responded && !waiting) reply(null); };
window.__dtDispatchLifecycle=function(name){ try{ if(name==='onInstalled'){ _onInstalled._fire({reason:'install'}); } else if(name==='onStartup'){ _onStartup._fire(); } }catch(e){} };
function _connect(){ return {name:'',sender:undefined,onMessage:_ev(),onDisconnect:_ev(),postMessage:function(){},disconnect:function(){}}; }
function _eventBag(names){ var o={}; names.forEach(function(n){ o[n]=_ev(); }); return o; }
var _apiPending={}; var _apiSeq=0; var _apiEventBags={};
function _apiEvent(name){ if(!_apiEventBags[name]) _apiEventBags[name]=_ev(); return _apiEventBags[name]; }
function _apiReq(action,params){ var reqId='a'+(++_apiSeq)+'_'+Date.now()+'_'+Math.random().toString(36).slice(2); return new Promise(function(resolve,reject){ _apiPending[reqId]={resolve:resolve,reject:reject}; _emit('__DT_EXT_API__',{id:DEEP.id,reqId:reqId,action:action,params:params||{}}); }); }
window.__dtApiReply=function(reqId,result,error){ var p=_apiPending[reqId]; if(!p) return; delete _apiPending[reqId]; if(error){ p.reject(new Error(String(error))); } else { p.resolve(result); } };
window.__dtExtEvent=function(name,args){ var ev=_apiEventBags[name]; if(!ev) return; try{ ev._fire.apply(ev,args||[]); }catch(e){} };
function _apiCall(action,params,cb){ var p=_apiReq(action,params); if(typeof cb==='function'){ p.then(function(r){ try{ cb(r); }catch(e){} },function(err){ try{ chrome.runtime.lastError={message:String((err&&err.message)||err)}; cb(undefined); }catch(e){} finally{ try{ chrome.runtime.lastError=undefined; }catch(e){} } }); return; } return p; }
function _scriptInjection(oid){ var out={}; if(oid && typeof oid==='object'){ Object.keys(oid).forEach(function(k){ if(k!=='func') out[k]=oid[k]; }); if(oid.func!==undefined) out.funcSource=(typeof oid.func==='function')?oid.func.toString():String(oid.func); } return out; }
var _alarms={}; var _alarmTimers={}; var _alarmsOnAlarm=_ev();
function _scheduleAlarm(name,info){ if(!info) info={}; var delayMs=0; if(typeof info.delay==='number') delayMs=info.delay*1000; else if(typeof info.delayInMinutes==='number') delayMs=info.delayInMinutes*60000; else if(typeof info.when==='number') delayMs=Math.max(0,info.when-Date.now()); else if(typeof info.periodInMinutes==='number') delayMs=info.periodInMinutes*60000; if(delayMs<0) delayMs=0; var periodMs=(typeof info.periodInMinutes==='number'&&info.periodInMinutes>0)?info.periodInMinutes*60000:0; var scheduled=Date.now()+delayMs; _alarms[name]={name:name,scheduledTime:scheduled,periodInMinutes:info.periodInMinutes}; function fire(){ _alarmsOnAlarm._fire({name:name,scheduledTime:scheduled}); if(periodMs>0){ scheduled=Date.now()+periodMs; if(_alarms[name]) _alarms[name].scheduledTime=scheduled; _alarmTimers[name]=setTimeout(fire,periodMs); } else { delete _alarms[name]; delete _alarmTimers[name]; } } if(_alarmTimers[name]) clearTimeout(_alarmTimers[name]); _alarmTimers[name]=setTimeout(fire,delayMs); }
var _alarmsApi={ create:function(name,info){ if(typeof name==='object'){ info=name; name=''; } if(typeof name!=='string') name=''; _scheduleAlarm(name,info); }, clear:function(name,cb){ if(_alarmTimers[name]){ clearTimeout(_alarmTimers[name]); delete _alarmTimers[name]; } var had=!!_alarms[name]; delete _alarms[name]; return _done(cb,had); }, clearAll:function(cb){ Object.keys(_alarmTimers).forEach(function(k){clearTimeout(_alarmTimers[k]);}); _alarmTimers={}; _alarms={}; return _done(cb,true); }, get:function(name,cb){ return _done(cb,_alarms[name]); }, getAll:function(cb){ return _done(cb,Object.keys(_alarms).map(function(k){return _alarms[k];})); }, onAlarm:_alarmsOnAlarm };
var _perm={request:function(p,cb){ return _done(cb,true); },contains:function(p,cb){ return _done(cb,true); },remove:function(p,cb){ return _done(cb,true); },getAll:function(cb){ return _done(cb,{permissions:(DEEP.manifest.permissions||[]),origins:(DEEP.manifest.host_permissions||[])}); },onAdded:_ev(),onRemoved:_ev()};
var _mgmtSelf=function(){ return {id:DEEP.id,name:DEEP.name,shortName:DEEP.name,version:(DEEP.manifest.version||'0'),description:(DEEP.manifest.description||''),enabled:true,type:'extension',installType:'development',mayDisable:false,permissions:(DEEP.manifest.permissions||[])}; };
var _mgmt={getSelf:function(cb){ return _done(cb,_mgmtSelf()); },get:function(id,cb){ return _done(cb,_mgmtSelf()); },getAll:function(cb){ return _done(cb,[_mgmtSelf()]); },onInstalled:_ev(),onEnabled:_ev(),onDisabled:_ev(),onUninstalled:_ev()};
var _tabs={
  TAB_ID_NONE:-1,
  query:function(q,cb){ if(typeof q==='function'){cb=q;q={};} return _apiCall('tabs.query',q||{},cb); },
  get:function(id,cb){ return _apiCall('tabs.get',{tabId:id},cb); },
  create:function(o,cb){ if(typeof o==='function'){cb=o;o={};} return _apiCall('tabs.create',o||{},cb); },
  update:function(id,o,cb){ if(typeof id==='object' && id!==null){ cb=o; o=id; id=undefined; } else if(typeof o==='function'){ cb=o; o={}; } return _apiCall('tabs.update',{tabId:id,props:o||{}},cb); },
  remove:function(id,cb){ return _apiCall('tabs.remove',{tabIds:Object.prototype.toString.call(id)==='[object Array]'?id:[id]},cb); },
  reload:function(id,o,cb){ if(typeof id==='function'){cb=id;id=undefined;o={};} else if(typeof id==='object' && id!==null){cb=o;o=id;id=undefined;} else if(typeof o==='function'){cb=o;o={};} return _apiCall('tabs.reload',{tabId:id,props:o||{}},cb); },
  goBack:function(id,cb){ if(typeof id==='function'){cb=id;id=undefined;} return _apiCall('tabs.goBack',{tabId:id},cb); },
  goForward:function(id,cb){ if(typeof id==='function'){cb=id;id=undefined;} return _apiCall('tabs.goForward',{tabId:id},cb); },
  sendMessage:function(id,msg,cb){ return _apiCall('tabs.sendMessage',{tabId:id,message:msg},cb); },
  executeScript:function(id,d,cb){ if(typeof id==='object' && id!==null){cb=d;d=id;id=undefined;} return _apiCall('tabs.executeScript',{tabId:id,details:d||{}},cb); },
  onUpdated:_apiEvent('tabs.onUpdated'), onActivated:_apiEvent('tabs.onActivated'), onRemoved:_apiEvent('tabs.onRemoved'), onCreated:_apiEvent('tabs.onCreated'), onMoved:_apiEvent('tabs.onMoved'), onSelectionChanged:_apiEvent('tabs.onSelectionChanged'), onActiveChanged:_apiEvent('tabs.onActiveChanged'), onHighlightChanged:_apiEvent('tabs.onHighlightChanged'), onHighlighted:_apiEvent('tabs.onHighlighted'), onDetached:_apiEvent('tabs.onDetached'), onAttached:_apiEvent('tabs.onAttached'), onReplaced:_apiEvent('tabs.onReplaced'), onZoomChange:_apiEvent('tabs.onZoomChange')
};
var _windows={
  WINDOW_ID_NONE:-1, WINDOW_ID_CURRENT:-2,
  getAll:function(o,cb){ if(typeof o==='function'){cb=o;o={};} return _apiCall('windows.getAll',{getInfo:o||{}},cb); },
  getCurrent:function(o,cb){ if(typeof o==='function'){cb=o;o={};} return _apiCall('windows.getCurrent',{getInfo:o||{}},cb); },
  getLastFocused:function(o,cb){ if(typeof o==='function'){cb=o;o={};} return _apiCall('windows.getLastFocused',{getInfo:o||{}},cb); },
  get:function(id,o,cb){ if(typeof o==='function'){cb=o;o={};} return _apiCall('windows.get',{windowId:id,getInfo:o||{}},cb); },
  create:function(o,cb){ return _apiCall('windows.create',o||{},cb); },
  update:function(id,o,cb){ return _apiCall('windows.update',{windowId:id,props:o||{}},cb); },
  remove:function(id,cb){ return _apiCall('windows.remove',{windowId:id},cb); },
  onCreated:_apiEvent('windows.onCreated'), onRemoved:_apiEvent('windows.onRemoved'), onFocusChanged:_apiEvent('windows.onFocusChanged')
};
var _scripting={
  executeScript:function(o,cb){ return _apiCall('scripting.executeScript',_scriptInjection(o),cb); },
  insertCSS:function(o,cb){ return _apiCall('scripting.insertCSS',o||{},cb); },
  removeCSS:function(o,cb){ return _apiCall('scripting.removeCSS',o||{},cb); },
  registerContentScripts:function(o,cb){ return _done(cb,undefined); }, updateContentScripts:function(o,cb){ return _done(cb,undefined); }, unregisterContentScripts:function(o,cb){ return _done(cb,undefined); }, getRegisteredContentScripts:function(o,cb){ return _done(cb,[]); }
};
var _dnr={updateDynamicRules:function(o,cb){ return _done(cb,undefined); },getDynamicRules:function(o,cb){ return _done(cb,[]); },updateSessionRules:function(o,cb){ return _done(cb,undefined); },getSessionRules:function(o,cb){ return _done(cb,[]); },getEnabledRulesets:function(o,cb){ return _done(cb,[]); },updateEnabledRulesets:function(o,cb){ return _done(cb,undefined); },testMatchOutcome:function(o,cb){ return _done(cb,{matchedRules:[]}); },isRegexSupported:function(o,cb){ return _done(cb,{isSupported:true}); },onRuleMatchedDebug:_ev()};
var _webRequest=_eventBag(['onBeforeRequest','onBeforeSendHeaders','onSendHeaders','onHeadersReceived','onBeforeRedirect','onCompleted','onErrorOccurred','onAuthRequired','onResponseStarted','onBeforeRedirect']);
_webRequest.handlerBehaviorChanged=function(cb){ return _done(cb,undefined); };
var _privacy={network:{webRTCIPHandlingPolicy:{get:function(d,cb){ return _done(cb,{value:'default',levelOfControl:'controllable_by_this_extension'}); },set:function(d,cb){ return _done(cb,undefined); },clear:function(d,cb){ return _done(cb,undefined); }}}};
var _browsingData={remove:function(o,cb){ return _done(cb,undefined); },removeCookies:function(o,cb){ return _done(cb,undefined); },settings:function(cb){ return _done(cb,{}); }};
var _action={setBadgeText:function(o,cb){ return _done(cb,undefined); },getBadgeText:function(o,cb){ return _done(cb,''); },setBadgeBackgroundColor:function(o,cb){ return _done(cb,undefined); },setBadgeTextColor:function(o,cb){ return _done(cb,undefined); },setIcon:function(o,cb){ return _done(cb,undefined); },setTitle:function(o,cb){ return _done(cb,undefined); },getTitle:function(o,cb){ return _done(cb,(DEEP.manifest.action&&DEEP.manifest.action.default_title)||DEEP.name); },setPopup:function(o,cb){ return _done(cb,undefined); },getPopup:function(o,cb){ return _done(cb,''); },setEnabled:function(o,cb){ return _done(cb,undefined); },onClicked:_ev()};
var _contextMenus={create:function(){},remove:function(){},removeAll:function(cb){ return _done(cb,undefined); },update:function(){},onClicked:_ev()};
var _notifications={create:function(a,b,cb){ return _done(cb,''); },clear:function(a,cb){ return _done(cb,true); },onClicked:_ev(),onClosed:_ev()};
var _webNavigation=_eventBag(['onBeforeNavigate','onCommitted','onCompleted','onErrorOccurred','onHistoryStateUpdated','onReferenceFragmentUpdated']);
var chrome={
  runtime:{ id:DEEP.id, lastError:undefined, getManifest:function(){ return _clone(DEEP.manifest); }, getURL:function(p){ return 'deeptiz://'+DEEP.id+'/'+String(p||'').replace(/^\//,''); }, getPlatformInfo:function(cb){ var info={os:'linux',arch:'x86-64',nacl_arch:'x86-64'}; return _done(cb,info); }, sendMessage:_sendMessage, sendNativeMessage:function(a,m,cb){ return _done(cb,undefined); }, connect:_connect, onMessage:_onMessage, onInstalled:_onInstalled, onStartup:_onStartup, onConnect:_onConnect, onConnectExternal:_ev(), onUpdateAvailable:_onUpdateAvailable, onRestartRequired:_ev(), onSuspend:_ev(), onBrowserUpdateAvailable:_ev(), getContexts:function(f,cb){ return _done(cb,[]); }, setUninstallURL:function(u,cb){ return _done(cb,undefined); }, reload:function(){}, getFrameId:function(){return 0;} },
  storage:{ local:_local, sync:_local, session:_local, onChanged:_storageOnChanged },
  i18n:{ getMessage:_i18nMsg, getUILanguage:function(){ return (typeof navigator!=='undefined'&&navigator.language)?navigator.language:'en-US'; }, getAcceptLanguages:function(cb){ return _done(cb,['en-US']); } },
  proxy:{ settings:_proxySettings, onProxyError:_proxyOnError, onError:_proxyOnError, onRequest:_ev() },
  permissions:_perm,
  management:_mgmt,
  tabs:_tabs,
  windows:_windows,
  alarms:_alarmsApi,
  scripting:_scripting,
  declarativeNetRequest:_dnr,
  webRequest:_webRequest,
  privacy:_privacy,
  browsingData:_browsingData,
  action:_action,
  browserAction:_action,
  contextMenus:_contextMenus,
  notifications:_notifications,
  webNavigation:_webNavigation,
  extension:{ getURL:function(p){ return 'deeptiz://'+DEEP.id+'/'+String(p||'').replace(/^\//,''); }, getManifest:function(){ return _clone(DEEP.manifest); } }
};
try{ if(!window.chrome) window.chrome=chrome; else { Object.keys(chrome).forEach(function(k){ if(!window.chrome[k]) window.chrome[k]=chrome[k]; }); } }catch(e){ window.chrome=chrome; }
window.browser=window.chrome;
var _origFetch=(typeof window.fetch==='function')?window.fetch.bind(window):null;
var _fetchSeq=0; var _fetchPending={};
function _utf8Bytes(str){ try{ if(typeof TextEncoder!=='undefined') return new TextEncoder().encode(String(str)); }catch(e){} var u=unescape(encodeURIComponent(String(str))); var b=new Uint8Array(u.length); for(var i=0;i<u.length;i++) b[i]=u.charCodeAt(i); return b; }
function _bytesToB64(bytes){ var bin=''; var chunk=0x8000; for(var i=0;i<bytes.length;i+=chunk){ bin+=String.fromCharCode.apply(null, bytes.subarray(i, Math.min(i+chunk, bytes.length))); } try{ return btoa(bin); }catch(e){ return ''; } }
function _b64ToBytes(b64){ var bin; try{ bin=atob(b64||''); }catch(e){ bin=''; } var out=new Uint8Array(bin.length); for(var i=0;i<bin.length;i++) out[i]=bin.charCodeAt(i); return out; }
function _headersToObj(h){ var out={}; if(!h) return out; try{ if(typeof h.forEach==='function'){ h.forEach(function(v,k){ out[String(k).toLowerCase()]=String(v); }); } else if(Object.prototype.toString.call(h)==='[object Array]'){ h.forEach(function(p){ if(p&&p.length>=2) out[String(p[0]).toLowerCase()]=String(p[1]); }); } else if(typeof h==='object'){ Object.keys(h).forEach(function(k){ out[String(k).toLowerCase()]=String(h[k]); }); } }catch(e){} return out; }
function _encodeFetchBody(body){ if(body===undefined||body===null) return Promise.resolve(new Uint8Array(0)); if(typeof body==='string') return Promise.resolve(_utf8Bytes(body)); if(typeof URLSearchParams!=='undefined' && body instanceof URLSearchParams) return Promise.resolve(_utf8Bytes(body.toString())); if(body instanceof ArrayBuffer) return Promise.resolve(new Uint8Array(body)); if(ArrayBuffer.isView(body)) return Promise.resolve(new Uint8Array(body.buffer, body.byteOffset, body.byteLength)); if(typeof Blob!=='undefined' && body instanceof Blob) return body.arrayBuffer().then(function(b){ return new Uint8Array(b); }); if(typeof FormData!=='undefined' && body instanceof FormData){ var arr=[]; try{ body.forEach(function(v,k){ arr.push(encodeURIComponent(k)+'='+encodeURIComponent(typeof v==='string'?v:String(v))); }); }catch(e){} return Promise.resolve(_utf8Bytes(arr.join('&'))); } return Promise.resolve(_utf8Bytes(String(body))); }
function _makeHeaders(obj){ var map={}; Object.keys(obj||{}).forEach(function(k){ map[String(k).toLowerCase()]=String(obj[k]); }); return { _map:map, get:function(k){ var v=map[String(k).toLowerCase()]; return v===undefined?null:v; }, has:function(k){ return _has(map,String(k).toLowerCase()); }, forEach:function(cb){ Object.keys(map).forEach(function(k){ try{ cb(map[k],k); }catch(e){} }); }, entries:function(){ var a=Object.keys(map).map(function(k){return [k,map[k]];}); return (typeof Symbol!=='undefined'&&Symbol.iterator&&a[Symbol.iterator])?a[Symbol.iterator]():a; }, keys:function(){ var a=Object.keys(map); return (typeof Symbol!=='undefined'&&Symbol.iterator&&a[Symbol.iterator])?a[Symbol.iterator]():a; }, values:function(){ var a=Object.keys(map).map(function(k){return map[k];}); return (typeof Symbol!=='undefined'&&Symbol.iterator&&a[Symbol.iterator])?a[Symbol.iterator]():a; } }; }
function _makeStream(bytes){ if(typeof ReadableStream!=='undefined'){ try{ return new ReadableStream({ start:function(controller){ if(bytes && bytes.length) controller.enqueue(bytes); controller.close(); } }); }catch(e){} } var done=false; return { getReader:function(){ return { read:function(){ if(done) return Promise.resolve({done:true,value:undefined}); done=true; return Promise.resolve(bytes&&bytes.length?{done:false,value:bytes}:{done:true,value:undefined}); }, cancel:function(){ done=true; return Promise.resolve(); }, releaseLock:function(){} }; } }; }
function _makeResponse(r){ r=r||{}; var bytes=_b64ToBytes(r.bodyBase64||''); var hdrs=_makeHeaders(r.headers||{}); var status=(typeof r.status==='number')?r.status:0; var statusText=String(r.statusText||''); var bodyUsed=false; var usedCount=0; var resp={ ok:(status>=200&&status<300), status:status, statusText:statusText, url:String(r.url||''), redirected:false, type:'basic', headers:hdrs, get bodyUsed(){ return bodyUsed; }, body:null, text:function(){ if(usedCount>0) return Promise.reject(new TypeError('Body has already been consumed.')); usedCount++; bodyUsed=true; var s=''; try{ if(typeof TextDecoder!=='undefined') s=new TextDecoder('utf-8').decode(bytes); else { var bin=''; for(var i=0;i<bytes.length;i++) bin+=String.fromCharCode(bytes[i]); try{ s=decodeURIComponent(escape(bin)); }catch(_){ s=bin; } } }catch(e){ for(var i=0;i<bytes.length;i++) s+=String.fromCharCode(bytes[i]); } return Promise.resolve(s); }, json:function(){ return resp.text().then(function(t){ return JSON.parse(t); }); }, arrayBuffer:function(){ if(usedCount>0) return Promise.reject(new TypeError('Body has already been consumed.')); usedCount++; bodyUsed=true; var copy=new Uint8Array(bytes.length); copy.set(bytes); return Promise.resolve(copy.buffer); }, blob:function(){ if(usedCount>0) return Promise.reject(new TypeError('Body has already been consumed.')); usedCount++; bodyUsed=true; return Promise.resolve(new Blob([bytes],{type:hdrs.get('content-type')||''})); }, clone:function(){ return _makeResponse(r); } }; resp.body=_makeStream(bytes); return resp; }
window.__dtFetchReply=function(reqId,result){ var p=_fetchPending[reqId]; if(!p) return; delete _fetchPending[reqId]; if(p.settled) return; p.settled=true; if(p.signal && p.onAbort){ try{ p.signal.removeEventListener('abort', p.onAbort); }catch(e){} } var r=result||{}; if(r.error && !r.status){ try{ p.reject(new TypeError('Failed to fetch: '+String(r.error))); }catch(e){} return; } try{ p.resolve(_makeResponse(r)); }catch(e){ try{ p.reject(e); }catch(_){} } };
function _nativeHostPermission(raw){ try { var u=new URL(raw), p=(DEEP.manifest.permissions||[]).concat(DEEP.manifest.host_permissions||[]); return p.some(function(v){ if(v==='<all_urls>')return true; var m=/^(\*|https?):\/\/([^/]+)\/.*$/.exec(v); if(!m||(m[1]!=='*'&&m[1]+':'!==u.protocol))return false; var h=m[2].toLowerCase(),a=u.hostname.toLowerCase(); return h==='*'||a===h||(h.indexOf('*.')===0&&(a===h.slice(2)||a.endsWith(h.slice(1)))); }); }catch(e){return false;} }
window.fetch=function(input, init){ init=init||{}; var rawUrl=(typeof input==='string')?input:((input&&typeof input.url==='string')?input.url:String(input)); var url=rawUrl; try{ url=new URL(rawUrl, location.href).href; }catch(e){} if(!/^https?:/i.test(url)||!_nativeHostPermission(url)){ if(_origFetch) return _origFetch(input, init); return Promise.reject(new TypeError('Failed to fetch')); } var method=String(init.method || (input&&input.method) || 'GET').toUpperCase(); var headers=_headersToObj(init.headers || (input&&input.headers)); var signal=init.signal || (input&&input.signal) || null; if(signal && signal.aborted){ var ae; try{ ae=new DOMException('The operation was aborted.','AbortError'); }catch(e){ ae=new Error('AbortError'); ae.name='AbortError'; } return Promise.reject(ae); } var body=init.body; return _encodeFetchBody(body).then(function(bodyBytes){ var bodyB64=_bytesToB64(bodyBytes); var reqId='f'+(++_fetchSeq)+'_'+Date.now()+'_'+Math.random().toString(36).slice(2); return new Promise(function(resolve,reject){ var entry={ settled:false, resolve:resolve, reject:reject, signal:signal, onAbort:null }; function finishAbort(){ if(entry.settled) return; entry.settled=true; delete _fetchPending[reqId]; try{ _emit('__DT_EXT_FETCH_ABORT__',{id:DEEP.id,reqId:reqId}); }catch(e){} var err; try{ err=new DOMException('The operation was aborted.','AbortError'); }catch(e){ err=new Error('AbortError'); err.name='AbortError'; } try{ reject(err); }catch(e){} } entry.onAbort=finishAbort; _fetchPending[reqId]=entry; if(signal){ try{ signal.addEventListener('abort', finishAbort, {once:true}); }catch(e){} if(signal.aborted){ finishAbort(); return; } } try{ _emit('__DT_EXT_FETCH__',{id:DEEP.id,reqId:reqId,url:url,method:method,headers:headers,bodyBase64:bodyB64}); }catch(e){ delete _fetchPending[reqId]; entry.settled=true; reject(e); } }); }); };
})();
)DTJS");
    script.replace(QStringLiteral("@@ID@@"), jsQuote(id));
    script.replace(QStringLiteral("@@NAME@@"), jsQuote(info.name));
    script.replace(QStringLiteral("@@MANIFEST@@"), QString::fromUtf8(manifestJson));
    script.replace(QStringLiteral("@@STORE@@"), QString::fromUtf8(storageJson));
    script.replace(QStringLiteral("@@TOKEN@@"), jsQuote(m_storageToken));
    script.replace(QStringLiteral("@@MESSAGES@@"), QString::fromUtf8(messagesJson));
    return script;
}
