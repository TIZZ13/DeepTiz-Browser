#include "fonts.h"

#include <QFile>
#include <QFontDatabase>
#include <QHash>
#include "i18n.h"

namespace {

const QList<FontChoice>& registry()
{
    static const QList<FontChoice> list = {
        { QStringLiteral("inter"), QStringLiteral("DeepTiz"),
          I18n::t(QStringLiteral("Фирменный шрифт браузера — Inter")), I18n::t(QStringLiteral("Базовый")),
          { QStringLiteral("Inter-Regular.ttf"), QStringLiteral("Inter-Medium.ttf"), QStringLiteral("Inter-SemiBold.ttf") }, false },
        { QStringLiteral("terraria"), QStringLiteral("Terraria"),
          I18n::t(QStringLiteral("Как в Terraria и моде Яндекс Музыки · Andy Bold")), I18n::t(QStringLiteral("Игровой")),
          { QStringLiteral("terraria.ttf") }, false },
        { QStringLiteral("minecraft"), QStringLiteral("Minecraft"),
          I18n::t(QStringLiteral("Пиксельный Minecraft Rus — как в игре")), I18n::t(QStringLiteral("Игровой")),
          { QStringLiteral("minecraft.ttf") }, false },
        { QStringLiteral("jetbrains"), QStringLiteral("JetBrains Mono"),
          I18n::t(QStringLiteral("Моноширинный для кода и терминалов")), I18n::t(QStringLiteral("Техно")),
          { QStringLiteral("jetbrains.ttf") }, false },
        { QStringLiteral("unbounded"), QStringLiteral("Unbounded"),
          I18n::t(QStringLiteral("Футуристичный широкий дисплей")), I18n::t(QStringLiteral("Дисплейный")),
          { QStringLiteral("unbounded.ttf") }, false },
        { QStringLiteral("russo"), QStringLiteral("Russo One"),
          I18n::t(QStringLiteral("Техно-плакат, мощные заголовки")), I18n::t(QStringLiteral("Дисплейный")),
          { QStringLiteral("russo.ttf") }, false },
        { QStringLiteral("play"), QStringLiteral("Play"),
          I18n::t(QStringLiteral("Современный геометричный без засечек")), I18n::t(QStringLiteral("Чистый")),
          { QStringLiteral("play.ttf") }, true },
        { QStringLiteral("comfortaa"), QStringLiteral("Comfortaa"),
          I18n::t(QStringLiteral("Мягкий округлый и дружелюбный")), I18n::t(QStringLiteral("Округлый")),
          { QStringLiteral("comfortaa.ttf") }, false },
        { QStringLiteral("caveat"), QStringLiteral("Caveat"),
          I18n::t(QStringLiteral("Рукописный от руки, лёгкий")), I18n::t(QStringLiteral("Рукописный")),
          { QStringLiteral("caveat.ttf") }, false },
        { QStringLiteral("pacifico"), QStringLiteral("Pacifico"),
          I18n::t(QStringLiteral("Кисть и леттеринг, тёплый ретро-вайб")), I18n::t(QStringLiteral("Рукописный")),
          { QStringLiteral("pacifico.ttf") }, false },
        { QStringLiteral("lobster"), QStringLiteral("Lobster"),
          I18n::t(QStringLiteral("Жирный скрипт для акцентов")), I18n::t(QStringLiteral("Рукописный")),
          { QStringLiteral("lobster.ttf") }, false },
        { QStringLiteral("oswald"), QStringLiteral("Oswald"),
          I18n::t(QStringLiteral("Узкий газетный, экономит место")), I18n::t(QStringLiteral("Акцидентный")),
          { QStringLiteral("oswald.ttf") }, false },
        { QStringLiteral("philosopher"), QStringLiteral("Philosopher"),
          I18n::t(QStringLiteral("Элегантный с лёгкими засечками")), I18n::t(QStringLiteral("С засечками")),
          { QStringLiteral("philosopher.ttf"), QStringLiteral("philosopher-bold.ttf") }, true },
        { QStringLiteral("lora"), QStringLiteral("Lora"),
          I18n::t(QStringLiteral("Книжная антиква для чтения")), I18n::t(QStringLiteral("С засечками")),
          { QStringLiteral("lora.ttf") }, false },
        { QStringLiteral("handjet"), QStringLiteral("Handjet"),
          I18n::t(QStringLiteral("Пиксельно-цифровой дисплей")), I18n::t(QStringLiteral("Пиксельный")),
          { QStringLiteral("handjet.ttf") }, false },
        { QStringLiteral("pressstart"), QStringLiteral("Press Start 2P"),
          I18n::t(QStringLiteral("Ретро-игра 8 бит, очень компактный")), I18n::t(QStringLiteral("Пиксельный")),
          { QStringLiteral("pressstart.ttf") }, false },
        { QStringLiteral("pixelify"), QStringLiteral("Pixelify Sans"),
          I18n::t(QStringLiteral("Пиксельный, но мягкий и округлый")), I18n::t(QStringLiteral("Пиксельный")),
          { QStringLiteral("pixelify.ttf") }, false }
    };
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
    return registry();
}

const FontChoice* Fonts::find(const QString& id)
{
    for (const FontChoice& c : registry()) {
        if (c.id == id) return &c;
    }
    return nullptr;
}

QStringList Fonts::ids()
{
    QStringList out;
    for (const FontChoice& c : registry()) out << c.id;
    return out;
}

QString Fonts::normalizeId(const QString& id)
{
    return find(id) ? id : QStringLiteral("inter");
}

namespace {
void ensureFontRegistered(const QString& idIn)
{
    const QString id = Fonts::normalizeId(idIn);
    if (families().contains(id)) return;
    // Mark early so recursive lookups cannot loop.
    families().insert(id, QString());
    const FontChoice* c = Fonts::find(id);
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
              : c->title;
    }
    families().insert(id, fam);
}
} // namespace

void Fonts::ensureLoaded()
{
    for (const FontChoice& c : registry()) ensureFontRegistered(c.id);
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
