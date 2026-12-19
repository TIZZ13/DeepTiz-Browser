#pragma once

#include <QColor>
#include <QObject>
#include <QVariantMap>

class Settings;

struct ThemeColors {
    QColor bgDeep;
    QColor bgBase;
    QColor surface;
    QColor surfaceAlt;
    QColor text;
    QColor muted;
    QColor faint;
    QColor border;
    QColor accent;
    QColor accentHover;
    QColor accentSoft;
    QColor danger;
    QColor success;
    bool compact = false;
    bool animations = true;
    bool blur = true;
    bool typingAnimation = true;
    QString typingStyle = QStringLiteral("rise");
    QString uiFont = QStringLiteral("inter");
};

class Theme : public QObject
{
    Q_OBJECT
public:
    explicit Theme(Settings* settings, QObject* parent = nullptr);

    void reload();
    const ThemeColors& colors() const { return m_c; }
    QColor accent() const { return m_c.accent; }
    bool animations() const { return m_c.animations; }
    bool typingAnimation() const { return m_c.typingAnimation; }
    QString typingStyle() const { return m_c.typingStyle; }
    bool compact() const { return m_c.compact; }
    bool blurEnabled() const { return m_c.blur; }
    QVariantMap toMap() const;
    QString qss() const;

    static QStringList presetIds();
    static QString presetTitle(const QString& id);
    static QString wallpaperFor(const QString& themeId);
    static QStringList accentList();
    static QString accentTitle(const QString& hex);

signals:
    void changed();

private:
    static void loadPreset(const QString& id, ThemeColors& c);

    Settings* m_settings = nullptr;
    ThemeColors m_c;
};
