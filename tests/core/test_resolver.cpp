#include <QtTest/QtTest>

#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "core/shared/Logger.h"
#include "core/platform/NetworkDnsPolicy.h"
#include "core/resolver/Pool.h"
#include "core/resolver/Resolver.h"
#include "core/net/Upstream.h"

namespace {
class AddressFallbackUpstream : public Upstream {
public:
    explicit AddressFallbackUpstream(const UpstreamConfig& config) : Upstream(config.name, config.type) {}

    int calls = 0;

    bool exchange(const dns::Bytes& query, dns::Bytes& response, std::string& error) override {
        ++calls;
        dns::Query parsed;
        if (!dns::parseQuery(query, parsed)) {
            error = "fake upstream received an invalid query";
            return false;
        }
        if (parsed.type == dns::kTypeAaaa && parsed.name == "bogus.example") {
            response = dns::makeErrorResponse(query, parsed, dns::kRcodeServFail);
            return true;
        }
        if (parsed.type == dns::kTypeAaaa) {
            error = "simulated temporary IPv6 upstream failure";
            return false;
        }
        if (parsed.type == dns::kTypeA) {
            response = dns::makeLocalIpResponse(query, parsed, "192.0.2.44");
            return !response.empty();
        }
        error = "fake upstream received an unsupported query type";
        return false;
    }
};

}

dns::Bytes makeTestQuery(const std::string& name) {
    dns::Bytes q(dns::kHeaderSize, 0);
    q[1] = 1;
    q[2] = 1;
    q[5] = 1;
    std::size_t start = 0;
    while (start < name.size()) {
        std::size_t dot = name.find('.', start);
        if (dot == std::string::npos) dot = name.size();
        q.push_back(static_cast<uint8_t>(dot - start));
        q.insert(q.end(), name.begin() + static_cast<std::ptrdiff_t>(start),
                 name.begin() + static_cast<std::ptrdiff_t>(dot));
        start = dot + 1;
    }
    q.push_back(0);
    q.push_back(0);
    q.push_back(1);
    q.push_back(0);
    q.push_back(1);
    return q;
}

std::unique_ptr<Upstream> Upstream::create(const UpstreamConfig& config, const UpstreamProxyConfig&) {
    return std::make_unique<AddressFallbackUpstream>(config);
}

bool Upstream::ping(uint32_t& rttMs, std::string& error) {
    rttMs = 0;
    error = "ping is not available in this test";
    return false;
}

namespace {
class SlowPingUpstream : public Upstream {
public:
    explicit SlowPingUpstream(const std::string& name) : Upstream(name, "plain") {}

    bool exchange(const dns::Bytes&, dns::Bytes&, std::string& error) override {
        error = "fake upstream refuses queries";
        return false;
    }

    bool ping(uint32_t& rttMs, std::string& error) override {
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
        rttMs = 0;
        error = "fake ping failure";
        return false;
    }
};
} 

class TestResolver : public QObject {
    Q_OBJECT

private slots:
    void familyScopedBlockAllowsTheOtherFamily();
    void bothBlockedFamiliesRejectEveryMode();
    void mixedBlockModesRemainIndependentAcrossFamilies();
    void transientIpv6FailureAllowsIpv4PartialResult();
    void slowLatencyRefreshDoesNotBlockOtherCallers();
    void defaultRuleFollowsCurrentServer() {
        Config config;
        config.upstreams = {{"one", "plain", "192.0.2.1"}, {"two", "plain", "192.0.2.2"}};
        RuleConfig fallback;
        fallback.isDefaultRule = true;
        fallback.hostnames = {"*"};
        config.rules.push_back(fallback);
        Logger logger;
        for (const auto& up : config.upstreams) {
            config.defaultTarget = up.name;
            Resolver resolver(config, logger);
            std::vector<ResolveEvent> events;
            resolver.setEventSink([&](const ResolveEvent& e) { events.push_back(e); });
            std::vector<std::string> addresses;
            resolver.resolveAddresses("partial.example", "127.0.0.1", addresses);
            QVERIFY(!events.empty());
            QCOMPARE(events.front().target, up.name);
        }
    }
    void dnssecBogusIpv6FailureDoesNotAllowIpv4Fallback();
    void adapterQueriesSkipCache();
    void networkDnsPolicy();
};

void TestResolver::familyScopedBlockAllowsTheOtherFamily() {
    const std::vector<std::string> modes = {"nxdomain", "null_ip", "refused", "drop"};
    const std::vector<std::string> blockedTypes = {"A", "AAAA"};

    for (const std::string& mode : modes) {
        for (const std::string& blockedType : blockedTypes) {
            Config config;
            RuleConfig block;
            block.name = "family block";
            block.hostnames = {"blocked.example"};
            block.action = "block";
            block.blockMode = mode;
            block.queryType = blockedType;
            config.rules.push_back(block);

            RuleConfig local;
            local.name = "allowed family local address";
            local.hostnames = {"blocked.example"};
            local.action = "local";
            local.queryType = blockedType == "A" ? "AAAA" : "A";
            local.localIp = blockedType == "A" ? "2001:db8::1" : "192.0.2.1";
            config.rules.push_back(local);

            Logger logger;
            Resolver resolver(config, logger);
            std::vector<ResolveEvent> events;
            resolver.setEventSink([&events](const ResolveEvent& event) { events.push_back(event); });

            std::vector<std::string> addresses;
            QVERIFY(resolver.resolveAddresses("blocked.example", "127.0.0.1", addresses) ==
                    LookupVerdict::Allowed);
            QCOMPARE(addresses.size(), size_t(1));
            const std::string expected = blockedType == "A" ? "2001:db8::1" : "192.0.2.1";
            QCOMPARE(QString::fromStdString(addresses.front()), QString::fromStdString(expected));

            QCOMPARE(events.size(), size_t(2));
            QCOMPARE(events[0].queryType, uint16_t(dns::kTypeA));
            QCOMPARE(events[1].queryType, uint16_t(dns::kTypeAaaa));
            const size_t blockedIndex = blockedType == "A" ? 0 : 1;
            const size_t allowedIndex = 1 - blockedIndex;
            QCOMPARE(QString::fromStdString(events[blockedIndex].action), QString("Blocked"));
            QCOMPARE(QString::fromStdString(events[allowedIndex].action), QString("Local"));
        }
    }
}

void TestResolver::bothBlockedFamiliesRejectEveryMode() {
    const std::vector<std::string> modes = {"nxdomain", "null_ip", "refused", "drop"};

    for (const std::string& mode : modes) {
        Config config;
        for (const std::string& type : {std::string("A"), std::string("AAAA")}) {
            RuleConfig rule;
            rule.name = "block " + type;
            rule.hostnames = {"blocked.example"};
            rule.action = "block";
            rule.blockMode = mode;
            rule.queryType = type;
            config.rules.push_back(rule);
        }

        Logger logger;
        Resolver resolver(config, logger);
        std::vector<ResolveEvent> events;
        resolver.setEventSink([&events](const ResolveEvent& event) { events.push_back(event); });

        std::vector<std::string> addresses;
        QVERIFY(resolver.resolveAddresses("blocked.example", "127.0.0.1", addresses) ==
                LookupVerdict::Blocked);
        QVERIFY(addresses.empty());
        QCOMPARE(events.size(), size_t(2));
        QCOMPARE(QString::fromStdString(events[0].action), QString("Blocked"));
        QCOMPARE(QString::fromStdString(events[1].action), QString("Blocked"));
        if (mode == "drop") {
            QVERIFY(events[0].response.empty());
            QVERIFY(events[1].response.empty());
        } else {
            QVERIFY(!events[0].response.empty());
            QVERIFY(!events[1].response.empty());
        }
    }
}

void TestResolver::mixedBlockModesRemainIndependentAcrossFamilies() {
    const std::vector<std::string> modes = {"nxdomain", "null_ip", "refused", "drop"};
    for (const std::string& aMode : modes) {
        for (const std::string& aaaaMode : modes) {
            Config config;
            for (const auto& entry : {std::pair<std::string, std::string>{"A", aMode}, {"AAAA", aaaaMode}}) {
                RuleConfig rule;
                rule.name = "block " + entry.first;
                rule.hostnames = {"mixed.example"};
                rule.action = "block";
                rule.blockMode = entry.second;
                rule.queryType = entry.first;
                config.rules.push_back(std::move(rule));
            }

            Logger logger;
            Resolver resolver(config, logger);
            std::vector<ResolveEvent> events;
            resolver.setEventSink([&events](const ResolveEvent& event) { events.push_back(event); });
            std::vector<std::string> addresses;
            QCOMPARE(resolver.resolveAddresses("mixed.example", "127.0.0.1", addresses), LookupVerdict::Blocked);
            QVERIFY(addresses.empty());
            QCOMPARE(events.size(), size_t(2));

            const std::vector<std::string> expectedModes = {aMode, aaaaMode};
            for (size_t i = 0; i < events.size(); ++i) {
                QCOMPARE(events[i].action, std::string("Blocked"));
                if (expectedModes[i] == "drop") {
                    QVERIFY(events[i].response.empty());
                    continue;
                }
                QVERIFY(events[i].response.size() >= 4);
                const uint8_t expectedRcode = expectedModes[i] == "nxdomain" ? 3
                                              : expectedModes[i] == "refused" ? 5 : 0;
                QCOMPARE(static_cast<uint8_t>(events[i].response[3] & 0x0F), expectedRcode);
            }
        }
    }
}

void TestResolver::transientIpv6FailureAllowsIpv4PartialResult() {
    Config config;
    config.dnssecValidation = true;
    config.defaultTarget = "fake";
    UpstreamConfig upstream;
    upstream.name = "fake";
    upstream.type = "plain";
    config.upstreams.push_back(upstream);

    Logger logger;
    Resolver resolver(config, logger);
    std::vector<ResolveEvent> events;
    resolver.setEventSink([&events](const ResolveEvent& event) { events.push_back(event); });
    std::vector<std::string> addresses;

    QCOMPARE(resolver.resolveAddresses("partial.example", "127.0.0.1", addresses),
             LookupVerdict::PartialAllowed);
    QCOMPARE(addresses.size(), size_t(1));
    QCOMPARE(QString::fromStdString(addresses.front()), QStringLiteral("192.0.2.44"));
    QCOMPARE(events.size(), size_t(2));
    QCOMPARE(events[0].queryType, uint16_t(dns::kTypeA));
    QCOMPARE(events[0].action, std::string("Resolved"));
    QCOMPARE(events[1].queryType, uint16_t(dns::kTypeAaaa));
    QCOMPARE(events[1].action, std::string("Error"));
}

void TestResolver::dnssecBogusIpv6FailureDoesNotAllowIpv4Fallback() {
    Config config;
    config.dnssecValidation = true;
    config.defaultTarget = "fake";
    UpstreamConfig upstream;
    upstream.name = "fake";
    upstream.type = "plain";
    config.upstreams.push_back(upstream);

    Logger logger;
    Resolver resolver(config, logger);
    std::vector<ResolveEvent> events;
    resolver.setEventSink([&events](const ResolveEvent& event) { events.push_back(event); });
    std::vector<std::string> addresses;

    QCOMPARE(resolver.resolveAddresses("bogus.example", "127.0.0.1", addresses), LookupVerdict::Failed);
    QVERIFY(addresses.empty());
    QCOMPARE(events.size(), size_t(2));
    QCOMPARE(events[0].action, std::string("Resolved"));
    QCOMPARE(events[1].action, std::string("Bogus"));
}

void TestResolver::adapterQueriesSkipCache() {
    Config c;
    c.captivePortalAndLocalBypass = true;
    Logger logger;
    UpstreamConfig up;
    up.name = "adapter";
    up.type = "plain";
    NetworkDnsSnapshot s{{true, false, {}}, std::make_shared<AddressFallbackUpstream>(up)};
    Resolver resolver(c, logger, [&] { return s; });
    std::vector<ResolveEvent> events;
    resolver.setEventSink([&](const ResolveEvent& e) { events.push_back(e); });
    dns::Bytes q = {0,1,1,0,0,1,0,0,0,0,0,0,3,'b','o','x',3,'l','a','n',0,0,1,0,1};
    dns::Query parsed;
    QVERIFY(dns::parseQuery(q, parsed));
    for (int i = 0; i < 2; ++i) {
        resolver.resolve(q, parsed);
        QVERIFY(!events.empty());
        QCOMPARE(events.back().usedServer, std::string("Adapter DNS"));
        QCOMPARE(events.back().rcode, uint8_t(0));
    }
    s.adapter.reset();
    resolver.resolve(q, parsed);
    QCOMPARE(events.back().rcode, uint8_t(dns::kRcodeServFail));

    // A cached public answer must not survive a portal toggle, and explicit
    // rules must still win without adapter traffic.
    Config cp;
    cp.captivePortalAndLocalBypass = true;
    cp.defaultTarget = "fake";
    UpstreamConfig fakeCfg;
    fakeCfg.name = "fake";
    fakeCfg.type = "plain";
    cp.upstreams.push_back(fakeCfg);
    RuleConfig block;
    block.name = "block";
    block.hostnames = {"blocked.example"};
    block.action = "block";
    cp.rules.push_back(block);
    Logger logger2;
    auto adapter2 = std::make_shared<AddressFallbackUpstream>(up);
    NetworkDnsSnapshot snap{{true, false, {}}, adapter2};
    Resolver r2(cp, logger2, [&] { return snap; });
    std::vector<ResolveEvent> e2;
    r2.setEventSink([&](const ResolveEvent& e) { e2.push_back(e); });
    const dns::Bytes pub = makeTestQuery("example.org");
    dns::Query parsedPub;
    QVERIFY(dns::parseQuery(pub, parsedPub));
    r2.resolve(pub, parsedPub);
    QCOMPARE(e2.back().usedServer, std::string("fake"));
    snap.policy.captive = true;
    r2.resolve(pub, parsedPub);
    QCOMPARE(e2.back().usedServer, std::string("Adapter DNS"));
    snap.policy.captive = false;
    r2.resolve(pub, parsedPub);
    QCOMPARE(e2.back().usedServer, std::string("Cache"));
    snap.policy.captive = true;
    const int before = adapter2->calls;
    const dns::Bytes blocked = makeTestQuery("blocked.example");
    dns::Query parsedBlocked;
    QVERIFY(dns::parseQuery(blocked, parsedBlocked));
    r2.resolve(blocked, parsedBlocked);
    QCOMPARE(e2.back().action, std::string("Blocked"));
    QCOMPARE(adapter2->calls, before);
}

void TestResolver::networkDnsPolicy() {
    using namespace networkdns;
    Policy p;
    QCOMPARE(int(p.route("printer.lan", 1, false)), int(Route::Normal));
    p.enabled = true;
    for (const auto* n : {"printer", "Printer.LAN.", "box.home.arpa", "pc.corp.test"}) {
        p.suffix = "corp.test";
        QCOMPARE(int(p.route(n, 1, false)), int(Route::Adapter));
    }
    for (const auto* n : {"notcorp.test", "lan.example", "home.arpa.example", "example.org"})
        QCOMPARE(int(p.route(n, 1, false)), int(Route::Normal));
    QCOMPARE(int(p.route("printer.local", 1, false)), int(Route::Reject));
    QCOMPARE(int(p.route("localhost", 1, false)), int(Route::Reject));
    QCOMPARE(int(p.route("1.0.168.192.in-addr.arpa", 12, false)), int(Route::Adapter));
    QCOMPARE(int(p.route("1.0.32.172.in-addr.arpa", 12, false)), int(Route::Normal));
    QCOMPARE(int(p.route("1.0.0.127.in-addr.arpa", 12, false)), int(Route::Reject));
    std::string zeros;
    for (int i = 0; i < 30; ++i) zeros += "0.";
    QCOMPARE(int(p.route(zeros + "d.f.ip6.arpa", 12, false)), int(Route::Adapter));
    QCOMPARE(int(p.route(zeros + "0.2.ip6.arpa", 12, false)), int(Route::Normal));
    p.captive = true;
    QCOMPARE(int(p.route("example.org", 1, false)), int(Route::Adapter));
    QCOMPARE(int(p.route("example.org", 1, true)), int(Route::Normal));
    p.captive = false;
    QCOMPARE(int(p.route("example.org", 1, false)), int(Route::Normal));
}

void TestResolver::slowLatencyRefreshDoesNotBlockOtherCallers() {
    SlowPingUpstream first("first"), second("second");
    Pool pool("pool", "fastest", {&first, &second});
    const dns::Bytes query = makeTestQuery("probe.example");

    std::atomic<long long> refresherMs{0};
    std::thread refresher([&] {
        const auto start = std::chrono::steady_clock::now();
        dns::Bytes response;
        std::string error, used;
        pool.exchange(query, response, error, used);
        refresherMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                          std::chrono::steady_clock::now() - start).count();
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    const auto start = std::chrono::steady_clock::now();
    dns::Bytes response;
    std::string error, used;
    pool.exchange(query, response, error, used);
    const long long lateMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                                 std::chrono::steady_clock::now() - start).count();
    refresher.join();

    QVERIFY(refresherMs >= 400);
    QVERIFY(lateMs < 150);
}

QTEST_GUILESS_MAIN(TestResolver)
#include "test_resolver.moc"
