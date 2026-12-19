#pragma once

#include <QElapsedTimer>
#include <QPixmap>
#include <QTimer>
#include <QWidget>

class Theme;

/*
 * Заставка при запуске браузера: логотип, приветствие по времени суток
 * и плавное появление/растворение. Закрывается по клику/Esc.
 */
class SplashOverlay : public QWidget
{
    Q_OBJECT
public:
    explicit SplashOverlay(Theme* theme, const QString& logoPath, QWidget* parent = nullptr);

    void start();
    void skip();
    bool isActive() const { return isVisible() && !m_finished; }
    static QString greetingForHour(int hour);

signals:
    void finished();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    void tick();
    void finishNow();

    Theme* m_theme = nullptr;
    QPixmap m_logo;
    QTimer* m_timer = nullptr;
    QElapsedTimer m_clock;
    double m_t = 0.0;
    double m_staticElapsed = 0.0;
    bool m_finished = false;
    bool m_animations = true;
};
