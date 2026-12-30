#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <algorithm>
#include <cstring>
#include <utility>

namespace dt {

// Domain-only rules are validated ASCII by AdBlocker::parseRules. Store
// the same exact strings in one packed buffer and a sorted index instead
// of a separately allocated UTF-16 QString and hash entry for each host.
// Built once by the parser, then read-only after RuleSet publication.
class CompactDomainSet {
public:
    void insert(const QString& domain) {
        Q_ASSERT(!m_finalized);
        const QByteArray bytes = domain.toLatin1();
        m_offsets.append(m_data.size());
        m_data.append(bytes);
        m_data.append('\0');
    }

    void finalize() {
        if (m_finalized) return;
        const auto cmp = [this](qsizetype a, qsizetype b) {
            return std::strcmp(m_data.constData() + a, m_data.constData() + b);
        };
        std::sort(m_offsets.begin(), m_offsets.end(), [&](qsizetype a, qsizetype b) { return cmp(a,b) < 0; });
        m_offsets.erase(std::unique(m_offsets.begin(), m_offsets.end(), [&](qsizetype a, qsizetype b) { return cmp(a,b) == 0; }), m_offsets.end());
        QByteArray packed;
        packed.reserve(m_data.size());
        for (auto& offset : m_offsets) {
            const char* text = m_data.constData() + offset;
            offset = packed.size();
            packed.append(text, qsizetype(std::strlen(text)) + 1);
        }
        m_data = std::move(packed);
        m_data.squeeze();
        m_offsets.squeeze();
        m_finalized = true;
    }

    bool contains(const QString& domain) const {
        if (m_offsets.isEmpty()) return false;
        const QByteArray key = domain.toLatin1();
        if (key.isEmpty() || key.contains('\0')) return false;
        const auto compare = [this, &key](qsizetype off) {
            return std::strcmp(m_data.constData() + off, key.constData());
        };
        if (!m_finalized) {
            return std::any_of(m_offsets.cbegin(), m_offsets.cend(), [&](qsizetype off) { return compare(off) == 0; });
        }
        const auto it = std::lower_bound(m_offsets.cbegin(), m_offsets.cend(), 0,
            [&](qsizetype off, int) { return compare(off) < 0; });
        return it != m_offsets.cend() && compare(*it) == 0;
    }

    qsizetype size() const { return m_offsets.size(); }

private:
    QByteArray m_data;
    QList<qsizetype> m_offsets;
    bool m_finalized = false;
};

} // namespace dt
