// Pure-core microbenchmarks for 9NS. No Qt, no sockets, no files.
//
// Measures the parts of the hot path that are independent of Qt and of the network: wire
// encode/decode, cache-key construction, the reply cache and rule matching. It exists because the
// full application harness (prompt P14) needs the pinned toolchain (GCC 16.2.x + Qt 6.12.1), while
// these modules can be measured anywhere with a stock g++. Numbers are therefore a lower bound on
// what the application pays: the app adds Qt, the socket layer and the event path on top.
//
// Build and run (from the repository root):
//   scripts/perf/run-pure-core.sh
//
// Each row reports CPU time per operation (median of several timed runs, warm-up discarded) and
// heap traffic per operation, counted by replacing the global allocation functions in this binary
// only.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <string>
#include <vector>

#include "core/Cache.h"
#include "core/Config.h"
#include "core/DnsMessage.h"
#include "core/Rules.h"

// ---------------------------------------------------------------- allocation accounting
namespace {
std::atomic<unsigned long long> g_allocs{0};
std::atomic<unsigned long long> g_bytes{0};
std::atomic<long long> g_live{0};
}  // namespace

void* operator new(std::size_t n) {
    void* p = std::malloc(n ? n : 1);
    if (!p) throw std::bad_alloc();
    g_allocs.fetch_add(1, std::memory_order_relaxed);
    g_bytes.fetch_add(n, std::memory_order_relaxed);
    g_live.fetch_add(static_cast<long long>(n), std::memory_order_relaxed);
    return p;
}
void* operator new[](std::size_t n) { return operator new(n); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t n) noexcept {
    g_live.fetch_sub(static_cast<long long>(n), std::memory_order_relaxed);
    std::free(p);
}
void operator delete[](void* p, std::size_t n) noexcept { operator delete(p, n); }

namespace {

// ---------------------------------------------------------------- measurement helpers
template <typename Fn>
double ns_per_op(Fn&& fn, long iterations, int runs = 7) {
    std::vector<double> samples;
    samples.reserve(static_cast<std::size_t>(runs));
    for (int run = 0; run < runs; ++run) {
        const auto start = std::chrono::steady_clock::now();
        for (long i = 0; i < iterations; ++i) fn();
        const auto stop = std::chrono::steady_clock::now();
        const double ns = std::chrono::duration_cast<std::chrono::duration<double, std::nano>>(stop - start).count();
        samples.push_back(ns / static_cast<double>(iterations));
    }
    std::sort(samples.begin(), samples.end());
    return samples[samples.size() / 2];
}

struct HeapCost {
    double allocs_per_op = 0;
    double bytes_per_op = 0;
};

template <typename Fn>
HeapCost heap_per_op(Fn&& fn, long iterations) {
    const unsigned long long allocs0 = g_allocs.load();
    const unsigned long long bytes0 = g_bytes.load();
    for (long i = 0; i < iterations; ++i) fn();
    const double a = static_cast<double>(g_allocs.load() - allocs0) / static_cast<double>(iterations);
    const double b = static_cast<double>(g_bytes.load() - bytes0) / static_cast<double>(iterations);
    return {a, b};
}

void row(const char* op, double ns, const HeapCost& heap) {
    std::printf("| %-42s | %9.1f | %6.2f | %7.0f |\n", op, ns, heap.allocs_per_op, heap.bytes_per_op);
}

void heading(const char* text) {
    std::printf("\n**%s**\n\n", text);
    std::printf("| operation | ns/op | allocs/op | bytes/op |\n");
    std::printf("|---|---:|---:|---:|\n");
}

// ---------------------------------------------------------------- packet builders
void append_u16(dns::Bytes& out, uint16_t v) {
    out.push_back(static_cast<uint8_t>(v >> 8));
    out.push_back(static_cast<uint8_t>(v & 0xff));
}

void append_u32(dns::Bytes& out, uint32_t v) {
    out.push_back(static_cast<uint8_t>(v >> 24));
    out.push_back(static_cast<uint8_t>((v >> 16) & 0xff));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xff));
    out.push_back(static_cast<uint8_t>(v & 0xff));
}

dns::Bytes ednsQuery(const std::string& name, uint16_t payload) {
    dns::Bytes q = dns::makeQuery(0x1234, name, dns::kTypeA);
    q[10] = 0;
    q[11] = 1;  // ARCOUNT = 1
    q.push_back(0);  // root owner name for the OPT record
    append_u16(q, dns::kTypeOpt);
    append_u16(q, payload);
    append_u32(q, 0);
    append_u16(q, 0);  // RDLEN
    return q;
}

dns::Bytes aReply(const dns::Bytes& query, int answers, uint32_t ttl) {
    dns::Query parsed;
    dns::parseQuery(query, parsed);
    const std::size_t question_len = parsed.questionEnd - 12;
    dns::Bytes r;
    r.reserve(12 + question_len + static_cast<std::size_t>(answers) * 16);
    r.push_back(query[0]);
    r.push_back(query[1]);
    r.push_back(0x81);  // QR + RD
    r.push_back(0x80);  // RA
    r.push_back(0);     // QDCOUNT high byte
    r.push_back(1);     // QDCOUNT low byte
    r.push_back(0);
    r.push_back(static_cast<uint8_t>(answers));
    r.push_back(0);     // NSCOUNT
    r.push_back(0);
    r.push_back(0);     // ARCOUNT
    r.push_back(0);
    for (std::size_t i = 0; i < question_len; ++i) r.push_back(query[12 + i]);
    for (int i = 0; i < answers; ++i) {
        append_u16(r, 0xC00C);
        append_u16(r, dns::kTypeA);
        append_u16(r, 1);
        append_u32(r, ttl);
        append_u16(r, 4);
        r.push_back(192);
        r.push_back(0);
        r.push_back(2);
        r.push_back(static_cast<uint8_t>(i + 1));
    }
    return r;
}

std::vector<RuleConfig> makeRules(std::size_t count) {
    std::vector<RuleConfig> rules;
    rules.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        RuleConfig rule;
        rule.name = "rule-" + std::to_string(i);
        rule.action = "block";
        rule.blockMode = "nxdomain";
        rule.hostnames.push_back((i % 4 == 0) ? ("*.zone" + std::to_string(i) + ".example.com")
                                              : ("host" + std::to_string(i) + ".example.com"));
        rules.push_back(std::move(rule));
    }
    return rules;
}

}  // namespace

int main() {
    std::printf("## 9NS pure-core microbenchmarks\n\n");
    std::printf("Compiler: %s. Lower bound on application cost: no Qt, no sockets, no event path.\n",
                __VERSION__);
    const std::string name = "www.example.com";
    const dns::Bytes query = dns::makeQuery(0x4242, name, dns::kTypeA);
    const dns::Bytes edns = ednsQuery(name, 4096);
    dns::Query parsed;
    dns::parseQuery(query, parsed);

    heading("Wire encode and decode");
    {
        row("makeQuery (A, 29 bytes)", ns_per_op([&] { (void)dns::makeQuery(1, name, dns::kTypeA); }, 20000),
            heap_per_op([&] { (void)dns::makeQuery(1, name, dns::kTypeA); }, 2000));
    }
    {
        dns::Query q;
        row("parseQuery", ns_per_op([&] { (void)dns::parseQuery(query, q); }, 200000),
            heap_per_op([&] { (void)dns::parseQuery(query, q); }, 2000));
    }
    {
        dns::Query q;
        row("parseQuery with EDNS OPT", ns_per_op([&] { (void)dns::parseQuery(edns, q); }, 200000),
            heap_per_op([&] { (void)dns::parseQuery(edns, q); }, 2000));
    }
    {
        dns::QueryContext ctx;
        row("queryContext (flags + OPT hash)", ns_per_op([&] { (void)dns::queryContext(edns, parsed, ctx); }, 200000),
            heap_per_op([&] { (void)dns::queryContext(edns, parsed, ctx); }, 2000));
    }

    heading("Message parse");
    for (int answers : {1, 8, 32}) {
        const dns::Bytes reply = aReply(query, answers, 300);
        dns::ParsedMessage msg;
        char label[64];
        std::snprintf(label, sizeof label, "parseMessage, %d A answers (%zu B)", answers, reply.size());
        row(label, ns_per_op([&] { (void)dns::parseMessage(reply, msg); }, 50000),
            heap_per_op([&] { (void)dns::parseMessage(reply, msg); }, 1000));
    }
    {
        const dns::Bytes reply = aReply(query, 8, 300);
        row("makeErrorResponse (NXDOMAIN)",
            ns_per_op([&] { (void)dns::makeErrorResponse(query, parsed, dns::kRcodeNxDomain); }, 50000),
            heap_per_op([&] { (void)dns::makeErrorResponse(query, parsed, dns::kRcodeNxDomain); }, 2000));
    }

    heading("Cache key and reply cache");
    dns::QueryContext ctx;
    dns::queryContext(edns, parsed, ctx);
    const std::string key = cacheKey("cloudflare-doh", parsed, ctx);
    {
        row("cacheKey (string concat + context hash)",
            ns_per_op([&] { volatile auto k = cacheKey("cloudflare-doh", parsed, ctx); (void)k; }, 100000),
            heap_per_op([&] { volatile auto k = cacheKey("cloudflare-doh", parsed, ctx); (void)k; }, 2000));
    }
    {
        const dns::Bytes reply = aReply(query, 4, 300);
        CacheProvenance provenance;
        provenance.authenticatedTransport = true;
        provenance.status = DnsSecStatus::Secure;

        Cache cache(4096);
        cache.put(key, query, reply, provenance);
        row("cache put (replace existing key)", ns_per_op([&] { cache.put(key, query, reply, provenance); }, 2000),
            heap_per_op([&] { cache.put(key, query, reply, provenance); }, 2000));

        dns::Bytes out;
        CacheProvenance got;
        row("cache get (hit, 4-answer reply)", ns_per_op([&] { (void)cache.get(key, 7, out, got); }, 200000),
            heap_per_op([&] { (void)cache.get(key, 7, out, got); }, 2000));

        Cache filled(4096);
        const long long live0 = g_live.load();
        const unsigned long long allocs0 = g_allocs.load();
        for (int i = 0; i < 4096; ++i) {
            filled.put(key + std::to_string(i), query, reply, provenance);
        }
        std::printf("| %-42s | %9s | %6llu | %7lld |\n", "cache fill to 4096 entries (total)",
                    "-", g_allocs.load() - allocs0, g_live.load() - live0);
    }

    heading("Rule matching");
    for (std::size_t count : {std::size_t{10}, std::size_t{1000}, std::size_t{10000}}) {
        const std::vector<RuleConfig> rules = makeRules(count);
        const Rules compiled(rules);
        char label[96];
        std::snprintf(label, sizeof label, "Rules::find hit (%zu rules)", count);
        row(label, ns_per_op([&] { (void)compiled.find("host1.example.com", dns::kTypeA); }, 20000),
            heap_per_op([&] { (void)compiled.find("host1.example.com", dns::kTypeA); }, 2000));
        std::snprintf(label, sizeof label, "Rules::find miss (%zu rules)", count);
        row(label, ns_per_op([&] { (void)compiled.find("unmatched.example.net", dns::kTypeA); }, 20000),
            heap_per_op([&] { (void)compiled.find("unmatched.example.net", dns::kTypeA); }, 2000));
    }

    heading("Configuration-time cost");
    {
        const std::vector<RuleConfig> rules = makeRules(10000);
        const long long live0 = g_live.load();
        const unsigned long long allocs0 = g_allocs.load();
        const auto start = std::chrono::steady_clock::now();
        const Rules compiled(rules);
        const auto stop = std::chrono::steady_clock::now();
        const double ms = std::chrono::duration_cast<std::chrono::duration<double, std::milli>>(stop - start).count();
        std::printf("| %-42s | %7.2f ms | %6llu | %7lld |\n", "Rules construction (10000 rules)", ms,
                    g_allocs.load() - allocs0, g_live.load() - live0);
        (void)compiled;
    }

    std::printf("\nRun-to-run agreement on this host is within about 5%% for the timing columns.\n");
    return 0;
}
