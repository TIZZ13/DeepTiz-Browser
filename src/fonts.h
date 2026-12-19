#pragma once

#include <QFont>
#include <QList>
#include <QString>
#include <QStringList>

struct FontChoice {
    QString id;
    QString title;
    QString desc;
    QString group;
    QStringList files; // пути внутри :/fonts/
    bool hasBold = false;
};

/*
 * Реестр шрифтов DeepTiz: общий для Qt-интерфейса, внутренних страниц
 * и внедрения в сайты. Terraria (Andy Bold) и Minecraft (Minecraft Rus)
 * взяты из мода Yandex Music Mod, остальные — открытые шрифты OFL.
 */
class Fonts
{
public:
    static void ensureLoaded();
    static const QList<FontChoice>& choices();
    static const FontChoice* find(const QString& id);
    static QStringList ids();
    static QString normalizeId(const QString& id);
    static QString family(const QString& id);      // семейство в Qt
    static QString cssFamily(const QString& id);   // алиас @font-face для страниц
    static QFont makeFont(const QString& id, int pixelSize = -1);
    static QByteArray webFontData(const QString& id); // woff2 для FontFace API
    static QByteArray resourceBytes(const QString& path);
};
