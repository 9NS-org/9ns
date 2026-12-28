#include "ui/models/DnsChecker.h"

#include <algorithm>
#include <exception>
#include <set>

#include <QCoreApplication>
#include <QMetaObject>
#include <QRegularExpression>
#include <QRunnable>
#include <QSet>
#include <QStringList>
#include <QUrl>

#include "core/net/SocketPlatform.h"

namespace dnschecker {
namespace {

QString trc(const char* text) {
    return QCoreApplication::translate("DnsChecker", text);
}

bool canonicalIpv4(const QString& text, QString& out) {
    const QByteArray bytes = text.toLatin1();
    in_addr address{};
    if (inet_pton(AF_INET, bytes.constData(), &address) != 1) return false;
    char buffer[INET_ADDRSTRLEN] = {};
    if (!inet_ntop(AF_INET, &address, buffer, sizeof(buffer))) return false;
    out = QString::fromLatin1(buffer);
    return true;
}

bool canonicalIpv6(const QString& text, QString& out) {
    const QByteArray bytes = text.toLatin1();
    in6_addr address{};
    if (inet_pton(AF_INET6, bytes.constData(), &address) != 1) return false;
    char buffer[INET6_ADDRSTRLEN] = {};
    if (!inet_ntop(AF_INET6, &address, buffer, sizeof(buffer))) return false;
    out = QString::fromLatin1(buffer);
    return true;
}

bool isStandardLabel(const QString& label) {
    if (label.isEmpty() || label.size() > 63) return false;
    if (label.front() == '-' || label.back() == '-') return false;
    for (const QChar c : label) {
        const ushort u = c.unicode();
        const bool alnum = (u >= 'a' && u <= 'z') || (u >= '0' && u <= '9');
        if (!alnum && u != '-') return false;
    }
    return true;
}

bool isServiceLabel(const QString& label) {
    if (label.size() < 2 || label.front() != '_') return false;
    if (label.at(1) == '-' || label.back() == '-') return false;
    for (int i = 1; i < label.size(); ++i) {
        const QChar c = label.at(i);
        const ushort u = c.unicode();
        const bool alnum = (u >= 'a' && u <= 'z') || (u >= '0' && u <= '9');
        if (!alnum && u != '-') return false;
    }
    return true;
}

QString toAsciiHost(const QString& host, QString& error) {
    QStringList labels = host.split(QLatin1Char('.'));
    QStringList converted;
    converted.reserve(labels.size());
    for (const QString& label : labels) {
        bool ascii = true;
        for (const QChar c : label) {
            if (c.unicode() > 0x7f) {
                ascii = false;
                break;
            }
        }
        if (ascii) {
            converted << label.toLower();
            continue;
        }
        const QString ace = QUrl::toAce(label);
        if (ace.isEmpty()) {
            error = trc("Enter a valid domain name.");
            return {};
        }
        converted << ace.toLower();
    }
    return converted.join(QLatin1Char('.'));
}

bool validateHost(const QString& host, QString& error) {
    if (host.isEmpty()) {
        error = trc("Enter a valid domain name.");
        return false;
    }
    if (host.size() > 253) {
        error = trc("The name is too long.");
        return false;
    }
    const QStringList labels = host.split(QLatin1Char('.'));
    if (labels.isEmpty()) {
        error = trc("Enter a valid domain name.");
        return false;
    }
    int firstOrdinary = 0;
    if (labels[0].startsWith(QLatin1Char('_'))) {
        if (labels.size() < 2 || !isServiceLabel(labels[0]) ||
            (labels[1] != QStringLiteral("_tcp") && labels[1] != QStringLiteral("_udp"))) {
            error = trc("Enter a valid domain name.");
            return false;
        }
        firstOrdinary = 2;
    }
    for (int i = firstOrdinary; i < labels.size(); ++i) {
        if (!isStandardLabel(labels[i])) {
            error = trc("Enter a valid domain name.");
            return false;
        }
    }
    return true;
}

bool isReverseOwner(const QString& host) {
    return host == QStringLiteral("in-addr.arpa") || host == QStringLiteral("ip6.arpa") ||
           host.endsWith(QStringLiteral(".in-addr.arpa")) || host.endsWith(QStringLiteral(".ip6.arpa"));
}

InputResult makeAddressTarget(const QString& canonical, InputKind kind) {
    InputResult result;
    result.ok = true;
    result.target.kind = kind;
    result.target.host = canonical;
    return result;
}

InputResult makeHostTarget(const QString& host, QString& error) {
    InputResult result;
    QString normalized = host;
    if (normalized.endsWith(QLatin1Char('.'))) {
        normalized.chop(1);
    }
    if (normalized.isEmpty() || normalized.endsWith(QLatin1Char('.'))) {
        error = trc("Enter a valid domain name.");
        return result;
    }
    const QString ascii = toAsciiHost(normalized, error);
    if (ascii.isEmpty()) {
        return result;
    }
    if (!validateHost(ascii, error)) {
        return result;
    }
    result.ok = true;
    result.target.kind = isReverseOwner(ascii) ? InputKind::Reverse : InputKind::Host;
    result.target.host = ascii;
    return result;
}

}  // namespace

InputResult parseInput(const QString& text) {
    InputResult result;
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty()) {
        result.error = trc("Enter a domain name or URL.");
        return result;
    }
    for (const QChar c : trimmed) {
        if (c.isSpace() || c.unicode() < 0x20) {
            result.error = trc("Enter a valid domain name.");
            return result;
        }
    }

    static const QRegularExpression schemeWithSlashes(
        QStringLiteral("^([A-Za-z][A-Za-z0-9+.-]*)://"));
    const QRegularExpressionMatch schemeMatch = schemeWithSlashes.match(trimmed);
    if (schemeMatch.hasMatch()) {
        const QString scheme = schemeMatch.captured(1).toLower();
        if (scheme != QStringLiteral("http") && scheme != QStringLiteral("https")) {
            result.error = trc("Only http:// and https:// URLs are supported.");
            return result;
        }
        const QUrl url(trimmed);
        if (!url.isValid()) {
            result.error = trc("Enter a URL with a host name.");
            return result;
        }
        if (!url.userInfo().isEmpty()) {
            result.error = trc("Enter a URL without user credentials.");
            return result;
        }
        QString host = url.host();
        if (host.startsWith(QLatin1Char('[')) && host.endsWith(QLatin1Char(']'))) {
            host = host.mid(1, host.size() - 2);
        }
        if (host.isEmpty()) {
            result.error = trc("Enter a URL with a host name.");
            return result;
        }
        QString canonical;
        if (canonicalIpv4(host, canonical)) {
            return makeAddressTarget(canonical, InputKind::IPv4);
        }
        if (canonicalIpv6(host, canonical)) {
            return makeAddressTarget(canonical, InputKind::IPv6);
        }
        QString error;
        InputResult hostResult = makeHostTarget(host, error);
        if (!hostResult.ok) {
            hostResult.error = error;
        }
        return hostResult;
    }

    if (trimmed.contains(QStringLiteral("://"))) {
        result.error = trc("Only http:// and https:// URLs are supported.");
        return result;
    }

    QString canonical;
    if (canonicalIpv4(trimmed, canonical)) {
        return makeAddressTarget(canonical, InputKind::IPv4);
    }
    if (canonicalIpv6(trimmed, canonical)) {
        return makeAddressTarget(canonical, InputKind::IPv6);
    }

    static const QRegularExpression bareScheme(QStringLiteral("^[A-Za-z][A-Za-z0-9+.-]*:"));
    if (bareScheme.match(trimmed).hasMatch()) {
        result.error = trc("Only http:// and https:// URLs are supported.");
        return result;
    }

    static const QString forbidden = QStringLiteral("/\\@?#[]");
    for (const QChar c : trimmed) {
        if (forbidden.contains(c)) {
            result.error = trc("Enter a valid domain name.");
            return result;
        }
    }

    QString error;
    result = makeHostTarget(trimmed, error);
    if (!result.ok) {
        result.error = error;
    }
    return result;
}

QString reverseOwner(const QString& address, bool* ok) {
    if (ok) *ok = false;
    const QByteArray bytes = address.toLatin1();
    in_addr v4{};
    if (inet_pton(AF_INET, bytes.constData(), &v4) == 1) {
        const auto* b = reinterpret_cast<const unsigned char*>(&v4);
        if (ok) *ok = true;
        return QStringLiteral("%1.%2.%3.%4.in-addr.arpa")
            .arg(static_cast<int>(b[3]))
            .arg(static_cast<int>(b[2]))
            .arg(static_cast<int>(b[1]))
            .arg(static_cast<int>(b[0]));
    }
    in6_addr v6{};
    if (inet_pton(AF_INET6, bytes.constData(), &v6) == 1) {
        const auto* b = reinterpret_cast<const unsigned char*>(&v6);
        QStringList nibbles;
        nibbles.reserve(32);
        for (int i = 15; i >= 0; --i) {
            nibbles << QString::number(static_cast<int>(b[i] & 0x0f), 16)
                    << QString::number(static_cast<int>((b[i] >> 4) & 0x0f), 16);
        }
        if (ok) *ok = true;
        return nibbles.join(QLatin1Char('.')) + QStringLiteral(".ip6.arpa");
    }
    return {};
}

QVector<Question> planQuestions(const Target& target) {
    QVector<Question> questions;
    if (target.kind == InputKind::IPv4 || target.kind == InputKind::IPv6) {
        bool ok = false;
        const QString owner = reverseOwner(target.host, &ok);
        if (ok) questions.push_back({owner, dns::kTypePtr});
        return questions;
    }
    if (target.kind == InputKind::Reverse) {
        questions.push_back({target.host, dns::kTypePtr});
        return questions;
    }
    const uint16_t types[] = {
        dns::kTypeA,    dns::kTypeAaaa, dns::kTypeHttps, dns::kTypeCname,
        dns::kTypeMx,   dns::kTypeNs,   dns::kTypeTxt,   dns::kTypeSrv,
        dns::kTypeSoa,  dns::kTypeCaa,  dns::kTypeDs,    dns::kTypeDnskey,
    };
    questions.reserve(static_cast<int>(std::size(types)));
    for (const uint16_t type : types) {
        questions.push_back({target.host, type});
    }
    return questions;
}

PtrPlan planPtrQuestions(const QVector<QString>& addresses) {
    PtrPlan plan;
    QSet<QString> seenOwners;
    for (const QString& address : addresses) {
        bool ok = false;
        const QString owner = reverseOwner(address, &ok);
        if (!ok || seenOwners.contains(owner)) continue;
        seenOwners.insert(owner);
        plan.questions.push_back({owner, dns::kTypePtr});
    }
    if (plan.questions.isEmpty()) {
        plan.skippedReason = trc("No IPv4 or IPv6 address was returned; PTR lookup skipped.");
    }
    return plan;
}

}  // namespace dnschecker

class QuestionRunnable final : public QRunnable {
public:
    QuestionRunnable(DnsChecker* owner, std::shared_ptr<DnsChecker::Run> run, int index,
                      dnschecker::Question question, uint16_t id)
        : owner_(owner), run_(std::move(run)), index_(index), question_(std::move(question)), id_(id) {}

    void run() override {
        if (run_->cancelled.load(std::memory_order_acquire)) return;
        dnschecker::QuestionStatus status;
        status.question = question_;
        const dns::Bytes query =
            dns::makeQuery(id_, question_.owner.toStdString(), question_.type);
        if (query.empty()) {
            status.state = dnschecker::QuestionStatus::State::Error;
            status.detail = QCoreApplication::translate("DnsChecker", "Could not build the DNS query");
        } else {
            dns::Bytes response;
            std::string error;
            bool ok = false;
            try {
                ok = run_->exchange(query, response, error);
            } catch (const std::exception& e) {
                error = e.what();
            }
            if (run_->cancelled.load(std::memory_order_acquire)) return;
            status = owner_->evaluateReply(question_, id_, ok, response, error);
        }
        if (run_->cancelled.load(std::memory_order_acquire)) return;
        QMetaObject::invokeMethod(
            owner_,
            [owner = owner_, run = run_, index = index_, status = std::move(status)]() {
                owner->onQuestionFinished(run, index, status);
            },
            Qt::QueuedConnection);
    }

private:
    DnsChecker* owner_;
    std::shared_ptr<DnsChecker::Run> run_;
    int index_;
    dnschecker::Question question_;
    uint16_t id_;
};

DnsChecker::DnsChecker(QObject* parent) : QObject(parent) {
    pool_.setMaxThreadCount(maxConcurrency_);
    deadlineTimer_.setSingleShot(true);
    connect(&deadlineTimer_, &QTimer::timeout, this, &DnsChecker::onDeadline);
    qRegisterMetaType<dnschecker::QuestionStatus>();
    qRegisterMetaType<dnschecker::Result>();
}

DnsChecker::~DnsChecker() {
    cancel();
    pool_.waitForDone();
}

void DnsChecker::setEndpoint(Endpoint endpoint) {
    endpoint_ = std::move(endpoint);
    endpointProvider_ = {};
}

void DnsChecker::setEndpointProvider(EndpointProvider provider) {
    endpointProvider_ = std::move(provider);
}

void DnsChecker::setMaxConcurrency(int count) {
    maxConcurrency_ = std::clamp(count, 1, 16);
    pool_.setMaxThreadCount(maxConcurrency_);
}

void DnsChecker::setDeadlineMs(int milliseconds) {
    deadlineMs_ = std::max(1, milliseconds);
}

void DnsChecker::cancel() {
    if (currentRun_) {
        currentRun_->cancelled.store(true, std::memory_order_release);
        currentRun_.reset();
    }
    pool_.clear();
    deadlineTimer_.stop();
}

bool DnsChecker::check(const QString& input) {
    cancel();
    const dnschecker::InputResult parsed = dnschecker::parseInput(input);
    if (!parsed.ok) {
        emit rejected(parsed.error);
        return false;
    }
    Endpoint endpoint = endpointProvider_ ? endpointProvider_() : endpoint_;
    if (!endpoint.exchange) {
        emit rejected(QCoreApplication::translate("DnsChecker", "Start 9NS to check DNS"));
        return false;
    }

    auto run = std::make_shared<Run>();
    run->generation = ++generation_;
    run->target = parsed.target;
    run->resolver = endpoint.resolver.isEmpty() ? QStringLiteral("127.0.0.1") : endpoint.resolver;
    run->exchange = std::move(endpoint.exchange);
    run->questions = dnschecker::planQuestions(parsed.target);
    run->statuses.resize(run->questions.size());
    run->done = QVector<bool>(run->questions.size(), false);
    for (int i = 0; i < run->questions.size(); ++i) {
        run->statuses[i].question = run->questions[i];
    }

    currentRun_ = run;
    emit started(parsed.target.host, run->resolver, run->questions.size());
    deadlineTimer_.start(deadlineMs_);
    enqueueQuestions(run, 0, run->questions.size());
    return true;
}

void DnsChecker::enqueueQuestions(const std::shared_ptr<Run>& run, int firstIndex, int count) {
    for (int i = 0; i < count; ++i) {
        const int index = firstIndex + i;
        if (index < 0 || index >= run->statuses.size()) continue;
        ++nextQueryId_;
        if (nextQueryId_ == 0) ++nextQueryId_;
        auto* runnable =
            new QuestionRunnable(this, run, index, run->statuses[index].question, nextQueryId_);
        runnable->setAutoDelete(true);
        pool_.start(runnable);
    }
}

void DnsChecker::onQuestionFinished(const std::shared_ptr<Run>& run, int index,
                                     const dnschecker::QuestionStatus& status) {
    if (!run || currentRun_ != run || run->finished ||
        run->cancelled.load(std::memory_order_acquire)) {
        return;
    }
    if (index < 0 || index >= run->statuses.size()) return;
    run->statuses[index] = status;
    if (index < run->done.size()) run->done[index] = true;
    ++run->completed;
    emit progress(run->completed, run->statuses.size());
    if (run->completed < run->statuses.size()) return;

    if (run->phase == 1 && run->target.kind == dnschecker::InputKind::Host) {
        QVector<QString> addresses;
        for (const dnschecker::QuestionStatus& statusItem : run->statuses) {
            for (const dnschecker::Answer& answer : statusItem.answers) {
                if (answer.type != QStringLiteral("A") && answer.type != QStringLiteral("AAAA")) {
                    continue;
                }
                bool ok = false;
                dnschecker::reverseOwner(answer.value, &ok);
                if (ok) addresses.push_back(answer.value);
            }
        }
        const dnschecker::PtrPlan ptrPlan = dnschecker::planPtrQuestions(addresses);
        if (!ptrPlan.questions.isEmpty()) {
            const int firstIndex = run->statuses.size();
            for (const dnschecker::Question& question : ptrPlan.questions) {
                dnschecker::QuestionStatus pending;
                pending.question = question;
                run->statuses.push_back(pending);
                run->done.push_back(false);
            }
            run->phase = 2;
            emit progress(run->completed, run->statuses.size());
            enqueueQuestions(run, firstIndex, run->statuses.size() - firstIndex);
            return;
        }
        run->ptrSkipReason = ptrPlan.skippedReason;
    }
    finishRun(run);
}

void DnsChecker::onDeadline() {
    const std::shared_ptr<Run> run = currentRun_;
    if (!run || run->finished) return;
    run->cancelled.store(true, std::memory_order_release);
    pool_.clear();
    for (int i = 0; i < run->statuses.size(); ++i) {
        if (i < run->done.size() && run->done[i]) continue;
        dnschecker::QuestionStatus status;
        status.question = run->statuses[i].question;
        status.state = dnschecker::QuestionStatus::State::Timeout;
        status.detail = QCoreApplication::translate("DnsChecker", "Timed out");
        run->statuses[i] = status;
        if (i < run->done.size()) run->done[i] = true;
    }
    run->completed = run->statuses.size();
    finishRun(run);
}

void DnsChecker::finishRun(const std::shared_ptr<Run>& run) {
    if (!run || currentRun_ != run || run->finished) return;
    run->finished = true;
    deadlineTimer_.stop();

    dnschecker::Result result;
    result.host = run->target.host;
    result.resolver = run->resolver;
    result.statuses = run->statuses;
    result.ptrSkipReason = run->ptrSkipReason;
    result.complete = true;

    QVector<dnschecker::Answer> rows;
    QSet<QString> seen;
    for (const dnschecker::QuestionStatus& status : run->statuses) {
        for (const dnschecker::Answer& answer : status.answers) {
            const QString key =
                answer.name + QChar(0x1f) + answer.type + QChar(0x1f) + answer.value;
            if (seen.contains(key)) continue;
            seen.insert(key);
            rows.push_back(answer);
        }
    }
    std::stable_sort(rows.begin(), rows.end(),
                     [](const dnschecker::Answer& a, const dnschecker::Answer& b) {
                         return a.ttl < b.ttl;
                     });
    result.rows = rows;

    lastResult_ = result;
    currentRun_.reset();
    emit finished(result);
}

dnschecker::QuestionStatus DnsChecker::evaluateReply(const dnschecker::Question& question,
                                                      uint16_t id, bool exchangeOk,
                                                      const dns::Bytes& response,
                                                      const std::string& exchangeError) const {
    using State = dnschecker::QuestionStatus::State;
    dnschecker::QuestionStatus status;
    status.question = question;
    if (!exchangeOk) {
        status.state = State::Timeout;
        status.detail = exchangeError.empty() ? QCoreApplication::translate("DnsChecker", "Timed out")
                                               : QString::fromStdString(exchangeError);
        return status;
    }
    dns::ParsedMessage message;
    if (!dns::parseMessage(response, message)) {
        status.state = State::Malformed;
        status.detail = QCoreApplication::translate("DnsChecker", "Malformed response");
        return status;
    }
    const dns::Bytes query = dns::makeQuery(id, question.owner.toStdString(), question.type);
    if (query.empty() || !dns::isResponseFor(response, query)) {
        status.state = State::WrongResponse;
        status.detail = QCoreApplication::translate("DnsChecker", "Response did not match the question");
        return status;
    }
    if (message.tc) {
        status.state = State::Truncated;
        status.detail = QCoreApplication::translate("DnsChecker", "Truncated response");
        return status;
    }
    if (message.rcode == dns::kRcodeNxDomain) {
        status.state = State::NxDomain;
        status.detail = QStringLiteral("NXDOMAIN");
        return status;
    }
    if (message.rcode == dns::kRcodeServFail) {
        status.state = State::ServFail;
        status.detail = QStringLiteral("SERVFAIL");
        return status;
    }
    if (message.rcode == dns::kRcodeRefused) {
        status.state = State::Refused;
        status.detail = QStringLiteral("REFUSED");
        return status;
    }
    if (message.rcode != dns::kRcodeNoError) {
        status.state = State::Error;
        status.detail = QString::fromStdString(dns::rcodeName(message.rcode));
        return status;
    }

    QStringList accepted;
    accepted << question.owner.toLower();
    bool changed = true;
    while (changed) {
        changed = false;
        for (const dns::Record& record : message.answers) {
            if (record.type != dns::kTypeCname) continue;
            const QString owner = QString::fromStdString(record.name);
            if (!accepted.contains(owner)) continue;
            const std::string prefix = "Target: ";
            if (record.dataFormatted.rfind(prefix, 0) != 0) continue;
            const QString target = QString::fromStdString(record.dataFormatted.substr(prefix.size()));
            if (!target.isEmpty() && !accepted.contains(target)) {
                accepted << target;
                changed = true;
            }
        }
    }

    int matching = 0;
    for (const dns::Record& record : message.answers) {
        const QString owner = QString::fromStdString(record.name);
        if (!accepted.contains(owner)) continue;
        const bool isAlias = record.type == dns::kTypeCname;
        const bool isAsked = record.type == question.type;
        if (!isAlias && !isAsked) continue;
        dnschecker::Answer answer;
        answer.name = owner;
        answer.type = QString::fromStdString(dns::typeName(record.type));
        answer.ttl = record.ttl;
        answer.value = QString::fromStdString(record.dataFormatted);
        status.answers.push_back(answer);
        if (isAsked) ++matching;
    }
    if (matching == 0) {
        status.state = State::NoData;
        status.detail = QCoreApplication::translate("DnsChecker", "No records");
    } else {
        status.state = State::Ok;
    }
    return status;
}
