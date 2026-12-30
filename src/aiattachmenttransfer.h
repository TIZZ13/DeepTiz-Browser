#pragma once
#include <QByteArray>
#include <QString>
#include <QStringView>
#include <QUuid>
#include <utility>

namespace dt {

// One bounded, temporary, per-PageBridge transfer. No disk writes and no
// partially validated file reaches storeAiAttachment. Existing one-shot
// attachment API remains available for compatibility.
class AiAttachmentTransfer {
public:
    static constexpr int maxBytes=20*1024*1024;
    static constexpr int chunkBytes=1024*1024;
    QString begin(const QString& name,const QString& mime,int bytes) {
        clear();
        if(bytes<=0||bytes>maxBytes)return {};
        m_name=name;m_mime=mime;m_total=bytes;
        m_id=QUuid::createUuid().toString(QUuid::WithoutBraces);
        m_bytes.reserve(bytes);
        return m_id;
    }
    bool owns(const QString& id) const {return !m_id.isEmpty()&&id==m_id;}
    bool append(const QString& id,QStringView encoded) {
        if(!owns(id))return false;
        const qsizetype want=qMin(qsizetype(chunkBytes),m_total-m_bytes.size());
        if(want<=0||encoded.size()!=((want+2)/3)*4) {clear();return false;}
        auto result=QByteArray::fromBase64Encoding(encoded.toLatin1(),QByteArray::AbortOnBase64DecodingErrors);
        if(!result||result.decoded.size()!=want){clear();return false;}
        m_bytes.append(result.decoded);
        return true;
    }
    bool complete() const{return !m_id.isEmpty()&&m_bytes.size()==m_total;}
    const QString& name()const{return m_name;}
    const QString& mime()const{return m_mime;}
    QByteArray take() {if(!complete())return {};QByteArray result=std::move(m_bytes);clear();return result;}
    void clear(){m_id.clear();m_name.clear();m_mime.clear();m_bytes=QByteArray();m_total=0;}
private:
    QString m_id,m_name,m_mime;
    QByteArray m_bytes;
    qsizetype m_total=0;
};
} // namespace dt
