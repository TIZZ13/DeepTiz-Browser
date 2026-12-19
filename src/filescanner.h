#pragma once

#include <QString>
#include <QStringList>

/*
 * Локальная эвристическая проверка скачанных файлов.
 * QtWebEngine не предоставляет облачный API Google Safe Browsing, поэтому
 * проверка выполняется на устройстве: расширение и двойные расширения,
 * сигнатуры PE/ELF/Mach-O, несоответствие типа файла расширению, макросы
 * Office (OLE2/OOXML), активное содержимое PDF, опасные скрипты и ссылки.
 */
namespace FileScan {

enum Level {
    Clean = 0,
    Suspicious = 1,
    Dangerous = 2
};

struct Result {
    int level = Clean;
    QString summary;
    QStringList details;
};

Result scanFile(const QString& path, const QString& fileName, const QString& mime);

QString statusKey(int scanState);
QString statusLabel(int scanState);
int levelFromState(int scanState);

} // namespace FileScan
