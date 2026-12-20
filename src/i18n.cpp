#include "i18n.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

namespace {

struct Store {
    bool loaded = false;
    QString defaultLang = QStringLiteral("en");
    QString lang = QStringLiteral("en");
    QString loadedLang;
    QJsonArray languages;
    QHash<QString, QString> current;
    QSet<QString> codes;
};

Store& store()
{
    static Store s;
    return s;
}

// Загружает словарь только для одного языка и сразу отпускает JSON-документ,
// чтобы не держать в памяти переводы всех 28 языков.
void loadDictionary(Store& s, const QString& lang)
{
    s.current.clear();
    s.loadedLang.clear();
    if (lang == QLatin1String("ru")) {
        // Русский источник — возвращаем исходные строки без словаря.
        s.loadedLang = lang;
        return;
    }
    QFile f(QStringLiteral(":/i18n/%1.json").arg(lang));
    if (!f.open(QIODevice::ReadOnly)) return;
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) return;
    const QJsonObject cur = doc.object();
    for (auto it = cur.constBegin(); it != cur.constEnd(); ++it) {
        const QString tr = it.value().toString();
        if (!tr.isEmpty()) s.current.insert(it.key(), tr);
    }
    s.loadedLang = lang;
}

} // namespace

void I18n::loadIfNeeded()
{
    Store& s = store();
    if (s.loaded) return;
    s.loaded = true;
    QFile f(QStringLiteral(":/i18n/meta.json"));
    if (!f.open(QIODevice::ReadOnly)) return;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) return;
    const QJsonObject meta = doc.object();
    s.defaultLang = meta.value(QStringLiteral("default")).toString(QStringLiteral("en"));
    s.languages = meta.value(QStringLiteral("languages")).toArray();
    for (const QJsonValue& v : s.languages) {
        const QString code = v.toObject().value(QStringLiteral("code")).toString();
        if (!code.isEmpty()) s.codes.insert(code);
    }
    s.lang = s.defaultLang;
    loadDictionary(s, s.lang);
}

void I18n::ensureLoaded()
{
    loadIfNeeded();
}

QString I18n::defaultLanguage()
{
    loadIfNeeded();
    return store().defaultLang;
}

QString I18n::language()
{
    loadIfNeeded();
    return store().lang;
}

void I18n::setLanguage(const QString& code)
{
    loadIfNeeded();
    Store& s = store();
    QString next = code.trimmed().toLower();
    if (!s.codes.contains(next)) next = s.defaultLang;
    if (s.lang == next && s.loadedLang == next) return;
    s.lang = next;
    loadDictionary(s, next);
}

QString I18n::t(const QString& source)
{
    loadIfNeeded();
    Store& s = store();
    if (s.lang == QLatin1String("ru")) return source;
    auto it = s.current.constFind(source);
    if (it != s.current.constEnd() && !it.value().isEmpty()) return it.value();
    const QString simplified = source.simplified();
    if (simplified != source) {
        it = s.current.constFind(simplified);
        if (it != s.current.constEnd() && !it.value().isEmpty()) return it.value();
    }
    return source;
}

bool I18n::isLanguage(const QString& code)
{
    loadIfNeeded();
    return store().codes.contains(code.trimmed().toLower());
}

QString I18n::nativeName(const QString& code)
{
    loadIfNeeded();
    for (const QJsonValue& v : store().languages) {
        const QJsonObject o = v.toObject();
        if (o.value(QStringLiteral("code")).toString() == code) return o.value(QStringLiteral("native")).toString();
    }
    return code;
}

QStringList I18n::codes()
{
    loadIfNeeded();
    QStringList out;
    for (const QJsonValue& v : store().languages) out << v.toObject().value(QStringLiteral("code")).toString();
    return out;
}

QVariantList I18n::languages()
{
    loadIfNeeded();
    return store().languages.toVariantList();
}
