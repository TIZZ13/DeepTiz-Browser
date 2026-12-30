#pragma once
#include <QBitArray>
#include <QStringView>
#include <QVector>
#include <algorithm>
#include <array>

namespace dt {

// Acceleration only: a rule enters the index only if its existing matcher
// already requires an exact literal substring. All other rules are considered
// as before. The original matcher, priority, and first-hit order are retained.
class GenericRuleIndex {
    struct Entry { quint64 key; qsizetype rule; };
    static constexpr int bucketCount = 1 << 16;
    static constexpr qsizetype minRules = 128;
    QVector<Entry> m_entries;
    QVector<qsizetype> m_fallback;
    QBitArray m_present;
    static quint64 keyAt(QStringView s, qsizetype i) {
        return (quint64(s[i].unicode()) << 32)
             | (quint64(s[i+1].unicode()) << 16) | quint64(s[i+2].unicode());
    }
    static unsigned bucket(quint64 key) {
        key ^= key >> 23;
        key *= Q_UINT64_C(0x9E3779B97F4A7C15);
        return unsigned(key >> 48);
    }
    template<class Rule>
    static QStringView required(const Rule& r) {
        if (r.domainAnchor && r.emptyRest) return {};
        if (r.plainSubstring) return QStringView(r.plain);
        if (r.useRegex) return QStringView(r.prefilter);
        return {};
    }
public:
    template<class Rule>
    void build(const QVector<Rule>& rules) {
        m_entries.clear();
        m_fallback.clear();
        m_present.clear();
        if (rules.size() < minRules) return;
        // Frequency sketch chooses an uncommon mandatory trigram per rule.
        // Bucket collisions only influence selection; exact keys are used
        // below, so they cannot influence a blocking decision.
        std::array<quint32,bucketCount> freq{};
        for (const Rule& r : rules) {
            const QStringView lit = required(r);
            for (qsizetype j=0; j+2<lit.size(); ++j) {
                auto& n = freq[bucket(keyAt(lit,j))];
                if (n != ~quint32(0)) ++n;
            }
        }
        m_entries.reserve(rules.size());
        for (qsizetype i=0; i<rules.size(); ++i) {
            const QStringView lit = required(rules.at(i));
            if (lit.size() < 3) {m_fallback.append(i);continue;}
            quint64 key = keyAt(lit,0);
            for (qsizetype j=1; j+2<lit.size(); ++j) {
                const quint64 k=keyAt(lit,j);
                if (freq[bucket(k)]<freq[bucket(key)]) key=k;
            }
            m_entries.append({key,i});
        }
        std::sort(m_entries.begin(),m_entries.end(),[](const Entry& a,const Entry& b){
            return a.key<b.key || (a.key==b.key && a.rule<b.rule);
        });
        m_entries.squeeze();
        m_fallback.squeeze();
        if (m_entries.isEmpty()) return;
        m_present.resize(bucketCount);
        for (const auto& e:m_entries) m_present.setBit(bucket(e.key));
    }

    template<class Rule,class Match>
    const Rule* firstMatch(const QVector<Rule>& rules,QStringView lowerUrl,Match&& match) const {
        const auto linear=[&]() -> const Rule* {
            for(const auto& r:rules) if(match(r)) return &r;
            return nullptr;
        };
        // Bounded scratch space for adversarial/repetitive URLs. Reverting to
        // the exact original loop here is always safe.
        if (m_entries.isEmpty() || lowerUrl.size()>16*1024) return linear();
        QVector<qsizetype> candidates=m_fallback;
        for (qsizetype j=0; j+2<lowerUrl.size(); ++j) {
            const quint64 k=keyAt(lowerUrl,j);
            if(!m_present.testBit(bucket(k))) continue;
            auto it=std::lower_bound(m_entries.cbegin(),m_entries.cend(),k,
                     [](const Entry& e,quint64 key){return e.key<key;});
            while(it!=m_entries.cend() && it->key==k) {
                if(candidates.size()>=rules.size()) return linear();
                candidates.append(it->rule);
                ++it;
            }
        }
        std::sort(candidates.begin(),candidates.end());
        auto end=std::unique(candidates.begin(),candidates.end());
        for(auto it=candidates.cbegin();it!=end;++it)
            if(match(rules.at(*it))) return &rules.at(*it);
        return nullptr;
    }
};
} // namespace dt
