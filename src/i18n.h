#pragma once

#include <QHash>
#include <QString>
#include <QStringList>
#include <QVariantList>

/*
 * Простая i18n-система: ключ — русская исходная строка, переводы лежат
 * в resources/i18n/<lang>.json (28 языков, словарь грузится по одному).
 * Язык по умолчанию — английский.
 */
class I18n
{
public:
    static void ensureLoaded();
    static void setLanguage(const QString& code);
    static QString language();
    static QString defaultLanguage();
    static QString firstRunLanguage(const QStringList& uiLanguages);
    static QString systemLanguage();
    static QString t(const QString& source);
    static bool isLanguage(const QString& code);
    static QString nativeName(const QString& code);
    static QStringList codes();
    static QVariantList languages();

private:
    static void loadIfNeeded();
};
