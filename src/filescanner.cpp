#include "filescanner.h"

#include <QFile>
#include <QFileInfo>
#include <QSet>
#include "i18n.h"

namespace {

QString extOf(const QString& name)
{
    const int dot = name.lastIndexOf(QLatin1Char('.'));
    if (dot <= 0 || dot == name.size() - 1) return {};
    return name.mid(dot + 1).toLower();
}

QStringList suffixesOf(const QString& name)
{
    QStringList out;
    QString s = name.toLower();
    int dot = s.indexOf(QLatin1Char('.'));
    while (dot >= 0 && dot < s.size() - 1) {
        const int next = s.indexOf(QLatin1Char('.'), dot + 1);
        const QString part = next < 0 ? s.mid(dot + 1) : s.mid(dot + 1, next - dot - 1);
        if (!part.isEmpty()) out << part;
        if (next < 0) break;
        dot = next;
    }
    return out;
}

bool containsAny(const QByteArray& data, std::initializer_list<const char*> needles)
{
    for (const char* n : needles) {
        if (data.contains(n)) return true;
    }
    return false;
}

// Имена потоков/хранилищ в OLE2 (CFB) записаны в UTF-16LE. Проверяем именно
// их, а не произвольный текст документа, иначе обычный .doc со словом "VBA"
// в тексте получал бы ложную тревогу.
bool containsUtf16(const QByteArray& data, const char* ascii)
{
    QByteArray needle;
    for (; *ascii; ++ascii) {
        needle.append(*ascii);
        needle.append('\0');
    }
    return data.contains(needle);
}

} // namespace

namespace FileScan {

Result scanFile(const QString& path, const QString& fileName, const QString& mime)
{
    Result r;
    QString name = fileName;
    if (name.isEmpty()) name = QFileInfo(path).fileName();
    const QString ext = extOf(name);
    const QStringList parts = suffixesOf(name);

    QFileInfo fi(path);
    if (!fi.exists() || !fi.isFile()) {
        r.level = Suspicious;
        r.summary = I18n::t(QStringLiteral("Файл не найден для проверки"));
        return r;
    }

    const qint64 size = fi.size();
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        r.level = Suspicious;
        r.summary = I18n::t(QStringLiteral("Не удалось открыть файл для проверки"));
        return r;
    }
    constexpr qint64 kMaxScan = 64 * 1024 * 1024;
    QByteArray data = f.read(qMin(size, kMaxScan));
    f.close();

    static const QSet<QString> executableExt = {
        QStringLiteral("exe"), QStringLiteral("msi"), QStringLiteral("msp"), QStringLiteral("scr"),
        QStringLiteral("com"), QStringLiteral("pif"), QStringLiteral("cpl"), QStringLiteral("dll"),
        QStringLiteral("sys"), QStringLiteral("ocx"), QStringLiteral("drv"), QStringLiteral("apk"),
        QStringLiteral("appimage"), QStringLiteral("elf"), QStringLiteral("dmg"), QStringLiteral("pkg"),
        QStringLiteral("deb"), QStringLiteral("rpm"), QStringLiteral("run"), QStringLiteral("bin")
    };
    static const QSet<QString> scriptExt = {
        QStringLiteral("bat"), QStringLiteral("cmd"), QStringLiteral("ps1"), QStringLiteral("ps2"),
        QStringLiteral("vbs"), QStringLiteral("vbe"), QStringLiteral("js"), QStringLiteral("jse"),
        QStringLiteral("wsf"), QStringLiteral("wsh"), QStringLiteral("hta"), QStringLiteral("jar"),
        QStringLiteral("lnk"), QStringLiteral("reg"), QStringLiteral("sh"), QStringLiteral("bash"),
        QStringLiteral("zsh"), QStringLiteral("desktop"), QStringLiteral("scf"), QStringLiteral("inf")
    };
    static const QSet<QString> macroExt = {
        QStringLiteral("docm"), QStringLiteral("xlsm"), QStringLiteral("pptm"),
        QStringLiteral("dotm"), QStringLiteral("xltm"), QStringLiteral("potm"),
        QStringLiteral("xlam"), QStringLiteral("xlsb")
    };
    static const QSet<QString> officeExt = {
        QStringLiteral("doc"), QStringLiteral("docx"), QStringLiteral("xls"), QStringLiteral("xlsx"),
        QStringLiteral("ppt"), QStringLiteral("pptx"), QStringLiteral("odt"), QStringLiteral("ods"),
        QStringLiteral("odp"), QStringLiteral("rtf")
    };
    static const QSet<QString> archiveExt = {
        QStringLiteral("zip"), QStringLiteral("rar"), QStringLiteral("7z"), QStringLiteral("gz"),
        QStringLiteral("bz2"), QStringLiteral("xz"), QStringLiteral("tar"), QStringLiteral("iso"),
        QStringLiteral("img"), QStringLiteral("vhd"), QStringLiteral("vhdx")
    };

    bool dangerous = false;
    bool suspicious = false;
    QStringList details;

    auto addDanger = [&](const QString& s) { dangerous = true; details << s; };
    auto addWarn = [&](const QString& s) { suspicious = true; details << s; };

    // Тестовая сигнатура EICAR — безопасный способ проверить работу сканера.
    if (data.contains("EICAR-STANDARD-ANTIVIRUS-TEST-FILE")) {
        addDanger(I18n::t(QStringLiteral("Найдена тестовая сигнатура EICAR")));
    }

    // Двойное расширение: документ/картинка + исполняемый или скриптовый файл.
    if (parts.size() >= 2) {
        const QString last = parts.last();
        const QString prev = parts.at(parts.size() - 2);
        if ((executableExt.contains(last) || scriptExt.contains(last))
            && (officeExt.contains(prev) || prev == QLatin1String("pdf")
                || prev == QLatin1String("jpg") || prev == QLatin1String("jpeg")
                || prev == QLatin1String("png") || prev == QLatin1String("txt")
                || prev == QLatin1String("mp3") || prev == QLatin1String("mp4")
                || prev == QLatin1String("webp") || prev == QLatin1String("gif")
                || archiveExt.contains(prev))) {
            addDanger(I18n::t(QStringLiteral("Двойное расширение: .%1.%2")).arg(prev, last));
        }
    }

    // Сигнатуры содержимого.
    bool magicKnown = false;
    if (data.size() >= 2 && static_cast<quint8>(data.at(0)) == 0x4D && static_cast<quint8>(data.at(1)) == 0x5A) {
        magicKnown = true;
        if (executableExt.contains(ext) || ext == QLatin1String("mui")) {
            addWarn(I18n::t(QStringLiteral("Исполняемый файл Windows (PE)")));
        } else {
            addDanger(I18n::t(QStringLiteral("Исполняемый файл PE замаскирован под .%1")).arg(ext.isEmpty() ? I18n::t(QStringLiteral("без расширения")) : ext));
        }
    } else if (data.startsWith("\x7f" "ELF")) {
        magicKnown = true;
        if (executableExt.contains(ext) || ext == QLatin1String("so") || parts.contains(QStringLiteral("appimage"))) {
            addWarn(I18n::t(QStringLiteral("Исполняемый файл Linux (ELF)")));
        } else {
            addDanger(I18n::t(QStringLiteral("Исполняемый файл ELF замаскирован под .%1")).arg(ext.isEmpty() ? I18n::t(QStringLiteral("без расширения")) : ext));
        }
    } else if (data.size() >= 4 && (data.startsWith("\xfe\xed\xfa\xce") || data.startsWith("\xfe\xed\xfa\xcf")
                                    || data.startsWith("\xce\xfa\xed\xfe") || data.startsWith("\xcf\xfa\xed\xfe")
                                    || data.startsWith("\xca\xfe\xba\xbe"))) {
        magicKnown = true;
        if (ext == QLatin1String("dmg") || ext == QLatin1String("pkg") || ext == QLatin1String("app")) {
            addWarn(I18n::t(QStringLiteral("Исполняемый файл macOS (Mach-O)")));
        } else {
            addDanger(I18n::t(QStringLiteral("Исполняемый файл Mach-O замаскирован под .%1")).arg(ext));
        }
    } else if (data.startsWith("%PDF-")) {
        magicKnown = true;
        if (ext != QLatin1String("pdf")) {
            addDanger(I18n::t(QStringLiteral("PDF-документ замаскирован под .%1")).arg(ext));
        }
        if (containsAny(data, { "/JavaScript", "/JS ", "/JS(", "/JS<", "/Launch", "/OpenAction", "/EmbeddedFile", "/RichMedia", "/XFA" })) {
            if (containsAny(data, { "/JavaScript", "/JS ", "/JS(", "/JS<", "/Launch", "/OpenAction", "/EmbeddedFile" }))
                addWarn(I18n::t(QStringLiteral("PDF содержит активное содержимое (JavaScript, запуск или вложение)")));
        }
    } else if (data.startsWith("\xD0\xCF\x11\xE0\xA1\xB1\x1A\xE1")) {
        magicKnown = true;
        const bool hasVba = data.contains("_VBA_PROJECT") || containsUtf16(data, "_VBA_PROJECT");
        if (hasVba) {
            addDanger(I18n::t(QStringLiteral("Документ Office старого формата содержит проект макросов VBA")));
        } else if (ext == QLatin1String("msi") || ext == QLatin1String("msp") || ext == QLatin1String("mst")) {
            addWarn(I18n::t(QStringLiteral("Установочный пакет Windows (.%1)")).arg(ext));
        } else if (!officeExt.contains(ext) && !macroExt.contains(ext)) {
            addDanger(I18n::t(QStringLiteral("OLE-документ замаскирован под .%1")).arg(ext));
        }
        // Обычный старый .doc/.xls/.ppt без потока _VBA_PROJECT — не тревожим.
    } else if (data.startsWith("PK\x03\x04")) {
        magicKnown = true;
        const bool hasVba = data.contains("vbaProject.bin");
        const bool hasClass = data.contains("META-INF/MANIFEST.MF") && data.contains(".class");
        const bool hasApk = data.contains("AndroidManifest.xml");
        if (hasVba) {
            addDanger(I18n::t(QStringLiteral("Архив/документ содержит макросы VBA (vbaProject.bin)")));
        }
        if (hasApk) {
            if (ext == QLatin1String("apk")) addWarn(I18n::t(QStringLiteral("Пакет Android (APK)")));
            else addDanger(I18n::t(QStringLiteral("APK-пакет замаскирован под .%1")).arg(ext));
        } else if (hasClass) {
            if (ext == QLatin1String("jar")) addWarn(I18n::t(QStringLiteral("Java-архив (JAR)")));
            else addWarn(I18n::t(QStringLiteral("Архив содержит Java-классы")));
        }
        if (ext == QLatin1String("docx") || ext == QLatin1String("xlsx") || ext == QLatin1String("pptx")
            || ext == QLatin1String("odt") || ext == QLatin1String("ods") || ext == QLatin1String("odp")) {
            // обычный офисный документ
        } else if (macroExt.contains(ext)) {
            if (!hasVba) addWarn(I18n::t(QStringLiteral("Документ с поддержкой макросов (.%1)")).arg(ext));
        } else if (!archiveExt.contains(ext) && ext != QLatin1String("jar") && ext != QLatin1String("apk")
                   && !executableExt.contains(ext)) {
            if (!hasVba && !hasApk && !hasClass)
                addDanger(I18n::t(QStringLiteral("ZIP-архив замаскирован под .%1")).arg(ext));
        } else if (archiveExt.contains(ext) && ext != QLatin1String("zip") && !hasVba) {
            // сигнатура zip у docx/xlsx/odt допустима, у остальных архивов проверим ниже
        }
        if (ext == QLatin1String("iso") || ext == QLatin1String("img") || ext == QLatin1String("vhd") || ext == QLatin1String("vhdx")) {
            addWarn(I18n::t(QStringLiteral("Образ диска (.%1)")));
        }
    } else if (data.startsWith("{\\rtf")) {
        magicKnown = true;
        if (containsAny(data, { "\\objupdate", "\\objclass", "\\objdata", "\\objautlink", "\\objemb" }))
            addWarn(I18n::t(QStringLiteral("RTF содержит внедрённые OLE-объекты")));
        if (!officeExt.contains(ext) && ext != QLatin1String("rtf"))
            addDanger(I18n::t(QStringLiteral("RTF-документ замаскирован под .%1")).arg(ext));
    } else if (data.size() >= 5
               && (data.left(256).toLower().contains("<html")
                   || data.left(256).toLower().contains("<!doctype html"))) {
        const QByteArray lower = data.left(4 * 1024 * 1024).toLower();
        if (containsAny(lower, { "<script", "javascript:", "onerror=", "onload=" })) {
            if (officeExt.contains(ext) || ext == QLatin1String("pdf")) {
                addDanger(I18n::t(QStringLiteral("HTML-содержимое замаскировано под .%1")).arg(ext));
            } else if (ext == QLatin1String("svg")) {
                addWarn(I18n::t(QStringLiteral("SVG содержит скрипты")));
            }
        }
    }

    // Скрипты и исполняемые файлы по расширению.
    if (scriptExt.contains(ext)) {
        const QByteArray probe = data.left(2 * 1024 * 1024).toLower();
        const bool riskyScript = containsAny(probe, {
            "-encodedcommand", "-enc ", "frombase64string", "invoke-expression",
            "downloadstring", "wscript.shell", "createobject", "urldownloadtofile",
            "certutil -decode", "certutil -urlcache", "bitsadmin /transfer",
            "mshta ", "regsvr32 /s /i:http", "base64 -d", "/dev/tcp/"
        });
        if (riskyScript) {
            addWarn(I18n::t(QStringLiteral("Скрипт содержит команды запуска/загрузки/декодирования — проверьте источник")));
        } else {
            addWarn(I18n::t(QStringLiteral("Скрипт или ярлык (.%1) — может выполниться при открытии")).arg(ext));
        }
    }
    if (executableExt.contains(ext) && !magicKnown) {
        addWarn(I18n::t(QStringLiteral("Исполняемый файл (.%1)")).arg(ext));
    }
    if (macroExt.contains(ext) && !data.startsWith("PK\x03\x04")) {
        addWarn(I18n::t(QStringLiteral("Формат с поддержкой макросов (.%1)")).arg(ext));
    }
    if (ext == QLatin1String("iso") || ext == QLatin1String("img")
        || ext == QLatin1String("vhd") || ext == QLatin1String("vhdx")) {
        if (!details.contains(I18n::t(QStringLiteral("Образ диска (.%1)")).arg(ext)))
            addWarn(I18n::t(QStringLiteral("Образ диска (.%1)")).arg(ext));
    }

    // Несоответствие MIME-типа расширению.
    const QString lm = mime.toLower();
    if ((lm == QLatin1String("application/x-msdownload") || lm == QLatin1String("application/x-bat")
         || lm == QLatin1String("application/x-sh") || lm == QLatin1String("application/x-executable")
         || lm == QLatin1String("application/vnd.microsoft.portable-executable"))
        && !executableExt.contains(ext) && !scriptExt.contains(ext)) {
        addDanger(I18n::t(QStringLiteral("Тип содержимого (%1) не соответствует расширению .%2")).arg(mime, ext));
    }

    if (dangerous) {
        r.level = Dangerous;
        r.summary = I18n::t(QStringLiteral("Опасно: %1")).arg(details.first());
    } else if (suspicious) {
        r.level = Suspicious;
        r.summary = I18n::t(QStringLiteral("Подозрительно: %1")).arg(details.first());
    } else {
        r.level = Clean;
        r.summary = I18n::t(QStringLiteral("Проверено · угроз не найдено"));
    }
    r.details = details;
    return r;
}

QString statusKey(int scanState)
{
    switch (scanState) {
    case 1: return QStringLiteral("pending");
    case 2: return QStringLiteral("clean");
    case 3: return QStringLiteral("suspicious");
    case 4: return QStringLiteral("dangerous");
    default: return QStringLiteral("disabled");
    }
}

QString statusLabel(int scanState)
{
    switch (scanState) {
    case 1: return I18n::t(QStringLiteral("Проверка…"));
    case 2: return I18n::t(QStringLiteral("Проверено"));
    case 3: return I18n::t(QStringLiteral("Подозрительный файл"));
    case 4: return I18n::t(QStringLiteral("Опасно"));
    default: return I18n::t(QStringLiteral("Проверка выключена"));
    }
}

int levelFromState(int scanState)
{
    switch (scanState) {
    case 4: return Dangerous;
    case 3: return Suspicious;
    default: return Clean;
    }
}

} // namespace FileScan
