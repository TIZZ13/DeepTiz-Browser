#include "icons.h"

#include <QFile>
#include <QGuiApplication>
#include <QCache>
#include <QPainter>
#include <QSvgRenderer>

namespace Icons {

QPixmap pixmap(const QString& name, int size, const QColor& color, qreal dpr)
{
    if (dpr <= 0.0) dpr = qGuiApp ? qGuiApp->devicePixelRatio() : 1.0;
    if (dpr <= 0.0) dpr = 1.0;
    // Animation colours and different themes/DPI previously accumulated
    // forever. Bound only this reproducible icon cache; QPixmap's shared
    // copies held by live widgets remain valid after LRU eviction.
    static QCache<QString,QPixmap> cache(8*1024*1024);
    const QString key = name + QLatin1Char('|') + QString::number(size) + QLatin1Char('|')
                        + color.name(QColor::HexArgb) + QLatin1Char('|') + QString::number(dpr, 'f', 2);
    if (const auto* hit=cache.object(key))return *hit;

    QFile f(QStringLiteral(":/icons/%1.svg").arg(name));
    QPixmap pm;
    if (!f.open(QIODevice::ReadOnly)) return pm;
    QByteArray svg = f.readAll();
    svg.replace("currentColor", color.name(QColor::HexRgb).toLatin1());

    const int px = qMax(1, qRound(size * dpr));
    pm = QPixmap(px, px);
    pm.fill(Qt::transparent);
    QSvgRenderer renderer(svg);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    renderer.render(&p, QRectF(0, 0, px, px));
    p.end();
    pm.setDevicePixelRatio(dpr);
    const qsizetype cost=qsizetype(pm.width())*pm.height()*qMax(1,pm.depth()/8)
                        + key.size()*qsizetype(sizeof(QChar)) + 128;
    cache.insert(key,new QPixmap(pm),cost);
    return pm;
}

QIcon icon(const QString& name, const QColor& normal, const QColor& active, int size)
{
    QIcon ic;
    ic.addPixmap(pixmap(name, size, normal), QIcon::Normal, QIcon::Off);
    ic.addPixmap(pixmap(name, size, active), QIcon::Normal, QIcon::On);
    ic.addPixmap(pixmap(name, size, active), QIcon::Active, QIcon::Off);
    ic.addPixmap(pixmap(name, size, active), QIcon::Active, QIcon::On);
    ic.addPixmap(pixmap(name, size, active), QIcon::Selected, QIcon::On);
    QColor disabled = normal;
    disabled.setAlpha(100);
    ic.addPixmap(pixmap(name, size, disabled), QIcon::Disabled, QIcon::Off);
    return ic;
}

} // namespace Icons
