#pragma once
#include <QByteArray>
#include <QStringView>
#include <utility>

namespace dt {
// Qt's legacy decoder ignores malformed Base64 characters. Use a bounded
// fast path only for strict four-character groups. On *any* compatibility
// edge case return Qt's original forgiving decoder result.
inline QByteArray decodeAiAttachment(QStringView encoded)
{
    constexpr qsizetype chunk=64*1024;
    auto fallback=[encoded]{return QByteArray::fromBase64(encoded.toLatin1());};
    if(encoded.size()<=chunk || encoded.size()%4!=0) return fallback();
    QByteArray result;
    result.reserve(encoded.size()/4*3);
    for(qsizetype pos=0;pos<encoded.size();pos+=chunk) {
        QByteArray part=encoded.mid(pos,chunk).toLatin1();
        if(pos+chunk<encoded.size() && part.contains('=')) {
            result=QByteArray();
            return fallback();
        }
        auto decoded=QByteArray::fromBase64Encoding(std::move(part),QByteArray::AbortOnBase64DecodingErrors);
        if(!decoded) {
            result=QByteArray();
            return fallback();
        }
        result.append(decoded.decoded);
    }
    return result;
}
} // namespace dt
