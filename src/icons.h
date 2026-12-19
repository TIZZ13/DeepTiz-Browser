#pragma once

#include <QColor>
#include <QIcon>
#include <QPixmap>
#include <QString>

namespace Icons {
QPixmap pixmap(const QString& name, int size, const QColor& color, qreal dpr = 0.0);
QIcon icon(const QString& name, const QColor& normal, const QColor& active, int size = 18);
}
