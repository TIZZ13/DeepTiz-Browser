#pragma once
#include <QByteArray>
#include <QString>

namespace dt {
// This path is only for extensions/MIME types already classified as text.
// Validate the ENTIRE file just as the old full QString decode did. Qt's
// original rule rejects even a deliberately encoded U+FFFD.
inline QString aiKnownTextPreview(const QByteArray& data)
{
    constexpr qsizetype keep = 6000;
    // UTF-8 needs at most three bytes per UTF-16 code unit. Leave room for
    // an initial BOM and for bringing a split final code point back to its start.
    constexpr qsizetype window = 3 * (keep + 2) + 3 + 4;
    QString text;
    if (data.size() <= window) {
        text = QString::fromUtf8(data);
        if (text.contains(QChar::ReplacementCharacter)) return {};
    } else {
        if (!data.isValidUtf8() || (data.contains(char(0xEF)) && data.contains("\xEF\xBF\xBD"))) return {};
        qsizetype end = window;
        while ((static_cast<unsigned char>(data.at(end)) & 0xC0) == 0x80) --end;
        text = QString::fromUtf8(data.constData(), end);
    }
    if (text.size() > keep)
        text = text.left(keep) + QStringLiteral("\n…[текст файла сокращён]");
    return text;
}
} // namespace dt
