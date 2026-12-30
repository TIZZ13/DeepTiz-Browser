#include "adblocker.h"
#include "util.h"

#include <QDir>
#include <QFile>
#include <QTextStream>
#include <QUrl>
#include <QtConcurrent>

#include <cstdio>
#include <mutex>
#if defined(__GLIBC__)
#include <malloc.h>
#endif

namespace {

constexpr quint32 kAllTypes = 0x7FF;
constexpr quint32 kTypeScript = 1u << 0;
constexpr quint32 kTypeImage = 1u << 1;
constexpr quint32 kTypeStylesheet = 1u << 2;
constexpr quint32 kTypeFont = 1u << 3;
constexpr quint32 kTypeMedia = 1u << 4;
constexpr quint32 kTypeXhr = 1u << 5;
constexpr quint32 kTypeSubFrame = 1u << 6;
constexpr quint32 kTypeOther = 1u << 7;
constexpr quint32 kTypeMainFrame = 1u << 8;
constexpr quint32 kTypePing = 1u << 9;
constexpr quint32 kTypeWebSocket = 1u << 10;
constexpr quint32 kDefaultTypes = kAllTypes & ~kTypeMainFrame;

QStringList suffixesOf(const QString& hostIn)
{
    QString host = hostIn.trimmed().toLower();
    if (host.endsWith(QLatin1Char('.'))) host.chop(1);
    QStringList out;
    if (host.isEmpty()) return out;
    out << host;
    int pos = host.indexOf(QLatin1Char('.'));
    while (pos >= 0) {
        const QString suffix = host.mid(pos + 1);
        if (!suffix.isEmpty()) out << suffix;
        pos = host.indexOf(QLatin1Char('.'), pos + 1);
    }
    return out;
}

// Самый длинный буквальный фрагмент ABP-шаблона (без * ^ | и экранирования),
// который обязан встретиться в URL. Используется как дешёвый префильтр перед
// регулярным выражением: 90%+ regex-правил отсеиваются одним contains().
QString literalPrefilter(const QString& pattern)
{
    QString best, cur;
    for (int i = 0; i < pattern.size(); ++i) {
        const QChar c = pattern.at(i);
        if (c == QLatin1Char('\\') && i + 1 < pattern.size()) {
            cur += pattern.at(++i);
            continue;
        }
        if (c == QLatin1Char('*') || c == QLatin1Char('^') || c == QLatin1Char('|')) {
            if (cur.size() > best.size()) best = cur;
            cur.clear();
        } else {
            cur += c;
        }
    }
    if (cur.size() > best.size()) best = cur;
    if (best.size() < 3) return {};
    return best.toLower();
}

bool isValidDomainName(const QString& d)
{
    const QString s = d.trimmed().toLower();
    if (s.size() < 3 || s.size() > 253) return false;
    if (!s.contains(QLatin1Char('.'))) return false;
    if (s.startsWith(QLatin1Char('.')) || s.endsWith(QLatin1Char('.')) || s.contains(QLatin1String("..")))
        return false;
    if (s == QLatin1String("localhost") || s == QLatin1String("local") || s == QLatin1String("broadcasthost")
        || s == QLatin1String("localhost.localdomain") || s == QLatin1String("ip6-localhost")
        || s == QLatin1String("ip6-loopback") || s == QLatin1String("localdomain"))
        return false;
    const auto word=[](QChar ch) {
        const auto c=ch.unicode();
        return (c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_';
    };
    if (!word(s.front()) || !word(s.back())) return false;
    for (QChar ch:s) if (!word(ch) && ch!=QLatin1Char('.') && ch!=QLatin1Char('-')) return false;
    if (dt::isIpHost(s)) return false;
    return true;
}

quint32 typeBitFor(QWebEngineUrlRequestInfo::ResourceType t)
{
    using RT = QWebEngineUrlRequestInfo;
    switch (t) {
    case RT::ResourceTypeMainFrame: return kTypeMainFrame;
    case RT::ResourceTypeSubFrame: return kTypeSubFrame;
    case RT::ResourceTypeStylesheet: return kTypeStylesheet;
    case RT::ResourceTypeScript: return kTypeScript;
    case RT::ResourceTypeImage: return kTypeImage;
    case RT::ResourceTypeFontResource: return kTypeFont;
    case RT::ResourceTypeMedia: return kTypeMedia;
    case RT::ResourceTypeXhr: return kTypeXhr;
    case RT::ResourceTypePing: return kTypePing;
    case RT::ResourceTypeWebSocket: return kTypeWebSocket;
    case RT::ResourceTypeObject: return kTypeOther;
    default: return kTypeOther;
    }
}

bool optionTypeMask(const QString& name, quint32& bit)
{
    const QString n = name.toLower();
    if (n == QLatin1String("script")) { bit = kTypeScript; return true; }
    if (n == QLatin1String("image") || n == QLatin1String("images")) { bit = kTypeImage; return true; }
    if (n == QLatin1String("stylesheet") || n == QLatin1String("css")) { bit = kTypeStylesheet; return true; }
    if (n == QLatin1String("font") || n == QLatin1String("fonts")) { bit = kTypeFont; return true; }
    if (n == QLatin1String("media")) { bit = kTypeMedia; return true; }
    if (n == QLatin1String("xmlhttprequest") || n == QLatin1String("xhr")) { bit = kTypeXhr; return true; }
    if (n == QLatin1String("subdocument") || n == QLatin1String("frame")) { bit = kTypeSubFrame; return true; }
    if (n == QLatin1String("object") || n == QLatin1String("other")) { bit = kTypeOther; return true; }
    if (n == QLatin1String("document") || n == QLatin1String("doc")) { bit = kTypeMainFrame; return true; }
    if (n == QLatin1String("ping") || n == QLatin1String("beacon")) { bit = kTypePing; return true; }
    if (n == QLatin1String("websocket")) { bit = kTypeWebSocket; return true; }
    if (n == QLatin1String("all")) { bit = kAllTypes; return true; }
    return false;
}

void appendEscaped(QChar ch, QString& out)
{
    const ushort c=ch.unicode();
    if (c>0 && c<128) {
        const bool word = (c>='a' && c<='z') || (c>='A' && c<='Z')
                       || (c>='0' && c<='9') || c=='_';
        if (!word) out += QLatin1Char('\\');
        out += ch;
    } else {
        out += QRegularExpression::escape(QString(ch));
    }
}

QString abpToRegex(const QString& p)
{
    QString out;
    out.reserve(p.size() * 2);
    const int n = p.size();
    for (int i = 0; i < n; ++i) {
        const QChar ch = p.at(i);
        if (ch == QLatin1Char('*')) {
            out += QLatin1String(".*");
        } else if (ch == QLatin1Char('^')) {
            out += QLatin1String("(?:[^a-z0-9_.%\\-]|$)");
        } else if (ch == QLatin1Char('|')) {
            if (i == 0) out += QLatin1Char('^');
            else if (i == n - 1) out += QLatin1Char('$');
        } else if (ch == QLatin1Char('\\') && i + 1 < n) {
            appendEscaped(p.at(++i),out);
        } else {
            appendEscaped(ch,out);
        }
    }
    return out;
}

bool hasSpecialPatternChars(const QString& p)
{
    return p.contains(QLatin1Char('*')) || p.contains(QLatin1Char('^')) || p.contains(QLatin1Char('|'));
}

} // namespace

bool FilterRule::matches(const QString& lowerUrl, const QString& host, bool thirdParty,
                         quint32 typeBit, const QStringList& hostSuffixes) const
{
    Q_UNUSED(host);
    if (thirdPartyOnly && !thirdParty) return false;
    if (firstPartyOnly && thirdParty) return false;
    if ((typeMask & typeBit) == 0) return false;
    if (!includeDomains.isEmpty()) {
        bool found = false;
        for (const QString& inc : includeDomains) {
            if (hostSuffixes.contains(inc)) { found = true; break; }
        }
        if (!found) return false;
    }
    for (const QString& exc : excludeDomains) {
        if (hostSuffixes.contains(exc)) return false;
    }
    if (domainAnchor && emptyRest) return true;
    if (plainSubstring) return lowerUrl.contains(plain);
    if (useRegex) {
        if (!regex.isValid() || regex.pattern().isEmpty()) return false;
        if (!prefilter.isEmpty() && !lowerUrl.contains(prefilter)) return false;
        return regex.match(lowerUrl).hasMatch();
    }
    return false;
}

AdBlocker::AdBlocker(QObject* parent)
    : QObject(parent)
    , m_rules(QSharedPointer<RuleSet>::create())
{
}

QSharedPointer<RuleSet> AdBlocker::parseRules(const QStringList& lines)
{
    qsizetype i = 0;
    return parseNext([&](QString& line) {
        if (i == lines.size()) return false;
        line = lines.at(i++);
        return true;
    });
}

QSharedPointer<RuleSet> AdBlocker::parseNext(const std::function<bool(QString&)>& next)
{
    auto rs = QSharedPointer<RuleSet>::create();
    int count = 0;
    QString rawLine;
    while (next(rawLine)) {
        QString line = rawLine.trimmed();
        if (line.isEmpty()) continue;
        if (line.startsWith(QLatin1Char('!')) || line.startsWith(QLatin1Char('['))) continue;
        if (line.startsWith(QLatin1String("# ")) || line == QLatin1String("#")) continue;
        // Cosmetic / scriptlet rules (not network requests)
        if (line.contains(QLatin1String("##")) || line.contains(QLatin1String("#@#"))
            || line.contains(QLatin1String("#?#")) || line.contains(QLatin1String("#$#"))
            || line.contains(QLatin1String("#%#")) || line.contains(QLatin1String("#@$#"))
            || line.contains(QLatin1String("#@%#")) || line.contains(QLatin1String("#@?#")))
            continue;
        if (line.startsWith(QLatin1Char('#'))) continue; // hosts comment

        bool exception = false;
        if (line.startsWith(QLatin1String("@@"))) {
            exception = true;
            line = line.mid(2).trimmed();
            if (line.isEmpty()) continue;
        }

        // Hosts-file style lines: "0.0.0.0 domain", "127.0.0.1 domain", ":: domain"
        if (line.contains(QLatin1Char(' ')) || line.contains(QLatin1Char('\t'))) {
            static const QRegularExpression whitespace(QStringLiteral("\\s+"));
            const QStringList tok = line.split(whitespace,Qt::SkipEmptyParts);
            if (tok.size() >= 2) {
                const QString& first = tok.at(0);
                if (first == QLatin1String("0.0.0.0") || first == QLatin1String("127.0.0.1")
                    || first == QLatin1String("::") || first == QLatin1String("::1")
                    || first == QLatin1String("255.255.255.255")) {
                    QString domain = tok.at(1).toLower();
                    if (domain.endsWith(QLatin1Char('.'))) domain.chop(1);
                    if (isValidDomainName(domain)) {
                        if (exception) rs->allowDomains.insert(domain);
                        else rs->blockDomains.insert(domain);
                        ++count;
                    }
                    continue;
                }
            }
        }


        // Regex rules: /pattern/ or /pattern/$options
        bool isRegex = false;
        QString regexBody;
        QString optionStr;
        QString pattern = line;

        if (pattern.startsWith(QLatin1Char('/'))) {
            // A regex rule is /body/ or /body/$options only when the closing
            // slash is the last character (before optional $options).
            // Path filters like /a/?ad= or /in/?tour=$third-party must stay
            // ordinary URL patterns, not regexes "a" / "in".
            bool escaped = false;
            for (int i = 1; i < pattern.size(); ++i) {
                const QChar c = pattern.at(i);
                if (c == QLatin1Char('/') && !escaped
                    && (i + 1 == pattern.size() || pattern.at(i + 1) == QLatin1Char('$'))) {
                    isRegex = true;
                    regexBody = pattern.mid(1, i - 1);
                    if (i + 1 < pattern.size() && pattern.at(i + 1) == QLatin1Char('$'))
                        optionStr = pattern.mid(i + 2);
                    pattern.clear();
                    break;
                }
                escaped = (c == QLatin1Char('\\') && !escaped);
                if (c != QLatin1Char('\\')) escaped = false;
            }
        }

        if (!isRegex) {
            const int dollar = pattern.lastIndexOf(QLatin1Char('$'));
            if (dollar > 0) {
                optionStr = pattern.mid(dollar + 1);
                pattern = pattern.left(dollar);
            } else if (dollar == 0) {
                continue;
            }
        }

        const bool hasOptions = !optionStr.isEmpty();
        FilterRule tmpl;
        tmpl.isException = exception;
        quint32 posMask = 0;
        quint32 negMask = 0;
        bool hasPos = false;
        bool hasNeg = false;
        bool ok = true;

        if (hasOptions) {
            const QStringList opts = optionStr.split(QLatin1Char(','), Qt::SkipEmptyParts);
            for (QString optRaw : opts) {
                optRaw = optRaw.trimmed();
                if (optRaw.isEmpty()) continue;
                const QString opt = optRaw.toLower();
                if (opt == QLatin1String("third-party") || opt == QLatin1String("3p")) {
                    tmpl.thirdPartyOnly = true;
                } else if (opt == QLatin1String("~third-party") || opt == QLatin1String("~3p")) {
                    tmpl.firstPartyOnly = true;
                } else if (opt == QLatin1String("first-party") || opt == QLatin1String("1p")) {
                    tmpl.firstPartyOnly = true;
                } else if (opt == QLatin1String("important")) {
                    // accepted, treated like a normal rule
                } else if (opt == QLatin1String("match-case")) {
                    // case-insensitivity is kept for performance
                } else if (opt.startsWith(QLatin1String("domain="))) {
                    const QString val = optRaw.mid(7);
                    const QStringList doms = val.split(QLatin1Char('|'), Qt::SkipEmptyParts);
                    for (QString d : doms) {
                        d = d.trimmed().toLower();
                        if (d.endsWith(QLatin1Char('.'))) d.chop(1);
                        if (d.isEmpty()) continue;
                        if (d.startsWith(QLatin1Char('~'))) {
                            const QString x = d.mid(1);
                            if (!x.isEmpty()) tmpl.excludeDomains << x;
                        } else {
                            tmpl.includeDomains << d;
                        }
                    }
                } else {
                    bool neg = false;
                    QString name = opt;
                    if (name.startsWith(QLatin1Char('~'))) {
                        neg = true;
                        name = name.mid(1);
                    }
                    if (name == QLatin1String("third-party") || name == QLatin1String("3p")) {
                        ok = false;
                        break;
                    }
                    quint32 bit = 0;
                    if (!optionTypeMask(name, bit)) {
                        ok = false;
                        break;
                    }
                    if (name == QLatin1String("all") && neg) {
                        negMask |= kAllTypes;
                        hasNeg = true;
                    } else if (neg) {
                        negMask |= bit;
                        hasNeg = true;
                    } else {
                        posMask |= bit;
                        hasPos = true;
                    }
                }
            }
        }
        if (!ok) continue;
        if (tmpl.thirdPartyOnly && tmpl.firstPartyOnly) continue;
        if (hasPos) {
            tmpl.typeMask = posMask & ~negMask;
            if (tmpl.typeMask == 0) continue;
        } else if (hasNeg) {
            tmpl.typeMask = kDefaultTypes & ~negMask;
            if (tmpl.typeMask == 0) continue;
        } else {
            tmpl.typeMask = kDefaultTypes;
        }

        if (isRegex) {
            FilterRule r = tmpl;
            r.useRegex = true;
            r.regex = QRegularExpression(regexBody, QRegularExpression::CaseInsensitiveOption);
            if (!r.regex.isValid() || regexBody.isEmpty()) continue;
            if (r.isException) rs->genericExceptions.append(r);
            else rs->genericBlocks.append(r);
            ++count;
            continue;
        }

        if (pattern.isEmpty()) continue;

        // Bare domain line (no special chars, no options)
        if (!hasOptions && !hasSpecialPatternChars(pattern) && !pattern.contains(QLatin1Char('/'))
            && !pattern.contains(QLatin1Char('?')) && !pattern.contains(QLatin1Char('='))
            && !pattern.contains(QLatin1Char(':'))) {
            QString d = pattern.toLower();
            if (d.startsWith(QLatin1Char('.'))) d.remove(0, 1);
            if (isValidDomainName(d)) {
                if (exception) rs->allowDomains.insert(d);
                else rs->blockDomains.insert(d);
                ++count;
                continue;
            }
        }

        if (pattern.startsWith(QLatin1String("||"))) {
            const QString restAll = pattern.mid(2);
            int cut = restAll.size();
            for (int i = 0; i < restAll.size(); ++i) {
                const QChar c = restAll.at(i);
                if (c == QLatin1Char('^') || c == QLatin1Char('/') || c == QLatin1Char('*')
                    || c == QLatin1Char('?') || c == QLatin1Char('|')) {
                    cut = i;
                    break;
                }
            }
            QString domain = restAll.left(cut).toLower();
            if (domain.endsWith(QLatin1Char('.'))) domain.chop(1);
            if (!isValidDomainName(domain)) continue;
            const QString rest = restAll.mid(cut);

            FilterRule r = tmpl;
            r.domainAnchor = true;
            const bool pureDomain = (rest.isEmpty() || rest == QLatin1String("^"));
            if (pureDomain) {
                r.emptyRest = true;
            } else if (!hasSpecialPatternChars(rest)) {
                r.plainSubstring = true;
                r.plain = rest.toLower();
            } else {
                r.useRegex = true;
                r.prefilter = literalPrefilter(rest);
                r.regex = QRegularExpression(abpToRegex(rest), QRegularExpression::CaseInsensitiveOption);
                if (!r.regex.isValid()) continue;
            }

            if (!hasOptions && pureDomain) {
                if (exception) rs->allowDomains.insert(domain);
                else rs->blockDomains.insert(domain);
            } else {
                rs->domainRules[domain].append(r);
            }
            ++count;
            continue;
        }

        // Generic pattern rule
        FilterRule r = tmpl;
        if (!hasSpecialPatternChars(pattern)) {
            r.plainSubstring = true;
            r.plain = pattern.toLower();
        } else {
            r.useRegex = true;
            r.prefilter = literalPrefilter(pattern);
            r.regex = QRegularExpression(abpToRegex(pattern), QRegularExpression::CaseInsensitiveOption);
            if (!r.regex.isValid()) continue;
        }
        if (exception) rs->genericExceptions.append(r);
        else rs->genericBlocks.append(r);
        if (qEnvironmentVariableIsSet("DEEPTIZ_DEBUG") && r.useRegex && r.regex.pattern().size() <= 8) {
            std::fprintf(stderr, "[ADB-PARSE] raw=%s -> regex=%s typeMask=%u\n", qPrintable(rawLine), qPrintable(r.regex.pattern()), r.typeMask);
        }
        ++count;
    }

    rs->blockDomains.finalize();
    rs->allowDomains.finalize();
    rs->blockIndex.build(rs->genericBlocks);
    rs->exceptionIndex.build(rs->genericExceptions);
    rs->ruleCount = count;
    return rs;
}

bool AdBlocker::shouldBlock(const QUrl& requestUrl, const QUrl& firstPartyUrl,
                            QWebEngineUrlRequestInfo::ResourceType resourceType) const
{
    QSharedPointer<RuleSet> rs;
    {
        QMutexLocker locker(&m_mutex);
        rs = m_rules;
    }
    if (!rs || rs->ruleCount == 0) return false;

    const QString host = requestUrl.host().toLower();
    if (host.isEmpty()) return false;
    // YouTube (and other services) use /generate_204 network probes for
    // connectivity and bandwidth estimation. Blocking them with
    // ERR_ACCESS_DENIED stalls YouTube's player and page hydration after
    // clicking a video or reloading the page.
    if (requestUrl.path().compare(QLatin1String("/generate_204"), Qt::CaseInsensitive) == 0)
        return false;
    const QString firstHost = firstPartyUrl.host().toLower();

    const QStringList reqSuffixes = suffixesOf(host);
    const QStringList hostSuffixes = suffixesOf(firstHost);
    const quint32 typeBit = typeBitFor(resourceType);
    const bool thirdParty = !firstHost.isEmpty() && firstHost != host
                            && dt::baseDomain(firstHost) != dt::baseDomain(host);
    const QString lowerUrl = requestUrl.toString(QUrl::FullyEncoded).toLower();
    const bool dbg = qEnvironmentVariableIsSet("DEEPTIZ_DEBUG");

    // 1. Domain exceptions
    for (const QString& s : reqSuffixes) {
        if (rs->allowDomains.contains(s)) return false;
    }
    // 2. Exception rules for matching domain suffixes
    for (const QString& s : reqSuffixes) {
        auto it = rs->domainRules.constFind(s);
        if (it == rs->domainRules.constEnd()) continue;
        for (const FilterRule& r : it.value()) {
            if (r.isException && r.matches(lowerUrl, host, thirdParty, typeBit, hostSuffixes))
                return false;
        }
    }
    // 3. Generic exceptions
    const auto matchesGeneric = [&](const FilterRule& r) {
        return r.matches(lowerUrl,host,thirdParty,typeBit,hostSuffixes);
    };
    if (rs->exceptionIndex.firstMatch(rs->genericExceptions,QStringView(lowerUrl),matchesGeneric)) return false;
    // 4. Blocked domains
    for (const QString& s : reqSuffixes) {
        if (rs->blockDomains.contains(s)) {
            if (dbg) std::fprintf(stderr, "[ADB] blockDomain=%s url=%s", qPrintable(s), qPrintable(requestUrl.toString()));
            return true;
        }
    }
    // 5. Domain-anchored block rules
    for (const QString& s : reqSuffixes) {
        auto it = rs->domainRules.constFind(s);
        if (it == rs->domainRules.constEnd()) continue;
        for (const FilterRule& r : it.value()) {
            if (!r.isException && r.matches(lowerUrl, host, thirdParty, typeBit, hostSuffixes)) {
                if (dbg) std::fprintf(stderr, "[ADB] domainRule=%s plain=%s regex=%s typeMask=%u url=%s", qPrintable(s), qPrintable(r.plain), qPrintable(r.useRegex ? r.regex.pattern() : QString()), r.typeMask, qPrintable(requestUrl.toString()));
                return true;
            }
        }
    }
    // 6. Generic block rules
    if (const auto* r=rs->blockIndex.firstMatch(rs->genericBlocks,QStringView(lowerUrl),matchesGeneric)) {
        if (dbg) {
            const QByteArray pl=r->plain.toUtf8();
            const QByteArray rp=r->regex.pattern().toUtf8();
            std::fprintf(stderr,"[ADB] generic useReg=%d plain=[%s] regex=[%s]\n",
                         r->useRegex?1:0,pl.constData(),rp.constData());
        }
        return true;
    }
    return false;
}

bool AdBlocker::hasRules() const
{
    QMutexLocker locker(&m_mutex);
    return m_rules && m_rules->ruleCount > 0;
}

int AdBlocker::ruleCount() const
{
    QMutexLocker locker(&m_mutex);
    return m_rules ? m_rules->ruleCount : 0;
}

void AdBlocker::applyRuleSet(const QSharedPointer<RuleSet>& rules)
{
    {
        QMutexLocker locker(&m_mutex);
        m_rules = rules;
    }
    emit rulesChanged();
}

QSharedPointer<RuleSet> AdBlocker::parseRuleFiles(const QStringList& paths, const QString& customFilters)
{
    // Keep only one file's stream buffer and one line alive. Rule order,
    // decoding, missing-file handling and custom-filter priority are unchanged.
    QFile file;
    QTextStream stream;
    qsizetype pathIndex = 0;
    QStringList custom;
    qsizetype customIndex = 0;
    bool customReady = false;
    return parseNext([&](QString& line) {
        for (;;) {
            if (file.isOpen()) {
                if (!stream.atEnd()) {
                    line = stream.readLine();
                    if (!line.isEmpty()) return true;
                    continue;
                }
                stream.setDevice(nullptr);
                file.close();
            }
            if (pathIndex < paths.size()) {
                file.setFileName(paths.at(pathIndex++));
                if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
                    stream.setDevice(&file);
                    stream.setEncoding(QStringConverter::Utf8);
                    stream.setAutoDetectUnicode(true);
                }
                continue;
            }
            if (!customReady) {
                customReady = true;
                if (!customFilters.trimmed().isEmpty())
                    custom = customFilters.split(QLatin1Char('\n'));
            }
            while (customIndex < custom.size()) {
                line = custom.at(customIndex++);
                if (!line.trimmed().isEmpty()) return true;
            }
            return false;
        }
    });
}

void AdBlocker::startParse(const QString& customFilters, bool includeExternal)
{
    if (!m_watcher) {
        m_watcher = new QFutureWatcher<QSharedPointer<RuleSet>>(this);
        connect(m_watcher, &QFutureWatcher<QSharedPointer<RuleSet>>::finished, this, [this]() {
            const QSharedPointer<RuleSet> res = m_watcher->result();
            applyRuleSet(res);
            m_reloading = false;
            emit rulesChanged();
            if (m_queued) {
                m_queued = false;
                reloadAsync(m_queuedCustom, m_queuedExternal);
            }
        });
    }
    // Чтение и разбор списков (несколько мегабайт) выполняем в фоновом потоке,
    // чтобы не блокировать запуск и отрисовку окна.
    m_watcher->setFuture(QtConcurrent::run([customFilters, includeExternal]() {
        QStringList paths{QStringLiteral(":/filters/builtin.txt")};
        QDir dir(dt::filtersDir());
        if (includeExternal && dir.exists()) {
            const QStringList files = dir.entryList({QStringLiteral("*.txt")}, QDir::Files, QDir::Name);
            for (const QString& name : files) paths.append(dir.filePath(name));
        }
        auto rules = AdBlocker::parseRuleFiles(paths, customFilters);
#if defined(__GLIBC__)
        // The parsing task is finished; return unused heap pages, not rules,
        // to the OS. This runs on the background worker, never the UI thread.
        malloc_trim(0);
#endif
        return rules;
    }));
}

void AdBlocker::reloadAsync(const QString& customFilters, bool includeExternal)
{
    if (m_reloading) {
        m_queued = true;
        m_queuedCustom = customFilters;
        m_queuedExternal = includeExternal;
        return;
    }
    m_reloading = true;
    emit rulesChanged();
    startParse(customFilters, includeExternal);
}

void AdBlocker::loadBuiltinSync()
{
    applyRuleSet(parseRuleFiles({QStringLiteral(":/filters/builtin.txt")}));
}

void AdBlocker::recordBlocked(const QString& host, quint64 count)
{
    m_sessionBlocked.fetchAndAddRelaxed(count);
    m_totalBlocked.fetchAndAddRelaxed(count);
    const QString h = host.toLower();
    if (!h.isEmpty()) {
        QMutexLocker locker(&m_statsMutex);
        if (m_perHost.size() > 2048) m_perHost.clear(); // не даём статистике расти бесконечно
        m_perHost[h] += count;
    }
    emit statsChanged();
}

quint64 AdBlocker::hostBlocked(const QString& host) const
{
    QMutexLocker locker(&m_statsMutex);
    return m_perHost.value(host.toLower(), 0);
}
