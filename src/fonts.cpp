#include "fonts.h"

#include <QFile>
#include <QFontDatabase>
#include <QHash>
#include "i18n.h"

namespace {

const QList<FontChoice>& rawRegistry()
{
    static const QList<FontChoice> list = {
        { QStringLiteral("inter"), QStringLiteral("DeepTiz"),
          QStringLiteral("Фирменный шрифт браузера — Inter"), QStringLiteral("Базовый"),
          { QStringLiteral("Inter-Regular.ttf"), QStringLiteral("Inter-Medium.ttf"), QStringLiteral("Inter-SemiBold.ttf") }, false },
        { QStringLiteral("terraria"), QStringLiteral("Terraria"),
          QStringLiteral("Как в Terraria и моде Яндекс Музыки · Andy Bold"), QStringLiteral("Игровой"),
          { QStringLiteral("terraria.ttf") }, false },
        { QStringLiteral("minecraft"), QStringLiteral("Minecraft"),
          QStringLiteral("Пиксельный Minecraft Rus — как в игре"), QStringLiteral("Игровой"),
          { QStringLiteral("minecraft.ttf") }, false },
        { QStringLiteral("jetbrains"), QStringLiteral("JetBrains Mono"),
          QStringLiteral("Моноширинный для кода и терминалов"), QStringLiteral("Техно"),
          { QStringLiteral("jetbrains.ttf") }, false },
        { QStringLiteral("unbounded"), QStringLiteral("Unbounded"),
          QStringLiteral("Футуристичный широкий дисплей"), QStringLiteral("Дисплейный"),
          { QStringLiteral("unbounded.ttf") }, false },
        { QStringLiteral("russo"), QStringLiteral("Russo One"),
          QStringLiteral("Техно-плакат, мощные заголовки"), QStringLiteral("Дисплейный"),
          { QStringLiteral("russo.ttf") }, false },
        { QStringLiteral("play"), QStringLiteral("Play"),
          QStringLiteral("Современный геометричный без засечек"), QStringLiteral("Чистый"),
          { QStringLiteral("play.ttf") }, true },
        { QStringLiteral("comfortaa"), QStringLiteral("Comfortaa"),
          QStringLiteral("Мягкий округлый и дружелюбный"), QStringLiteral("Округлый"),
          { QStringLiteral("comfortaa.ttf") }, false },
        { QStringLiteral("caveat"), QStringLiteral("Caveat"),
          QStringLiteral("Рукописный от руки, лёгкий"), QStringLiteral("Рукописный"),
          { QStringLiteral("caveat.ttf") }, false },
        { QStringLiteral("pacifico"), QStringLiteral("Pacifico"),
          QStringLiteral("Кисть и леттеринг, тёплый ретро-вайб"), QStringLiteral("Рукописный"),
          { QStringLiteral("pacifico.ttf") }, false },
        { QStringLiteral("lobster"), QStringLiteral("Lobster"),
          QStringLiteral("Жирный скрипт для акцентов"), QStringLiteral("Рукописный"),
          { QStringLiteral("lobster.ttf") }, false },
        { QStringLiteral("oswald"), QStringLiteral("Oswald"),
          QStringLiteral("Узкий газетный, экономит место"), QStringLiteral("Акцидентный"),
          { QStringLiteral("oswald.ttf") }, false },
        { QStringLiteral("philosopher"), QStringLiteral("Philosopher"),
          QStringLiteral("Элегантный с лёгкими засечками"), QStringLiteral("С засечками"),
          { QStringLiteral("philosopher.ttf"), QStringLiteral("philosopher-bold.ttf") }, true },
        { QStringLiteral("lora"), QStringLiteral("Lora"),
          QStringLiteral("Книжная антиква для чтения"), QStringLiteral("С засечками"),
          { QStringLiteral("lora.ttf") }, false },
        { QStringLiteral("handjet"), QStringLiteral("Handjet"),
          QStringLiteral("Пиксельно-цифровой дисплей"), QStringLiteral("Пиксельный"),
          { QStringLiteral("handjet.ttf") }, false },
        { QStringLiteral("pressstart"), QStringLiteral("Press Start 2P"),
          QStringLiteral("Ретро-игра 8 бит, очень компактный"), QStringLiteral("Пиксельный"),
          { QStringLiteral("pressstart.ttf") }, false },
        { QStringLiteral("pixelify"), QStringLiteral("Pixelify Sans"),
          QStringLiteral("Пиксельный, но мягкий и округлый"), QStringLiteral("Пиксельный"),
          { QStringLiteral("pixelify.ttf") }, false }
    };
    return list;
}

const FontChoice* findRaw(const QString& id)
{
    for (const FontChoice& c : rawRegistry()) {
        if (c.id == id) return &c;
    }
    return nullptr;
}

// Переводы названий/описаний нужны только интерфейсу настроек, поэтому
// не загружаем словарь i18n при простой проверке id шрифта на старте.
const QList<FontChoice>& translatedRegistry()
{
    static QList<FontChoice> list;
    if (list.isEmpty()) {
        const QList<FontChoice>& raw = rawRegistry();
        list.reserve(raw.size());
        for (const FontChoice& r : raw) {
            FontChoice c = r;
            c.title = I18n::t(r.title);
            c.desc = I18n::t(r.desc);
            c.group = I18n::t(r.group);
            list.append(c);
        }
    }
    return list;
}

QHash<QString, QString>& families()
{
    static QHash<QString, QString> map;
    return map;
}

} // namespace

const QList<FontChoice>& Fonts::choices()
{
    return translatedRegistry();
}

const FontChoice* Fonts::find(const QString& id)
{
    for (const FontChoice& c : translatedRegistry()) {
        if (c.id == id) return &c;
    }
    return nullptr;
}

QStringList Fonts::ids()
{
    QStringList out;
    for (const FontChoice& c : rawRegistry()) out << c.id;
    return out;
}

QString Fonts::normalizeId(const QString& id)
{
    return findRaw(id) ? id : QStringLiteral("inter");
}

namespace {
void ensureFontRegistered(const QString& idIn)
{
    const QString id = Fonts::normalizeId(idIn);
    if (families().contains(id)) return;
    // Mark early so recursive lookups cannot loop.
    families().insert(id, QString());
    const FontChoice* c = findRaw(id);
    if (!c) { families().insert(id, QStringLiteral("Inter")); return; }
    QString fam;
    for (const QString& fn : c->files) {
        const int fid = QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/%1").arg(fn));
        if (fid < 0) continue;
        if (fam.isEmpty()) {
            const QStringList fams = QFontDatabase::applicationFontFamilies(fid);
            if (!fams.isEmpty()) fam = fams.first();
        }
    }
    if (fam.isEmpty()) {
        fam = (c->id == QLatin1String("inter")) ? QStringLiteral("Inter")
              : (c->id == QLatin1String("terraria")) ? QStringLiteral("Andy")
              : (c->id == QLatin1String("minecraft")) ? QStringLiteral("Minecraft Rus")
              : I18n::t(c->title);
    }
    families().insert(id, fam);
}
} // namespace

void Fonts::ensureLoaded()
{
    for (const FontChoice& c : rawRegistry()) ensureFontRegistered(c.id);
}

QString Fonts::family(const QString& id)
{
    const QString norm = normalizeId(id);
    ensureFontRegistered(norm);
    const QString fam = families().value(norm);
    return fam.isEmpty() ? QStringLiteral("Inter") : fam;
}

QString Fonts::cssFamily(const QString& id)
{
    const QString norm = normalizeId(id);
    if (norm == QLatin1String("inter")) return QStringLiteral("Inter");
    return QStringLiteral("DT-%1").arg(norm);
}

QFont Fonts::makeFont(const QString& id, int pixelSize)
{
    QFont f(family(id));
    if (pixelSize > 0) f.setPixelSize(pixelSize);
    f.setHintingPreference(QFont::PreferNoHinting);
    return f;
}

QByteArray Fonts::resourceBytes(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return f.readAll();
}

QByteArray Fonts::webFontData(const QString& id)
{
    const QString norm = normalizeId(id);
    if (norm == QLatin1String("inter")) return {};
    const QString path = (norm == QLatin1String("terraria")) ? QStringLiteral(":/fonts/terraria.woff2")
                        : (norm == QLatin1String("minecraft")) ? QStringLiteral(":/fonts/minecraft.woff2")
                        : QStringLiteral(":/fonts/%1.woff2").arg(norm);
    return resourceBytes(path);
}
