#include <QtTest/QtTest>
#include "core/wire/DnsMessage.h"
#include "DnsFixtures.h"
#include "core/net/Upstream.h"

class TestDnsMessages : public QObject {
    Q_OBJECT

private slots:
    void probeQuestion() {
        struct Capture final : Upstream {
            Capture() : Upstream("fake", "plain") {}
            dns::Bytes sent;
            bool exchange(const dns::Bytes& q, dns::Bytes&, std::string&) override {
                sent = q;
                return true;
            }
        } u;
        uint32_t rtt = 0;
        std::string error;
        dns::Query parsed;
        QVERIFY(u.ping(rtt, error) && dns::parseQuery(u.sent, parsed));
        QCOMPARE(parsed.name, std::string("example.com"));
        u.setTestHostname("probe.example");
        QVERIFY(u.ping(rtt, error) && dns::parseQuery(u.sent, parsed));
        QCOMPARE(parsed.name, std::string("probe.example"));
        QCOMPARE(parsed.type, dns::kTypeA);
    }
    void nullIpAAnswerIsWellFormed();
    void nullIpAaaaAnswerIsWellFormed();
    void nullIpForOtherTypesFallsBackToEmptyNoError();
    void localIpv4AnswerIsWellFormed();
    void localIpv6AnswerIsWellFormed();
    void localIpTypeMismatchFallsBackToEmptyNoError();
    void queryContextReadsFlagsAndOpt();
    void queryContextHashSeparatesEcs();
    void questionEchoIsValidated();
    void idOnlyMatchIsRetainedForWirePaths();
    void typeNamesIncludeHttpsAndCaa();
    void characterizesExistingRecordDisplay();
    void decodesTxtRecord();
    void decodesSoaRecord();
    void decodesCaaRecord();
    void decodesDsRecord();
    void decodesDnskeyRecord();
    void decodesHttpsPriorityAndTarget();
    void decodesHttpsServiceParams();
};

namespace {
size_t answerOffset(const dns::Query& parsed) {
    return parsed.questionEnd + 2;
}

uint16_t readU16At(const dns::Bytes& packet, size_t off) {
    return static_cast<uint16_t>((packet[off] << 8) | packet[off + 1]);
}

dns::Bytes responseWithAnswers(uint16_t id, const std::string& qname, uint16_t qtype,
                                const std::vector<std::pair<uint16_t, dns::Bytes>>& answers) {
    dns::Bytes packet;
    testdns::appendU16(packet, id);
    testdns::appendU16(packet, 0x8180);
    testdns::appendU16(packet, 1);
    testdns::appendU16(packet, static_cast<uint16_t>(answers.size()));
    testdns::appendU16(packet, 0);
    testdns::appendU16(packet, 0);
    testdns::appendName(packet, qname);
    testdns::appendU16(packet, qtype);
    testdns::appendU16(packet, 1);
    for (const auto& [type, rdata] : answers) {
        packet.push_back(0xC0);
        packet.push_back(0x0C);
        testdns::appendU16(packet, type);
        testdns::appendU16(packet, 1);
        testdns::appendU32(packet, 60);
        testdns::appendU16(packet, static_cast<uint16_t>(rdata.size()));
        packet.insert(packet.end(), rdata.begin(), rdata.end());
    }
    return packet;
}

std::string singleAnswerDisplay(uint16_t type, const dns::Bytes& rdata) {
    const dns::Bytes packet = responseWithAnswers(0x1111, "example.test", type, {{type, rdata}});
    dns::ParsedMessage message;
    if (!dns::parseMessage(packet, message) || message.answers.size() != 1) return {};
    return message.answers[0].dataFormatted;
}

}

void TestDnsMessages::nullIpAAnswerIsWellFormed() {
    const dns::Bytes query = testdns::makeQuery(0x1234, "test.example", dns::kTypeA);
    dns::Query parsed;
    QVERIFY(dns::parseQuery(query, parsed));
    const dns::Bytes reply = dns::makeNullIpResponse(query, parsed);
    const size_t anStart = answerOffset(parsed);
    QCOMPARE(reply.size(), anStart + 10 + 4);
    QCOMPARE(readU16At(reply, anStart + 8), uint16_t(4));  // RDLENGTH field

    dns::ParsedMessage msg;
    QVERIFY(dns::parseMessage(reply, msg));
    QCOMPARE(msg.answers.size(), size_t(1));
    QCOMPARE(msg.answers[0].type, dns::kTypeA);
    QCOMPARE(msg.answers[0].rclass, uint16_t(1));
    QCOMPARE(msg.answers[0].ttl, uint32_t(300));
    QCOMPARE(msg.answers[0].rdata.size(), size_t(4));
    QCOMPARE(msg.answers[0].rdata, dns::Bytes(4, 0));
    QCOMPARE(msg.questions.size(), size_t(1));
    QCOMPARE(msg.questions[0].name, parsed.name);
}

void TestDnsMessages::nullIpAaaaAnswerIsWellFormed() {
    const dns::Bytes query = testdns::makeQuery(0x1234, "test.example", dns::kTypeAaaa);
    dns::Query parsed;
    QVERIFY(dns::parseQuery(query, parsed));

    const dns::Bytes reply = dns::makeNullIpResponse(query, parsed);
    const size_t anStart = answerOffset(parsed);
    QCOMPARE(reply.size(), anStart + 10 + 16);
    QCOMPARE(readU16At(reply, anStart + 8), uint16_t(16));

    dns::ParsedMessage msg;
    QVERIFY(dns::parseMessage(reply, msg));
    QCOMPARE(msg.answers.size(), size_t(1));
    QCOMPARE(msg.answers[0].type, dns::kTypeAaaa);
    QCOMPARE(msg.answers[0].rdata.size(), size_t(16));
    QCOMPARE(msg.answers[0].rdata, dns::Bytes(16, 0));
}

void TestDnsMessages::nullIpForOtherTypesFallsBackToEmptyNoError() {
    const dns::Bytes query = testdns::makeQuery(0x1234, "test.example", dns::kTypeMx);
    dns::Query parsed;
    QVERIFY(dns::parseQuery(query, parsed));

    const dns::Bytes reply = dns::makeNullIpResponse(query, parsed);
    dns::ParsedMessage msg;
    QVERIFY(dns::parseMessage(reply, msg));
    QCOMPARE(msg.answers.size(), size_t(0));
    QCOMPARE(msg.rcode, dns::kRcodeNoError);
}

void TestDnsMessages::localIpv4AnswerIsWellFormed() {
    const dns::Bytes query = testdns::makeQuery(0xABCD, "host.example", dns::kTypeA);
    dns::Query parsed;
    QVERIFY(dns::parseQuery(query, parsed));

    const dns::Bytes reply = dns::makeLocalIpResponse(query, parsed, "192.0.2.7");
    const size_t anStart = answerOffset(parsed);
    QCOMPARE(reply.size(), anStart + 10 + 4);
    QCOMPARE(readU16At(reply, anStart + 8), uint16_t(4));

    dns::ParsedMessage msg;
    QVERIFY(dns::parseMessage(reply, msg));
    QCOMPARE(msg.answers.size(), size_t(1));
    QCOMPARE(msg.answers[0].type, dns::kTypeA);
    QCOMPARE(msg.answers[0].rdata, dns::Bytes({192, 0, 2, 7}));
}

void TestDnsMessages::localIpv6AnswerIsWellFormed() {
    const dns::Bytes query = testdns::makeQuery(0xABCD, "host.example", dns::kTypeAaaa);
    dns::Query parsed;
    QVERIFY(dns::parseQuery(query, parsed));

    const dns::Bytes reply = dns::makeLocalIpResponse(query, parsed, "2001:db8::1");
    const size_t anStart = answerOffset(parsed);
    QCOMPARE(reply.size(), anStart + 10 + 16);
    QCOMPARE(readU16At(reply, anStart + 8), uint16_t(16));

    dns::ParsedMessage msg;
    QVERIFY(dns::parseMessage(reply, msg));
    QCOMPARE(msg.answers.size(), size_t(1));
    QCOMPARE(msg.answers[0].type, dns::kTypeAaaa);
    QCOMPARE(msg.answers[0].rdata,
             dns::Bytes({0x20, 0x01, 0x0d, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x01}));
}

void TestDnsMessages::localIpTypeMismatchFallsBackToEmptyNoError() {
    const dns::Bytes query = testdns::makeQuery(0xABCD, "host.example", dns::kTypeA);
    dns::Query parsed;
    QVERIFY(dns::parseQuery(query, parsed));
    const dns::Bytes reply = dns::makeLocalIpResponse(query, parsed, "2001:db8::1");
    dns::ParsedMessage msg;
    QVERIFY(dns::parseMessage(reply, msg));
    QCOMPARE(msg.answers.size(), size_t(0));
    QCOMPARE(msg.rcode, dns::kRcodeNoError);
}

void TestDnsMessages::queryContextReadsFlagsAndOpt() {
    dns::Query parsed;
    dns::QueryContext ctx;

    const dns::Bytes plain = testdns::makeQuery(1, "a.example", dns::kTypeA);
    QVERIFY(dns::parseQuery(plain, parsed));
    QVERIFY(dns::queryContext(plain, parsed, ctx));
    QVERIFY(!ctx.cd);
    QVERIFY(!ctx.hasOpt);
    QCOMPARE(ctx.ednsPayloadSize, uint16_t(0));
    QCOMPARE(ctx.ednsOptionsHash, uint64_t(0));

    const dns::Bytes ecs = testdns::makeEcsOption(0, {192, 0, 2, 0});
    const dns::Bytes withOpt = testdns::makeQuery(2, "a.example", dns::kTypeA, 1, true, true,
                                                  1232, true, ecs);
    QVERIFY(dns::parseQuery(withOpt, parsed));
    QVERIFY(dns::queryContext(withOpt, parsed, ctx));
    QVERIFY(ctx.cd);
    QVERIFY(ctx.hasOpt);
    QVERIFY(ctx.doBit);
    QCOMPARE(ctx.ednsPayloadSize, uint16_t(1232));
    QVERIFY(ctx.ednsOptionsHash != 0);

    const dns::Bytes noDo = testdns::makeQuery(3, "a.example", dns::kTypeA, 1, false, true,
                                               4096, false, {});
    QVERIFY(dns::parseQuery(noDo, parsed));
    QVERIFY(dns::queryContext(noDo, parsed, ctx));
    QVERIFY(!ctx.cd);
    QVERIFY(!ctx.doBit);
    QCOMPARE(ctx.ednsPayloadSize, uint16_t(4096));
}

void TestDnsMessages::queryContextHashSeparatesEcs() {
    dns::Query parsed;
    dns::QueryContext first;
    dns::QueryContext second;

    const dns::Bytes ecsA = testdns::makeEcsOption(0, {192, 0, 2, 0});
    const dns::Bytes ecsB = testdns::makeEcsOption(24, {198, 51, 100, 0});
    const dns::Bytes queryA = testdns::makeQuery(1, "a.example", dns::kTypeA, 1, false, true,
                                                 1232, false, ecsA);
    const dns::Bytes queryB = testdns::makeQuery(2, "a.example", dns::kTypeA, 1, false, true,
                                                 1232, false, ecsB);
    QVERIFY(dns::parseQuery(queryA, parsed));
    QVERIFY(dns::queryContext(queryA, parsed, first));
    QVERIFY(dns::parseQuery(queryB, parsed));
    QVERIFY(dns::queryContext(queryB, parsed, second));
    QVERIFY(first.ednsOptionsHash != second.ednsOptionsHash);
    const dns::Bytes queryAAgain = testdns::makeQuery(3, "a.example", dns::kTypeA, 1, false, true,
                                                      1232, false, ecsA);
    QVERIFY(dns::parseQuery(queryAAgain, parsed));
    dns::QueryContext again;
    QVERIFY(dns::queryContext(queryAAgain, parsed, again));
    QCOMPARE(again.ednsOptionsHash, first.ednsOptionsHash);
}

void TestDnsMessages::questionEchoIsValidated() {
    const dns::Bytes queryA = testdns::makeQuery(0x4242, "alpha.example", dns::kTypeA);
    dns::Query parsedA;
    QVERIFY(dns::parseQuery(queryA, parsedA));
    const dns::Bytes responseA = dns::makeNullIpResponse(queryA, parsedA);

    QVERIFY(dns::isResponseFor(responseA, queryA));
    QVERIFY(dns::isResponseFor(responseA, parsedA.id));

    // Different QNAME.
    const dns::Bytes queryB = testdns::makeQuery(0x4242, "beta.example", dns::kTypeA);
    QVERIFY(!dns::isResponseFor(responseA, queryB));

    // Same name, different QTYPE.
    const dns::Bytes queryC = testdns::makeQuery(0x4242, "alpha.example", dns::kTypeAaaa);
    QVERIFY(!dns::isResponseFor(responseA, queryC));

    // Same name and type, different QCLASS.
    const dns::Bytes queryD = testdns::makeQuery(0x4242, "alpha.example", dns::kTypeA, 3);
    QVERIFY(!dns::isResponseFor(responseA, queryD));

    // Matching question but a different id.
    const dns::Bytes queryE = testdns::makeQuery(0x4343, "alpha.example", dns::kTypeA);
    QVERIFY(!dns::isResponseFor(responseA, queryE));

    // Case-insensitive name echo still matches (DNS names compare case-insensitively).
    const dns::Bytes queryUpper = testdns::makeQuery(0x4242, "Alpha.Example", dns::kTypeA);
    QVERIFY(dns::isResponseFor(responseA, queryUpper));
}

void TestDnsMessages::idOnlyMatchIsRetainedForWirePaths() {
    const dns::Bytes query = testdns::makeQuery(0x4242, "alpha.example", dns::kTypeA);
    dns::Query parsed;
    QVERIFY(dns::parseQuery(query, parsed));
    dns::Bytes response = dns::makeNullIpResponse(query, parsed);
    dns::setId(response, 0);

    QVERIFY(dns::isResponseFor(response, 0));
    QVERIFY(!dns::isResponseFor(response, query));
}

void TestDnsMessages::typeNamesIncludeHttpsAndCaa() {
    QCOMPARE(dns::typeName(dns::kTypeHttps), std::string("HTTPS"));
    QCOMPARE(dns::typeName(dns::kTypeCaa), std::string("CAA"));
    QCOMPARE(dns::typeName(65000), std::string("65000"));
}

void TestDnsMessages::characterizesExistingRecordDisplay() {
    QCOMPARE(singleAnswerDisplay(dns::kTypeA, {192, 0, 2, 1}), std::string("192.0.2.1"));
    QCOMPARE(singleAnswerDisplay(dns::kTypeAaaa,
                                  {0x20, 0x01, 0x0d, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}),
             std::string("2001:db8::1"));
    QCOMPARE(singleAnswerDisplay(dns::kTypeCname, {3, 'w', 'w', 'w', 0xC0, 0x0C}),
             std::string("Target: www.example.test"));
    QCOMPARE(singleAnswerDisplay(dns::kTypeMx, {0, 10, 4, 'm', 'a', 'i', 'l', 0xC0, 0x0C}),
             std::string("Preference: 10 | Exchange: mail.example.test"));
    QCOMPARE(singleAnswerDisplay(dns::kTypeNs, {2, 'n', 's', 0xC0, 0x0C}),
             std::string("Target: ns.example.test"));
    QCOMPARE(singleAnswerDisplay(dns::kTypePtr, {4, 'h', 'o', 's', 't', 0xC0, 0x0C}),
             std::string("Target: host.example.test"));
    QCOMPARE(singleAnswerDisplay(dns::kTypeSrv,
                                  {0, 10, 0, 20, 0x13, 0xc4, 4, '_', 's', 'i', 'p', 4, '_', 't', 'c', 'p',
                                   0xC0, 0x0C}),
             std::string("Priority: 10 | Weight: 20 | Port: 5060 | Target: _sip._tcp.example.test"));
}

void TestDnsMessages::decodesTxtRecord() {
    QCOMPARE(singleAnswerDisplay(dns::kTypeTxt, {3, 'a', '"', 'b', 0, 2, 0x01, 0x7f}),
             std::string("Text: \"a\\\"b\" \"\" \"\\x01\\x7f\""));
    QCOMPARE(singleAnswerDisplay(dns::kTypeTxt, {1, 'x'}),
             std::string("Text: \"x\""));
    QCOMPARE(singleAnswerDisplay(dns::kTypeTxt, {5, 'a', 'b'}), std::string("3 bytes"));
}

void TestDnsMessages::decodesSoaRecord() {
    dns::Bytes rdata;
    testdns::appendU16(rdata, 0xC00C);
    rdata.push_back(4);
    rdata.insert(rdata.end(), {'m', 'a', 'i', 'l'});
    testdns::appendU16(rdata, 0xC00C);
    testdns::appendU32(rdata, 2026122601);
    testdns::appendU32(rdata, 3600);
    testdns::appendU32(rdata, 600);
    testdns::appendU32(rdata, 86400);
    testdns::appendU32(rdata, 300);
    QCOMPARE(singleAnswerDisplay(dns::kTypeSoa, rdata),
             std::string("Primary: example.test | Mailbox: mail.example.test | Serial: 2026122601"
                         " | Refresh: 3600 | Retry: 600 | Expire: 86400 | Minimum: 300"));
}

void TestDnsMessages::decodesCaaRecord() {
    dns::Bytes rdata{0, 5, 'i', 's', 's', 'u', 'e'};
    rdata.insert(rdata.end(), {'c', 'a', '.', 'e', 'x', 'a', 'm', 'p', 'l', 'e'});
    QCOMPARE(singleAnswerDisplay(dns::kTypeCaa, rdata),
             std::string("Flags: 0 | Tag: issue | Value: ca.example"));
    QCOMPARE(singleAnswerDisplay(dns::kTypeCaa, {0, 10, 'i'}), std::string("3 bytes"));
}

void TestDnsMessages::decodesDsRecord() {
    const std::string display = singleAnswerDisplay(
        dns::kTypeDs, {0x30, 0x39, 13, 2, 0xab, 0xcd, 0xef});
    QCOMPARE(display, std::string("Key Tag: 12345 | Algorithm: 13 | Digest Type: 2 | Digest: abcdef"));
    QCOMPARE(singleAnswerDisplay(dns::kTypeDs, {0, 1, 2}), std::string("3 bytes"));
}

void TestDnsMessages::decodesDnskeyRecord() {
    QCOMPARE(singleAnswerDisplay(dns::kTypeDnskey, {0x01, 0x01, 3, 13, 1, 2, 3}),
             std::string("Flags: 257 | Protocol: 3 | Algorithm: 13 | Public Key: AQID"));
}

void TestDnsMessages::decodesHttpsPriorityAndTarget() {
    auto httpsRdata = [](uint16_t priority, const std::string& target) {
        dns::Bytes rdata;
        testdns::appendU16(rdata, priority);
        testdns::appendName(rdata, target);
        return rdata;
    };
    QCOMPARE(singleAnswerDisplay(dns::kTypeHttps, httpsRdata(0, "alias.example")),
             std::string("Priority: 0 | Target: alias.example"));
    QCOMPARE(singleAnswerDisplay(dns::kTypeHttps, httpsRdata(1, "")),
             std::string("Priority: 1 | Target: ."));
    // Truncated target name: stay opaque.
    QCOMPARE(singleAnswerDisplay(dns::kTypeHttps, {0, 1, 5, 'a', 'b'}), std::string("5 bytes"));
}

void TestDnsMessages::decodesHttpsServiceParams() {
    dns::Bytes rdata;
    testdns::appendU16(rdata, 1);
    testdns::appendName(rdata, "svc.example");
    auto appendParam = [&rdata](uint16_t key, const dns::Bytes& value) {
        testdns::appendU16(rdata, key);
        testdns::appendU16(rdata, static_cast<uint16_t>(value.size()));
        rdata.insert(rdata.end(), value.begin(), value.end());
    };
    appendParam(0, {0, 1, 0, 3});                                  // mandatory: alpn, port
    appendParam(1, {2, 'h', '2', 2, 'h', '3'});                   // alpn: h2, h3
    appendParam(2, {});                                             // no-default-alpn
    appendParam(3, {0x01, 0xbb});                                  // port: 443
    appendParam(4, {192, 0, 2, 1, 192, 0, 2, 2});                 // ipv4hint
    appendParam(5, {1, 2, 3});                                     // ech
    appendParam(6, {0x20, 0x01, 0x0d, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1});  // ipv6hint
    appendParam(65000, {'a', 0x01});

    const std::string expected =
        "Priority: 1 | Target: svc.example | mandatory=alpn,port | alpn=h2,h3"
        " | no-default-alpn | port=443 | ipv4hint=192.0.2.1,192.0.2.2 | ech=AQID"
        " | ipv6hint=2001:db8::1 | key65000=\"a\\x01\"";
    QCOMPARE(singleAnswerDisplay(dns::kTypeHttps, rdata), expected);

    // Duplicate key -> opaque.
    dns::Bytes duplicate;
    testdns::appendU16(duplicate, 1);
    testdns::appendName(duplicate, "svc.example");
    testdns::appendU16(duplicate, 3);
    testdns::appendU16(duplicate, 2);
    testdns::appendU16(duplicate, 0x01);
    testdns::appendU16(duplicate, 0xbb);
    testdns::appendU16(duplicate, 3);
    testdns::appendU16(duplicate, 2);
    testdns::appendU16(duplicate, 0x01);
    testdns::appendU16(duplicate, 0xbb);
    QCOMPARE(singleAnswerDisplay(dns::kTypeHttps, duplicate),
             std::string(std::to_string(duplicate.size()) + " bytes"));
    dns::Bytes unordered;
    testdns::appendU16(unordered, 1);
    testdns::appendName(unordered, "svc.example");
    testdns::appendU16(unordered, 3);
    testdns::appendU16(unordered, 2);
    testdns::appendU16(unordered, 0x01);
    testdns::appendU16(unordered, 0xbb);
    testdns::appendU16(unordered, 1);
    testdns::appendU16(unordered, 3);
    unordered.insert(unordered.end(), {2, 'h', '2'});
    QCOMPARE(singleAnswerDisplay(dns::kTypeHttps, unordered),
             std::string(std::to_string(unordered.size()) + " bytes"));
    dns::Bytes badPort;
    testdns::appendU16(badPort, 1);
    testdns::appendName(badPort, "svc.example");
    testdns::appendU16(badPort, 3);
    testdns::appendU16(badPort, 1);
    badPort.push_back(0x01);
    QCOMPARE(singleAnswerDisplay(dns::kTypeHttps, badPort),
             std::string(std::to_string(badPort.size()) + " bytes"));
}

QTEST_GUILESS_MAIN(TestDnsMessages)
#include "test_dnsmessages.moc"
