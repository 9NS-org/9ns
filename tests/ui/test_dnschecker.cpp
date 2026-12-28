#include <QtTest/QtTest>

#include <QClipboard>
#include <QElapsedTimer>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTabWidget>
#include <QFile>
#include <QSettings>

#include <atomic>
#include <functional>
#include <mutex>
#include <thread>

#include "DnsFixtures.h"
#include "core/config/Config.h"
#include "core/wire/DnsMessage.h"
#include "ui/models/DnsChecker.h"
#include "ui/models/DnsCheckerCsv.h"
#include "ui/pages/DnsCheckerPage.h"
#include "ui/pages/ServersPoolsPage.h"

namespace {

using namespace dnschecker;

struct TestRecord {
    QString owner;
    uint16_t type = 0;
    uint32_t ttl = 60;
    dns::Bytes rdata;
};

dns::Bytes txtRdata(const QString& text) {
    const QByteArray bytes = text.toUtf8();
    dns::Bytes out;
    int offset = 0;
    do {
        const int remaining = bytes.size() - offset;
        const int length = qMin(remaining, 255);
        out.push_back(static_cast<uint8_t>(length));
        out.insert(out.end(), bytes.begin() + offset, bytes.begin() + offset + length);
        offset += length;
    } while (offset < bytes.size());
    return out;
}

dns::Bytes nameRdata(const QString& name) {
    dns::Bytes out;
    testdns::appendName(out, name.toStdString());
    return out;
}

dns::Bytes makeReply(const dns::Bytes& query, const QVector<TestRecord>& answers,
                      uint8_t rcode = 0, bool tc = false,
                      const QVector<TestRecord>& additionals = {}) {
    dns::Query parsed;
    if (!dns::parseQuery(query, parsed)) return {};
    dns::Bytes response;
    testdns::appendU16(response, parsed.id);
    testdns::appendU16(response, static_cast<uint16_t>(0x8000 | 0x0080 | (tc ? 0x0200 : 0) | (rcode & 0x0f)));
    testdns::appendU16(response, 1);
    testdns::appendU16(response, static_cast<uint16_t>(answers.size()));
    testdns::appendU16(response, 0);
    testdns::appendU16(response, static_cast<uint16_t>(additionals.size()));
    response.insert(response.end(), query.begin() + static_cast<std::ptrdiff_t>(dns::kHeaderSize),
                     query.begin() + static_cast<std::ptrdiff_t>(parsed.questionEnd));
    auto appendRecords = [&response](const QVector<TestRecord>& records) {
        for (const TestRecord& record : records) {
            if (record.owner.isEmpty()) {
                response.push_back(0xC0);
                response.push_back(0x0C);
            } else {
                testdns::appendName(response, record.owner.toStdString());
            }
            testdns::appendU16(response, record.type);
            testdns::appendU16(response, 1);
            testdns::appendU32(response, record.ttl);
            testdns::appendU16(response, static_cast<uint16_t>(record.rdata.size()));
            response.insert(response.end(), record.rdata.begin(), record.rdata.end());
        }
    };
    appendRecords(answers);
    appendRecords(additionals);
    return response;
}

dns::Bytes wrongQuestionReply(const dns::Bytes& query) {
    dns::Query parsed;
    if (!dns::parseQuery(query, parsed)) return {};
    dns::Bytes response(query.begin(), query.begin() + static_cast<std::ptrdiff_t>(dns::kHeaderSize));
    response[2] = 0x81;
    response[3] = 0x80;
    response[7] = 0;
    testdns::appendName(response, "other.example");
    testdns::appendU16(response, parsed.type);
    testdns::appendU16(response, 1);
    return response;
}

struct Asked {
    std::mutex mutex;
    QVector<Question> questions;
    void add(const dns::Bytes& query) {
        dns::Query parsed;
        if (!dns::parseQuery(query, parsed)) return;
        std::lock_guard<std::mutex> lock(mutex);
        questions.push_back({QString::fromStdString(parsed.name), parsed.type});
    }
    QVector<Question> take() {
        std::lock_guard<std::mutex> lock(mutex);
        const QVector<Question> copy = questions;
        questions.clear();
        return copy;
    }
    int count() {
        std::lock_guard<std::mutex> lock(mutex);
        return questions.size();
    }
};

DnsChecker::Exchange exchangeFrom(std::function<dns::Bytes(const dns::Bytes&)> handler,
                                   Asked* asked = nullptr) {
    return [handler = std::move(handler), asked](const dns::Bytes& query, dns::Bytes& response,
                                                 std::string& error) {
        if (asked) asked->add(query);
        response = handler(query);
        if (response.empty()) {
            error = "no reply";
            return false;
        }
        return true;
    };
}

void drainEvents(int ms = 50) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
}

bool waitForFinished(DnsChecker* checker, QSignalSpy& spy, int timeout = 5000) {
    if (spy.count() > 0) return true;
    return spy.wait(timeout);
}

}

class TestDnsChecker : public QObject {
    Q_OBJECT

private slots:
    void urlExtractsOnlyHost();
    void acceptsBareHostsTrailingDotIdnIpLiterals();
    void rejectsInvalidInput();
    void plansExactQuestions();
    void plansPtrQuestions();
    void stoppedEngineRejectsWithoutTraffic();
    void distinguishesReplyOutcomes();
    void matchesAliasChainAndIgnoresAdditionalGlue();
    void plansPtrFromReturnedAddresses();
    void boundsConcurrencyAndDeadline();
    void slowFirstSearchCannotOverwriteSecond();
    void destroyingDuringLookupIsSafe();
    void csvEscapesAndProtectsFormulas();
    void pageShowsInlineStatesAndResults();
    void pageReplacesSearchAndDisablesPendingExport();
    void pageExportsVisibleRowsAtomically();
    void pageHandlesCancelAndWriteErrors();
    void serversPoolsPageOwnsOnePersistentDnsCheckerTab();
};

void TestDnsChecker::urlExtractsOnlyHost() {
    const InputResult result = parseInput(QStringLiteral("https://Shop.Example.org:8443/cart?token=private#x"));
    QVERIFY(result.ok);
    QCOMPARE(result.target.host, QStringLiteral("shop.example.org"));
    QCOMPARE(result.target.kind, InputKind::Host);
    QVERIFY(result.error.isEmpty());
    QVERIFY(!result.target.host.contains(QStringLiteral("token")));
    QVERIFY(!result.target.host.contains(QStringLiteral("/cart")));
}

void TestDnsChecker::acceptsBareHostsTrailingDotIdnIpLiterals() {
    auto checkHost = [](const QString& input, const QString& expected) {
        const InputResult result = parseInput(input);
        QVERIFY2(result.ok, qPrintable(input));
        QCOMPARE(result.target.host, expected);
    };
    checkHost(QStringLiteral("example.org"), QStringLiteral("example.org"));
    checkHost(QStringLiteral("  Example.ORG.  "), QStringLiteral("example.org"));
    checkHost(QStringLiteral("http://example.org/path"), QStringLiteral("example.org"));
    checkHost(QStringLiteral("b\u00fccher.example"), QStringLiteral("xn--bcher-kva.example"));
    checkHost(QStringLiteral("_sip._tcp.example.org"), QStringLiteral("_sip._tcp.example.org"));
    checkHost(QStringLiteral("_sip._udp.example.org"), QStringLiteral("_sip._udp.example.org"));

    const InputResult v4 = parseInput(QStringLiteral("192.0.2.1"));
    QVERIFY(v4.ok);
    QCOMPARE(v4.target.kind, InputKind::IPv4);
    QCOMPARE(v4.target.host, QStringLiteral("192.0.2.1"));

    const InputResult v6 = parseInput(QStringLiteral("2001:0db8:0:0:0:0:0:1"));
    QVERIFY(v6.ok);
    QCOMPARE(v6.target.kind, InputKind::IPv6);
    QCOMPARE(v6.target.host, QStringLiteral("2001:db8::1"));

    const InputResult urlV6 = parseInput(QStringLiteral("https://[2001:db8::1]:8443/path"));
    QVERIFY(urlV6.ok);
    QCOMPARE(urlV6.target.kind, InputKind::IPv6);
    QCOMPARE(urlV6.target.host, QStringLiteral("2001:db8::1"));

    const InputResult reverse = parseInput(QStringLiteral("1.2.0.192.in-addr.arpa"));
    QVERIFY(reverse.ok);
    QCOMPARE(reverse.target.kind, InputKind::Reverse);
}

void TestDnsChecker::rejectsInvalidInput() {
    const QStringList badInputs = {
        QStringLiteral(""),
        QStringLiteral("   "),
        QStringLiteral("https://"),
        QStringLiteral("https:///path"),
        QStringLiteral("https://user:secret@example.org/private?token=private"),
        QStringLiteral("ftp://example.org/file"),
        QStringLiteral("dns:1.1.1.1"),
        QStringLiteral("mailto:user@example.org"),
        QStringLiteral("bad..example.org"),
        QStringLiteral("-bad.example.org"),
        QStringLiteral("bad-.example.org"),
        QStringLiteral("bad_label.example.org"),
        QStringLiteral("example.org.."),
        QString(QStringLiteral("a.")).repeated(126) + QStringLiteral("example"),
    };
    for (const QString& input : badInputs) {
        const InputResult result = parseInput(input);
        QVERIFY2(!result.ok, qPrintable(input));
        QVERIFY2(!result.error.isEmpty(), qPrintable(input));
        QVERIFY2(!result.error.contains(QStringLiteral("secret")), qPrintable(input));
        QVERIFY2(!result.error.contains(QStringLiteral("token")), qPrintable(input));
    }
    QVERIFY(!parseInput(QStringLiteral("exa mple.org")).ok);
    QVERIFY(!parseInput(QStringLiteral("https://user:secret@example.org")).ok);
}

void TestDnsChecker::plansExactQuestions() {
    Target target;
    target.kind = InputKind::Host;
    target.host = QStringLiteral("example.org");
    const QVector<Question> questions = planQuestions(target);
    QCOMPARE(questions.size(), 12);
    const QVector<uint16_t> expected = {
        dns::kTypeA,   dns::kTypeAaaa, dns::kTypeHttps, dns::kTypeCname, dns::kTypeMx, dns::kTypeNs,
        dns::kTypeTxt, dns::kTypeSrv,  dns::kTypeSoa,   dns::kTypeCaa,   dns::kTypeDs, dns::kTypeDnskey,
    };
    for (int i = 0; i < expected.size(); ++i) {
        QCOMPARE(questions[i].owner, QStringLiteral("example.org"));
        QCOMPARE(questions[i].type, expected[i]);
        QVERIFY(questions[i].type != dns::kTypeAny);
    }
    Target srv;
    srv.kind = InputKind::Host;
    srv.host = QStringLiteral("_sip._tcp.example.org");
    const QVector<Question> srvQuestions = planQuestions(srv);
    QCOMPARE(srvQuestions.size(), 12);
    for (const Question& q : srvQuestions) QCOMPARE(q.owner, srv.host);
}

void TestDnsChecker::plansPtrQuestions() {
    bool ok = false;
    QCOMPARE(reverseOwner(QStringLiteral("192.0.2.1"), &ok), QStringLiteral("1.2.0.192.in-addr.arpa"));
    QVERIFY(ok);
    ok = false;
    const QString v6 = reverseOwner(QStringLiteral("2001:db8::1"), &ok);
    QVERIFY(ok);
    QCOMPARE(v6, QStringLiteral("1.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.0.8.b.d.0.1.0.0.2.ip6.arpa"));
    QVERIFY(reverseOwner(QStringLiteral("not-an-address"), &ok).isEmpty());
    QVERIFY(!ok);

    const PtrPlan plan = planPtrQuestions({QStringLiteral("192.0.2.1"), QStringLiteral("192.0.2.1"),
                                            QStringLiteral("2001:db8::1")});
    QCOMPARE(plan.questions.size(), 2);
    QCOMPARE(plan.questions[0].owner, QStringLiteral("1.2.0.192.in-addr.arpa"));
    QCOMPARE(plan.questions[0].type, dns::kTypePtr);
    QCOMPARE(plan.questions[1].owner, v6);
    QVERIFY(plan.skippedReason.isEmpty());

    const PtrPlan skipped = planPtrQuestions({});
    QVERIFY(skipped.questions.isEmpty());
    QVERIFY(!skipped.skippedReason.isEmpty());
    QVERIFY(skipped.skippedReason.contains(QStringLiteral("PTR")));

    Target literal;
    literal.kind = InputKind::IPv4;
    literal.host = QStringLiteral("192.0.2.1");
    const QVector<Question> literalQuestions = planQuestions(literal);
    QCOMPARE(literalQuestions.size(), 1);
    QCOMPARE(literalQuestions[0].owner, QStringLiteral("1.2.0.192.in-addr.arpa"));
    QCOMPARE(literalQuestions[0].type, dns::kTypePtr);

    Target reverse;
    reverse.kind = InputKind::Reverse;
    reverse.host = QStringLiteral("1.2.0.192.in-addr.arpa");
    const QVector<Question> reverseQuestions = planQuestions(reverse);
    QCOMPARE(reverseQuestions.size(), 1);
    QCOMPARE(reverseQuestions[0].owner, literalQuestions[0].owner);
    QCOMPARE(reverseQuestions[0].type, dns::kTypePtr);
}

void TestDnsChecker::stoppedEngineRejectsWithoutTraffic() {
    DnsChecker checker;
    checker.setEndpointProvider([] { return DnsChecker::Endpoint{}; });
    QSignalSpy rejected(&checker, &DnsChecker::rejected);
    QSignalSpy finished(&checker, &DnsChecker::finished);
    QVERIFY(!checker.check(QStringLiteral("example.org")));
    QCOMPARE(rejected.count(), 1);
    QCOMPARE(rejected.at(0).at(0).toString(), QStringLiteral("Start 9NS to check DNS"));
    QCOMPARE(finished.count(), 0);

    DnsCheckerPage page;
    page.setEndpointProvider([] { return DnsChecker::Endpoint{}; });
    auto* input = page.findChild<QLineEdit*>(QStringLiteral("dnsCheckerInput"));
    auto* checkButton = page.findChild<QPushButton*>(QStringLiteral("dnsCheckerCheckButton"));
    auto* message = page.findChild<QLabel*>(QStringLiteral("dnsCheckerMessage"));
    auto* exportButton = page.findChild<QPushButton*>(QStringLiteral("dnsCheckerExportButton"));
    QVERIFY(input && checkButton && message && exportButton);
    input->setText(QStringLiteral("example.org"));
    checkButton->click();
    QCOMPARE(message->text(), QStringLiteral("Start 9NS to check DNS"));
    QVERIFY(!exportButton->isEnabled());
}

void TestDnsChecker::distinguishesReplyOutcomes() {
    DnsChecker checker;
    checker.setEndpoint({QStringLiteral("127.0.0.1:5353"),
                          exchangeFrom([](const dns::Bytes& query) {
                              dns::Query parsed;
                              if (!dns::parseQuery(query, parsed)) return dns::Bytes{};
                              switch (parsed.type) {
                                  case dns::kTypeA:
                                      return makeReply(query, {{QString(), dns::kTypeA, 300, {192, 0, 2, 1}}});
                                  case dns::kTypeAaaa:
                                      return makeReply(query, {});
                                  case dns::kTypeHttps:
                                      return makeReply(query, {}, dns::kRcodeServFail);
                                  case dns::kTypeCname:
                                      return makeReply(query, {}, dns::kRcodeNxDomain);
                                  case dns::kTypeMx:
                                      return makeReply(query, {}, dns::kRcodeRefused);
                                  case dns::kTypeSrv:
                                      return wrongQuestionReply(query);
                                  case dns::kTypeSoa:
                                      return dns::Bytes{1, 2, 3};
                                  case dns::kTypeCaa:
                                      return makeReply(query, {}, 0, /*tc=*/true);
                                  case dns::kTypeDs:
                                      return dns::Bytes{};  // exchange failure -> timeout
                                  case dns::kTypeTxt:
                                      return makeReply(query, {{QString(), dns::kTypeTxt, 30, txtRdata(QStringLiteral("ok"))}});
                                  default:
                                      return makeReply(query, {});
                              }
                          })});
    QSignalSpy finished(&checker, &DnsChecker::finished);
    QVERIFY(checker.check(QStringLiteral("example.org")));
    QVERIFY(waitForFinished(&checker, finished));
    const auto result = finished.at(0).at(0).value<dnschecker::Result>();
    QCOMPARE(result.statuses.size(), 13);
    auto stateFor = [&result](uint16_t type) {
        for (const QuestionStatus& status : result.statuses) {
            if (status.question.type == type) return status.state;
        }
        return QuestionStatus::State::Error;
    };
    QCOMPARE(stateFor(dns::kTypeA), QuestionStatus::State::Ok);
    QCOMPARE(stateFor(dns::kTypeTxt), QuestionStatus::State::Ok);
    QCOMPARE(stateFor(dns::kTypeAaaa), QuestionStatus::State::NoData);
    QCOMPARE(stateFor(dns::kTypeHttps), QuestionStatus::State::ServFail);
    QCOMPARE(stateFor(dns::kTypeCname), QuestionStatus::State::NxDomain);
    QCOMPARE(stateFor(dns::kTypeMx), QuestionStatus::State::Refused);
    QCOMPARE(stateFor(dns::kTypeSrv), QuestionStatus::State::WrongResponse);
    QCOMPARE(stateFor(dns::kTypeSoa), QuestionStatus::State::Malformed);
    QCOMPARE(stateFor(dns::kTypeCaa), QuestionStatus::State::Truncated);
    QCOMPARE(stateFor(dns::kTypeDs), QuestionStatus::State::Timeout);
    QCOMPARE(stateFor(dns::kTypeDnskey), QuestionStatus::State::NoData);
    // Other successful types are retained.
    QVERIFY(result.rows.size() >= 2);
}

void TestDnsChecker::matchesAliasChainAndIgnoresAdditionalGlue() {
    DnsChecker checker;
    checker.setEndpoint({QStringLiteral("127.0.0.1:5353"),
                          exchangeFrom([](const dns::Bytes& query) {
                              dns::Query parsed;
                              if (!dns::parseQuery(query, parsed)) return dns::Bytes{};
                              if (parsed.type == dns::kTypeA) {
                                  return makeReply(query, {
                                      {QString(), dns::kTypeCname, 10, nameRdata(QStringLiteral("alias.example.org"))},
                                      {QStringLiteral("alias.example.org"), dns::kTypeA, 20, {192, 0, 2, 7}},
                                  });
                              }
                              if (parsed.type == dns::kTypeNs) {
                                  return makeReply(query, {}, 0, false,
                                                    {{QString(), dns::kTypeA, 60, {192, 0, 2, 9}}});
                              }
                              if (parsed.type == dns::kTypePtr) {
                                  return makeReply(query, {{QString(), dns::kTypePtr, 900,
                                                              nameRdata(QStringLiteral("host.example.org"))}});
                              }
                              return makeReply(query, {});
                          })});
    QSignalSpy finished(&checker, &DnsChecker::finished);
    QVERIFY(checker.check(QStringLiteral("example.org")));
    QVERIFY(waitForFinished(&checker, finished));
    const auto result = finished.at(0).at(0).value<dnschecker::Result>();
    QVERIFY(result.complete);
    QCOMPARE(result.rows.size(), 3);  // CNAME, A and PTR
    bool sawCname = false;
    bool sawA = false;
    bool sawPtr = false;
    bool sawGlue = false;
    for (const Answer& answer : result.rows) {
        if (answer.type == QStringLiteral("CNAME")) sawCname = true;
        if (answer.type == QStringLiteral("A") && answer.value == QStringLiteral("192.0.2.7")) sawA = true;
        if (answer.type == QStringLiteral("A") && answer.value == QStringLiteral("192.0.2.9")) sawGlue = true;
        if (answer.type == QStringLiteral("PTR") &&
            answer.name == QStringLiteral("7.2.0.192.in-addr.arpa")) sawPtr = true;
    }
    QVERIFY(sawCname);
    QVERIFY(sawA);
    QVERIFY(!sawGlue);
    QVERIFY(sawPtr);
    bool nsNoData = false;
    for (const QuestionStatus& status : result.statuses) {
        if (status.question.type == dns::kTypeNs) {
            nsNoData = status.state == QuestionStatus::State::NoData && status.answers.isEmpty();
        }
    }
    QVERIFY(nsNoData);
}

void TestDnsChecker::plansPtrFromReturnedAddresses() {
    DnsChecker checker;
    Asked asked;
    checker.setEndpoint({QStringLiteral("127.0.0.1:5353"), exchangeFrom(
        [](const dns::Bytes& query) {
            dns::Query parsed;
            if (!dns::parseQuery(query, parsed)) return dns::Bytes{};
            if (parsed.type == dns::kTypeA) {
                return makeReply(query, {
                    {QString(), dns::kTypeA, 60, {192, 0, 2, 1}},
                    {QString(), dns::kTypeA, 60, {192, 0, 2, 1}},
                });
            }
            if (parsed.type == dns::kTypeAaaa) {
                return makeReply(query, {{QString(), dns::kTypeAaaa, 60,
                                           {0x20, 0x01, 0x0d, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}}});
            }
            if (parsed.type == dns::kTypePtr) {
                return makeReply(query, {{QString(), dns::kTypePtr, 600,
                                            nameRdata(QStringLiteral("host.example.org"))}});
            }
            return makeReply(query, {});
        },
        &asked)});
    QSignalSpy finished(&checker, &DnsChecker::finished);
    QVERIFY(checker.check(QStringLiteral("example.org")));
    QVERIFY(waitForFinished(&checker, finished));
    const QVector<Question> questions = asked.take();
    QCOMPARE(questions.size(), 14);  // 12 types + 2 distinct PTR owners
    int ptrCount = 0;
    for (const Question& q : questions) {
        if (q.type == dns::kTypePtr) ++ptrCount;
    }
    QCOMPARE(ptrCount, 2);
    const auto result = finished.at(0).at(0).value<dnschecker::Result>();
    QVERIFY(result.ptrSkipReason.isEmpty());
    QCOMPARE(result.rows.size(), 4);
    DnsChecker emptyChecker;
    emptyChecker.setEndpoint({QStringLiteral("127.0.0.1:5353"), exchangeFrom([](const dns::Bytes& query) { return makeReply(query, {}); })});
    QSignalSpy emptyFinished(&emptyChecker, &DnsChecker::finished);
    QVERIFY(emptyChecker.check(QStringLiteral("example.org")));
    QVERIFY(waitForFinished(&emptyChecker, emptyFinished));
    const auto emptyResult = emptyFinished.at(0).at(0).value<dnschecker::Result>();
    QVERIFY(!emptyResult.ptrSkipReason.isEmpty());
    QVERIFY(emptyResult.rows.isEmpty());
}

void TestDnsChecker::boundsConcurrencyAndDeadline() {
    std::atomic<int> inFlight{0};
    std::atomic<int> maxInFlight{0};
    DnsChecker checker;
    checker.setMaxConcurrency(2);
    checker.setEndpoint({QStringLiteral("127.0.0.1:5353"),
                          [&](const dns::Bytes& query, dns::Bytes& response, std::string&) {
                              const int now = ++inFlight;
                              int previous = maxInFlight.load();
                              while (now > previous && !maxInFlight.compare_exchange_weak(previous, now)) {}
                              std::this_thread::sleep_for(std::chrono::milliseconds(15));
                              response = makeReply(query, {});
                              --inFlight;
                              return true;
                          }});
    QSignalSpy finished(&checker, &DnsChecker::finished);
    QVERIFY(checker.check(QStringLiteral("example.org")));
    QVERIFY(waitForFinished(&checker, finished));
    QVERIFY(maxInFlight.load() <= 2);
    QVERIFY(maxInFlight.load() >= 1);
    DnsChecker slow;
    slow.setDeadlineMs(60);
    slow.setEndpoint({QStringLiteral("127.0.0.1:5353"),
                       [](const dns::Bytes&, dns::Bytes&, std::string&) {
                           std::this_thread::sleep_for(std::chrono::milliseconds(180));
                           return false;
                       }});
    QSignalSpy slowFinished(&slow, &DnsChecker::finished);
    QVERIFY(slow.check(QStringLiteral("example.org")));
    QVERIFY(slowFinished.wait(3000));
    const auto result = slowFinished.at(0).at(0).value<dnschecker::Result>();
    QVERIFY(result.complete);
    QCOMPARE(result.statuses.size(), 12);
    for (const QuestionStatus& status : result.statuses) {
        QCOMPARE(status.state, QuestionStatus::State::Timeout);
    }
}

void TestDnsChecker::slowFirstSearchCannotOverwriteSecond() {
    std::atomic<bool> firstStarted{false};
    DnsChecker checker;
    checker.setMaxConcurrency(4);
    checker.setEndpoint({QStringLiteral("127.0.0.1:5353"),
                          [&](const dns::Bytes& query, dns::Bytes& response, std::string& error) {
                              dns::Query parsed;
                              if (!dns::parseQuery(query, parsed)) {
                                  error = "bad query";
                                  return false;
                              }
                              if (parsed.name.rfind("first.", 0) == 0) {
                                  firstStarted.store(true);
                                  std::this_thread::sleep_for(std::chrono::milliseconds(180));
                              }
                              response = makeReply(query, {{QString(), dns::kTypeA, 30, {192, 0, 2, 1}}});
                              return true;
                          }});
    QSignalSpy finished(&checker, &DnsChecker::finished);
    QVERIFY(checker.check(QStringLiteral("first.example")));
    QElapsedTimer waitStart;
    waitStart.start();
    while (!firstStarted.load() && waitStart.elapsed() < 1000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    QVERIFY(firstStarted.load());

    QVERIFY(checker.check(QStringLiteral("second.example")));
    QVERIFY(waitForFinished(&checker, finished));
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 1000);
    drainEvents(250);
    QCOMPARE(finished.count(), 1);
    const auto result = finished.at(0).at(0).value<dnschecker::Result>();
    QCOMPARE(result.host, QStringLiteral("second.example"));
    QVERIFY(result.rows.size() >= 1);
    for (const Answer& answer : result.rows) {
        QVERIFY(!answer.name.startsWith(QStringLiteral("first")));
    }
}

void TestDnsChecker::destroyingDuringLookupIsSafe() {
    auto* checker = new DnsChecker();
    checker->setEndpoint({QStringLiteral("127.0.0.1:5353"),
                           [](const dns::Bytes&, dns::Bytes&, std::string&) {
                               std::this_thread::sleep_for(std::chrono::milliseconds(80));
                               return false;
                           }});
    QVERIFY(checker->check(QStringLiteral("example.org")));
    delete checker;
    drainEvents(120);
    QVERIFY(true);
}

void TestDnsChecker::csvEscapesAndProtectsFormulas() {
    QCOMPARE(csvHeader(), QStringLiteral("Name,Type,TTL,Value"));
    const QString longValue = QStringLiteral("x").repeated(1200);
    const QVector<Answer> rows = {
        {QStringLiteral("=evil.example"), QStringLiteral("TXT"), 60,
         QStringLiteral("=cmd|' /C calc'!A0,\"quoted\"\nsecond line")},
        {QStringLiteral("plain.example"), QStringLiteral("TXT"), 300, longValue},
        {QStringLiteral("+plus.example"), QStringLiteral("TXT"), 5, QStringLiteral("@at")},
    };
    const QByteArray csv = serializeCsv(rows);
    const QString text = QString::fromUtf8(csv);
    QVERIFY(text.startsWith(QStringLiteral("Name,Type,TTL,Value\r\n")));
    QVERIFY(text.endsWith(QStringLiteral("\r\n")));
    QVERIFY(text.contains(QStringLiteral("'=evil.example")));
    QVERIFY(text.contains(QStringLiteral("'=cmd|' /C calc'!A0,\"\"quoted\"\"\nsecond line")));
    QVERIFY(text.contains(QStringLiteral("'+plus.example")));
    QVERIFY(text.contains(QStringLiteral("'@at")));
    QVERIFY(text.contains(longValue));
    QVERIFY(!text.contains(QStringLiteral("token=private")));
    QVERIFY(!text.contains(QStringLiteral("https://")));
    QCOMPARE(text.count(QStringLiteral("\r\n")), 4);
    QCOMPARE(rows[0].value, QStringLiteral("=cmd|' /C calc'!A0,\"quoted\"\nsecond line"));
}

namespace {

DnsChecker::Exchange pageExchange(Asked* asked = nullptr) {
    const QString txtValue = QStringLiteral("<b>bold</b> ") + QStringLiteral("long").repeated(200);
    return exchangeFrom(
        [txtValue](const dns::Bytes& query) {
            dns::Query parsed;
            if (!dns::parseQuery(query, parsed)) return dns::Bytes{};
            if (parsed.type == dns::kTypeA) {
                return makeReply(query, {
                    {QString(), dns::kTypeCname, 10, nameRdata(QStringLiteral("alias.example.org"))},
                    {QStringLiteral("alias.example.org"), dns::kTypeA, 10, {192, 0, 2, 1}},
                });
            }
            if (parsed.type == dns::kTypeAaaa) {
                return makeReply(query, {
                    {QString(), dns::kTypeCname, 10, nameRdata(QStringLiteral("alias.example.org"))},
                });
            }
            if (parsed.type == dns::kTypeTxt) {
                return makeReply(query, {{QString(), dns::kTypeTxt, 2, txtRdata(txtValue)}});
            }
            if (parsed.type == dns::kTypeMx) {
                return makeReply(query, {}, dns::kRcodeServFail);
            }
            if (parsed.type == dns::kTypePtr) {
                return makeReply(query, {{QString(), dns::kTypePtr, 100,
                                            nameRdata(QStringLiteral("host.example.org"))}});
            }
            return makeReply(query, {});
        },
        asked);
}

void runPageLookup(DnsCheckerPage& page, const QString& input) {
    auto* inputEdit = page.findChild<QLineEdit*>(QStringLiteral("dnsCheckerInput"));
    auto* checkButton = page.findChild<QPushButton*>(QStringLiteral("dnsCheckerCheckButton"));
    QVERIFY(inputEdit && checkButton);
    QSignalSpy finished(&page, &DnsCheckerPage::lookupFinished);
    inputEdit->setText(input);
    checkButton->click();
    QVERIFY(finished.wait(5000));
}

}

void TestDnsChecker::pageShowsInlineStatesAndResults() {
    DnsCheckerPage page;
    page.setEndpoint({QStringLiteral("127.0.0.1:5353"), pageExchange()});
    auto* hostLabel = page.findChild<QLabel*>(QStringLiteral("dnsCheckerHost"));
    auto* resolverLabel = page.findChild<QLabel*>(QStringLiteral("dnsCheckerResolver"));
    auto* progressLabel = page.findChild<QLabel*>(QStringLiteral("dnsCheckerProgress"));
    auto* message = page.findChild<QLabel*>(QStringLiteral("dnsCheckerMessage"));
    auto* table = page.findChild<QTableWidget*>(QStringLiteral("dnsCheckerResults"));
    auto* exportButton = page.findChild<QPushButton*>(QStringLiteral("dnsCheckerExportButton"));
    QVERIFY(hostLabel && resolverLabel && progressLabel && message && table && exportButton);
    QVERIFY(!page.findChild<QLabel*>(QStringLiteral("dnsCheckerTypeStatus")));

    runPageLookup(page, QStringLiteral("https://Shop.Example.org:8443/cart?token=private#x"));
    QCOMPARE(hostLabel->text(), QStringLiteral("Host: shop.example.org"));
    QCOMPARE(resolverLabel->text(), QStringLiteral("Resolver: 127.0.0.1:5353"));
    QCOMPARE(progressLabel->text(), QStringLiteral("Completed 13 of 13"));
    QVERIFY(message->text().isEmpty());
    QVERIFY(!QApplication::activeModalWidget());
    QCOMPARE(table->rowCount(), 14);
    QCOMPARE(table->item(0, 1)->text(), QStringLiteral("TXT"));
    QCOMPARE(table->item(0, 2)->text(), QStringLiteral("2"));
    QCOMPARE(table->item(1, 2)->text(), QStringLiteral("10"));
    QCOMPARE(table->item(2, 2)->text(), QStringLiteral("10"));
    QCOMPARE(table->item(3, 2)->text(), QStringLiteral("100"));
    QCOMPARE(table->item(3, 1)->text(), QStringLiteral("PTR"));
    QCOMPARE(table->item(3, 0)->text(), QStringLiteral("1.2.0.192.in-addr.arpa"));
    auto hasStatusRow = [&](const QString& type, const QString& value) {
        for (int row = 0; row < table->rowCount(); ++row) {
            if (table->item(row, 2)->text().isEmpty()
                && table->item(row, 1)->text() == type
                && table->item(row, 3)->text() == value) {
                return true;
            }
        }
        return false;
    };
    QVERIFY(hasStatusRow(QStringLiteral("AAAA"), QStringLiteral("No records")));
    QVERIFY(hasStatusRow(QStringLiteral("MX"), QStringLiteral("SERVFAIL")));
    for (int row = 0; row < table->rowCount(); ++row) {
        if (!table->item(row, 2)->text().isEmpty()) continue;
        QVERIFY(table->item(row, 1)->text() != QStringLiteral("A"));
        QVERIFY(table->item(row, 1)->text() != QStringLiteral("TXT"));
        QVERIFY(table->item(row, 1)->text() != QStringLiteral("PTR"));
    }
    QCOMPARE(table->columnCount(), 4);
    QCOMPARE(table->horizontalHeaderItem(0)->text(), QStringLiteral("Name"));
    QCOMPARE(table->horizontalHeaderItem(1)->text(), QStringLiteral("Type"));
    QCOMPARE(table->horizontalHeaderItem(2)->text(), QStringLiteral("TTL (seconds)"));
    QCOMPARE(table->horizontalHeaderItem(3)->text(), QStringLiteral("Value"));
    const QString txtValue = QStringLiteral("<b>bold</b> ") + QStringLiteral("long").repeated(200);
    QStringList txtChunks;
    const QByteArray txtBytes = txtValue.toUtf8();
    for (int offset = 0; offset < txtBytes.size(); offset += 255) {
        txtChunks << QStringLiteral("\"%1\"").arg(QString::fromUtf8(txtBytes.mid(offset, 255)));
    }
    const QString txtDisplay = QStringLiteral("Text: ") + txtChunks.join(QLatin1Char(' '));
    QCOMPARE(table->item(0, 3)->text(), txtDisplay);
    page.show();
    QVERIFY(QTest::qWaitForWindowActive(&page));
    QApplication::clipboard()->setText(QStringLiteral("sentinel"));
    table->selectRow(0);
    table->setCurrentCell(0, 3);
    table->setFocus();
    QApplication::processEvents();
    QTest::keyClick(table, Qt::Key_C, Qt::ControlModifier);
    QApplication::processEvents();
    QCOMPARE(QApplication::clipboard()->text(), txtDisplay);
    page.hide();
    table->sortItems(2, Qt::AscendingOrder);
    QCOMPARE(table->item(0, 2)->text(), QStringLiteral("2"));
    QCOMPARE(table->item(3, 2)->text(), QStringLiteral("100"));
    QVERIFY(table->item(4, 2)->text().isEmpty());

    QCOMPARE(page.displayedRows().size(), 4);
    QVERIFY(exportButton->isEnabled());
    QVERIFY(!QApplication::activeModalWidget());
}

void TestDnsChecker::pageReplacesSearchAndDisablesPendingExport() {
    std::atomic<bool> slowStarted{false};
    Asked asked;
    DnsCheckerPage page;
    page.setEndpoint({QStringLiteral("127.0.0.1:5353"), exchangeFrom(
        [&](const dns::Bytes& query) {
            dns::Query parsed;
            if (!dns::parseQuery(query, parsed)) return dns::Bytes{};
            if (parsed.name == QStringLiteral("slow.example")) {
                slowStarted.store(true);
                std::this_thread::sleep_for(std::chrono::milliseconds(150));
            }
            return makeReply(query, {{QString(), dns::kTypeA, 60, {192, 0, 2, 1}}});
        },
        &asked)});

    auto* input = page.findChild<QLineEdit*>(QStringLiteral("dnsCheckerInput"));
    auto* checkButton = page.findChild<QPushButton*>(QStringLiteral("dnsCheckerCheckButton"));
    auto* exportButton = page.findChild<QPushButton*>(QStringLiteral("dnsCheckerExportButton"));
    auto* table = page.findChild<QTableWidget*>(QStringLiteral("dnsCheckerResults"));
    auto* message = page.findChild<QLabel*>(QStringLiteral("dnsCheckerMessage"));
    QVERIFY(input && checkButton && exportButton && table && message);

    input->setText(QStringLiteral("slow.example"));
    checkButton->click();
    QElapsedTimer timer;
    timer.start();
    while (!slowStarted.load() && timer.elapsed() < 1000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    QVERIFY(slowStarted.load());
    QVERIFY(!exportButton->isEnabled());
    QCOMPARE(table->rowCount(), 0);
    const int askedBeforeInvalid = asked.count();
    QSignalSpy finished(&page, &DnsCheckerPage::lookupFinished);
    input->setText(QStringLiteral("https://user:secret@example.org/private?token=private"));
    checkButton->click();
    QVERIFY(!message->text().isEmpty());
    QVERIFY(!message->text().contains(QStringLiteral("secret")));
    QVERIFY(!message->text().contains(QStringLiteral("token")));
    QVERIFY(!exportButton->isEnabled());
    QCOMPARE(asked.count(), askedBeforeInvalid);
    drainEvents(200);
    input->setText(QStringLiteral("fast.example"));
    checkButton->click();
    QVERIFY(finished.wait(5000));
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 500);
    drainEvents(200);
    QCOMPARE(finished.count(), 1);
    auto* hostLabel = page.findChild<QLabel*>(QStringLiteral("dnsCheckerHost"));
    QCOMPARE(hostLabel->text(), QStringLiteral("Host: fast.example"));
    QVERIFY(table->rowCount() >= 1);
    for (int row = 0; row < table->rowCount(); ++row) {
        QVERIFY(!table->item(row, 0)->text().contains(QStringLiteral("slow")));
    }
    QVERIFY(exportButton->isEnabled());
}

void TestDnsChecker::pageExportsVisibleRowsAtomically() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    DnsCheckerPage page;
    page.setEndpoint({QStringLiteral("127.0.0.1:5353"), pageExchange()});
    runPageLookup(page, QStringLiteral("https://Shop.Example.org:8443/cart?token=private#x"));
    auto* table = page.findChild<QTableWidget*>(QStringLiteral("dnsCheckerResults"));
    auto* exportButton = page.findChild<QPushButton*>(QStringLiteral("dnsCheckerExportButton"));
    auto* message = page.findChild<QLabel*>(QStringLiteral("dnsCheckerMessage"));
    QVERIFY(table && exportButton && message);

    table->sortItems(2, Qt::DescendingOrder);
    int firstAnswerRow = 0;
    while (firstAnswerRow < table->rowCount() && table->item(firstAnswerRow, 2)->text().isEmpty()) {
        ++firstAnswerRow;
    }
    QCOMPARE(table->item(firstAnswerRow, 2)->text(), QStringLiteral("100"));
    QCOMPARE(table->item(table->rowCount() - 1, 2)->text(), QStringLiteral("2"));
    const QString path = dir.filePath(QStringLiteral("visible.csv"));
    QString askedPath;
    page.setExportPathProvider([&] {
        askedPath = path;
        return path;
    });
    exportButton->click();
    QCOMPARE(askedPath, path);
    QVERIFY(QFile::exists(path));
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray content = file.readAll();
    QVERIFY(content.startsWith("Name,Type,TTL,Value\r\n"));
    QVERIFY(content.contains("\r\n1.2.0.192.in-addr.arpa,PTR,100,"));
    QVERIFY(!content.contains("token=private"));
    QVERIFY(!content.contains("/cart"));
    const QVector<Answer> visible = page.displayedRows();
    QCOMPARE(visible.size(), 4);
    QCOMPARE(QByteArray::fromStdString(serializeCsv(visible).toStdString()), content);
    QVERIFY(message->text().contains(QStringLiteral("visible.csv")));
}

void TestDnsChecker::pageHandlesCancelAndWriteErrors() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    DnsCheckerPage page;
    page.setEndpoint({QStringLiteral("127.0.0.1:5353"), pageExchange()});
    runPageLookup(page, QStringLiteral("example.org"));
    auto* exportButton = page.findChild<QPushButton*>(QStringLiteral("dnsCheckerExportButton"));
    auto* message = page.findChild<QLabel*>(QStringLiteral("dnsCheckerMessage"));
    QVERIFY(exportButton && message);

    // Cancel: no file, no error.
    page.setExportPathProvider([] { return QString(); });
    exportButton->click();
    QVERIFY(message->text().isEmpty());
    QVERIFY(exportButton->isEnabled());
    const QString missingDirPath = dir.filePath(QStringLiteral("missing/out.csv"));
    page.setExportPathProvider([&] { return missingDirPath; });
    exportButton->click();
    QVERIFY(!message->text().isEmpty());
    QVERIFY(!QFile::exists(missingDirPath));
    QVERIFY(exportButton->isEnabled());
    const QString okPath = dir.filePath(QStringLiteral("out.csv"));
    page.setExportPathProvider([&] { return okPath; });
    exportButton->click();
    QVERIFY(QFile::exists(okPath));
    QFile file(okPath);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QVERIFY(file.readAll().startsWith("Name,Type,TTL,Value\r\n"));
    QVERIFY(message->text().contains(QStringLiteral("out.csv")));
}

void TestDnsChecker::serversPoolsPageOwnsOnePersistentDnsCheckerTab() {
    QTemporaryDir settingsDir;
    QVERIFY(settingsDir.isValid());
    const QSettings::Format previousFormat = QSettings::defaultFormat();
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir.path());

    ServersPoolsPage page;
    auto* tabs = page.findChild<QTabWidget*>(QStringLiteral("serversPoolsTabs"));
    DnsCheckerPage* checkerPage = page.dnsCheckerPage();
    QVERIFY(tabs && checkerPage);
    QCOMPARE(tabs->tabText(0), QStringLiteral("DNS Servers"));
    QCOMPARE(tabs->tabText(1), QStringLiteral("Pools"));
    QCOMPARE(tabs->tabText(2), QStringLiteral("Rules"));
    const int checkerIndex = tabs->indexOf(checkerPage);
    QVERIFY(checkerIndex >= 3);
    QCOMPARE(tabs->tabText(checkerIndex), QStringLiteral("DNS Checker"));

    Asked asked;
    checkerPage->setEndpoint({QStringLiteral("127.0.0.1:5353"), pageExchange(&asked)});
    runPageLookup(*checkerPage, QStringLiteral("example.org"));
    auto* table = checkerPage->findChild<QTableWidget*>(QStringLiteral("dnsCheckerResults"));
    QVERIFY(table);
    const int rows = table->rowCount();
    const int askedCount = asked.count();
    QVERIFY(rows > 0);

    page.showDnsCheckerTab();
    page.showDnsCheckerTab();
    QCOMPARE(tabs->currentWidget(), static_cast<QWidget*>(checkerPage));
    QCOMPARE(table->rowCount(), rows);
    QCOMPARE(asked.count(), askedCount);
    QCOMPARE(tabs->tabText(0), QStringLiteral("DNS Servers"));
    QCOMPARE(tabs->tabText(1), QStringLiteral("Pools"));
    QCOMPARE(tabs->tabText(2), QStringLiteral("Rules"));
    QSettings::setDefaultFormat(previousFormat);
}

QTEST_MAIN(TestDnsChecker)
#include "test_dnschecker.moc"
