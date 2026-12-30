#pragma once

#include <QByteArray>
#include <QJsonArray>
#include <QJsonDocument>
#include <QString>
#include <QStringView>

namespace dt {

// Preserve the same JSON escaping for file metadata and exactly the same
// Base64 payload. Avoid materializing the entire Base64 value as a JSON
// string, then a JSON UTF-8 byte buffer, then a UTF-16 args string. Build the
// final script directly with one reserved buffer. The template has one marker.
inline QString composeAiAttachmentScript(QStringView scriptTemplate, const QString& name,
                                         const QString& mime, const QByteArray& data)
{
    const QString marker = QStringLiteral("__ARGS__");
    const qsizetype pos = scriptTemplate.indexOf(marker);
    if (pos < 0) return scriptTemplate.toString();
    QJsonArray meta{name, mime};
    QString header = QString::fromUtf8(QJsonDocument(meta).toJson(QJsonDocument::Compact));
    header.chop(1); // closing ']'
    const qsizetype encodedSize = ((data.size() + 2) / 3) * 4;
    QString script;
    script.reserve(scriptTemplate.size() - marker.size() + header.size() + encodedSize + 4);
    script.append(scriptTemplate.left(pos));
    script.append(header);
    script.append(QStringLiteral(",\""));
    // Encode in groups divisible by 3 so only the last chunk pads. Keep
    // the encoded scratch bounded while assembling the same final script.
    constexpr qsizetype chunk=48*1024;
    for(qsizetype pos=0; pos<data.size(); pos+=chunk) {
        const QByteArray slice = QByteArray::fromRawData(data.constData()+pos,qMin(chunk,data.size()-pos));
        const QByteArray encoded=slice.toBase64();
        script.append(QLatin1StringView(encoded.constData(),encoded.size()));
    }
    script.append(QStringLiteral("\"]"));
    script.append(scriptTemplate.mid(pos + marker.size()));
    return script;
}

} // namespace dt
