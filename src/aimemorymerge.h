#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QVariant>

namespace dt {

// Preserve full history and first-occurrence order; avoid duplicating each
// question/answer in a large concatenated string and a linear search.
inline QJsonArray mergeAiMemoryTurns(const QJsonArray& existing, const QJsonArray& incoming)
{
    QJsonArray out;
    QHash<qint64, QList<qsizetype>> seen;
    const auto add = [&](const QJsonValue& value) {
        if (!value.isObject()) return;
        const QJsonObject turn = value.toObject();
        const qint64 time = turn.value(QStringLiteral("t")).toVariant().toLongLong();
        const QString user = turn.value(QStringLiteral("u")).toString();
        const QString answer = turn.value(QStringLiteral("a")).toString();
        auto& candidates = seen[time];
        for (const qsizetype i : candidates) {
            const QJsonObject prior = out.at(i).toObject();
            if (prior.value(QStringLiteral("u")).toString() == user
                    && prior.value(QStringLiteral("a")).toString() == answer)
                return;
        }
        candidates.append(out.size());
        out.append(turn);
    };
    for (const QJsonValue& v : existing) add(v);
    for (const QJsonValue& v : incoming) add(v);
    return out;
}

} // namespace dt
