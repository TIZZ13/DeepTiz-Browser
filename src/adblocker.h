#pragma once

#include <QAtomicInteger>
#include <QFutureWatcher>
#include <QHash>
#include <QMutex>
#include <QObject>
#include <QRegularExpression>
#include "compactdomainset.h"
#include "genericruleindex.h"
#include <QSharedPointer>
#include <QStringList>
#include <QVector>
#include <functional>

#include <QtWebEngineCore/QWebEngineUrlRequestInfo>

struct FilterRule {
    bool isException = false;
    bool thirdPartyOnly = false;
    bool firstPartyOnly = false;
    quint32 typeMask = 0x7FF;
    QStringList includeDomains;
    QStringList excludeDomains;

    bool domainAnchor = false;
    bool plainSubstring = false;
    bool emptyRest = false;
    bool useRegex = false;
    QString plain; // lowercase substring (remainder for domain-anchor)
    QString prefilter; // обязательная подстрока для быстрого отсева regex-правил
    QRegularExpression regex;

    bool matches(const QString& lowerUrl, const QString& host, bool thirdParty,
                 quint32 typeBit, const QStringList& hostSuffixes) const;
};

struct RuleSet {
    dt::CompactDomainSet blockDomains;
    dt::CompactDomainSet allowDomains;
    QHash<QString, QVector<FilterRule>> domainRules;
    QVector<FilterRule> genericBlocks;
    QVector<FilterRule> genericExceptions;
    dt::GenericRuleIndex blockIndex;
    dt::GenericRuleIndex exceptionIndex;
    int ruleCount = 0;
};

class AdBlocker : public QObject
{
    Q_OBJECT
public:
    explicit AdBlocker(QObject* parent = nullptr);

    static QSharedPointer<RuleSet> parseRules(const QStringList& lines);
    static QSharedPointer<RuleSet> parseRuleFiles(const QStringList& paths, const QString& customFilters = {});

    bool shouldBlock(const QUrl& requestUrl, const QUrl& firstPartyUrl,
                     QWebEngineUrlRequestInfo::ResourceType resourceType) const;
    bool hasRules() const;

    void reloadAsync(const QString& customFilters, bool includeExternal = true);
    void loadBuiltinSync();

    void recordBlocked(const QString& host, quint64 count = 1);
    quint64 sessionBlocked() const { return m_sessionBlocked.loadAcquire(); }
    quint64 totalBlocked() const { return m_totalBlocked.loadAcquire(); }
    void setTotalBlocked(quint64 n) { m_totalBlocked.storeRelease(n); }
    quint64 hostBlocked(const QString& host) const;
    int ruleCount() const;
    bool isReloading() const { return m_reloading; }

signals:
    void rulesChanged();
    void statsChanged();

private:
    void applyRuleSet(const QSharedPointer<RuleSet>& rules);
    void startParse(const QString& customFilters, bool includeExternal);
    static QSharedPointer<RuleSet> parseNext(const std::function<bool(QString&)>& next);

    mutable QMutex m_mutex;
    QSharedPointer<RuleSet> m_rules;
    QFutureWatcher<QSharedPointer<RuleSet>>* m_watcher = nullptr;
    bool m_reloading = false;
    bool m_queued = false;
    QString m_queuedCustom;
    bool m_queuedExternal = true;

    QAtomicInteger<quint64> m_sessionBlocked{0};
    QAtomicInteger<quint64> m_totalBlocked{0};
    mutable QMutex m_statsMutex;
    QHash<QString, quint64> m_perHost;
};
