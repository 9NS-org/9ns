#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <memory>
#include <numeric>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <QCoreApplication>

#include "core/config/Config.h"
#include "core/net/ForwardProxy.h"
#include "core/resolver/Cache.h"
#include "core/resolver/Resolver.h"
#include "core/shared/Logger.h"
#include "core/wire/DnsMessage.h"
#include "ui/models/QueryLogModel.h"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <psapi.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace {

using Clock = std::chrono::steady_clock;

#ifdef _WIN32
using Socket = SOCKET;
constexpr Socket kInvalidSocket = INVALID_SOCKET;
void closeSocket(Socket s) { closesocket(s); }
#else
using Socket = int;
constexpr Socket kInvalidSocket = -1;
void closeSocket(Socket s) { ::close(s); }
#endif

// process data

struct MemorySample {
    double rssBytes = 0;
    double privateBytes = 0;
};

MemorySample memoryNow() {
    MemorySample sample;
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX counters{};
    if (GetProcessMemoryInfo(GetCurrentProcess(),
                             reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),
                             sizeof(counters))) {
        sample.privateBytes = static_cast<double>(counters.PrivateUsage);
        sample.rssBytes = static_cast<double>(counters.WorkingSetSize);
    }
#else
    FILE* file = std::fopen("/proc/self/status", "r");
    if (file) {
        char line[256];
        while (std::fgets(line, sizeof(line), file)) {
            unsigned long long value = 0;
            if (std::sscanf(line, "VmRSS: %llu", &value) == 1) {
                sample.rssBytes = static_cast<double>(value) * 1024.0;
            } else if (std::sscanf(line, "VmData: %llu", &value) == 1) {
                sample.privateBytes = static_cast<double>(value) * 1024.0;
            }
        }
        std::fclose(file);
    }
#endif
    return sample;
}

double processCpuSeconds() {
#ifdef _WIN32
    FILETIME creation{}, exit{}, kernel{}, user{};
    if (!GetProcessTimes(GetCurrentProcess(), &creation, &exit, &kernel, &user)) return 0;
    auto toSeconds = [](const FILETIME& t) {
        ULARGE_INTEGER v{};
        v.LowPart = t.dwLowDateTime;
        v.HighPart = t.dwHighDateTime;
        return static_cast<double>(v.QuadPart) / 1e7;
    };
    return toSeconds(kernel) + toSeconds(user);
#else
    timespec ts{};
    if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts) != 0) return 0;
    return static_cast<double>(ts.tv_sec) + static_cast<double>(ts.tv_nsec) / 1e9;
#endif
}

double threadCpuSeconds() {
#ifdef _WIN32
    static const double secondsPerCycle = [] {
        ULONG64 startCycles = 0;
        QueryThreadCycleTime(GetCurrentThread(), &startCycles);
        const auto start = Clock::now();
        volatile uint64_t sink = 0;
        while (std::chrono::duration<double>(Clock::now() - start).count() < 0.2) {
            for (uint64_t i = 0; i < 1000; ++i) sink = sink + i * 7;
        }
        const double seconds = std::chrono::duration<double>(Clock::now() - start).count();
        ULONG64 endCycles = 0;
        QueryThreadCycleTime(GetCurrentThread(), &endCycles);
        if (endCycles <= startCycles) return 0.0;
        return seconds / static_cast<double>(endCycles - startCycles);
    }();
    ULONG64 cycles = 0;
    if (!QueryThreadCycleTime(GetCurrentThread(), &cycles)) return 0;
    return static_cast<double>(cycles) * secondsPerCycle;
#else
    timespec ts{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts) != 0) return 0;
    return static_cast<double>(ts.tv_sec) + static_cast<double>(ts.tv_nsec) / 1e9;
#endif
}

// = statistics

struct LatencyStats {
    double p50 = 0, p90 = 0, p99 = 0, p999 = 0, mean = 0, max = 0;
    size_t count = 0;
};

LatencyStats latencyStats(std::vector<double> samples) {
    LatencyStats stats;
    if (samples.empty()) return stats;
    std::sort(samples.begin(), samples.end());
    auto pct = [&samples](double p) {
        const size_t index = std::min(samples.size() - 1,
                                      static_cast<size_t>(p * static_cast<double>(samples.size())));
        return samples[index];
    };
    stats.count = samples.size();
    stats.p50 = pct(0.50);
    stats.p90 = pct(0.90);
    stats.p99 = pct(0.99);
    stats.p999 = pct(0.999);
    stats.max = samples.back();
    stats.mean = std::accumulate(samples.begin(), samples.end(), 0.0) /
                 static_cast<double>(samples.size());
    return stats;
}

// fake upstream


class FakeUpstream {
public:
    FakeUpstream() {
        socket_ = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (socket_ == kInvalidSocket) throw std::runtime_error("fake upstream: socket failed");
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        address.sin_port = 0;
        if (::bind(socket_, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
            throw std::runtime_error("fake upstream: bind failed");
        }
        socklen_t length = sizeof(address);
        if (::getsockname(socket_, reinterpret_cast<sockaddr*>(&address), &length) != 0) {
            throw std::runtime_error("fake upstream: getsockname failed");
        }
        port_ = ntohs(address.sin_port);
        thread_ = std::thread([this] { loop(); });
    }

    ~FakeUpstream() {
        stop_ = true;
        closeSocket(socket_);
        if (thread_.joinable()) thread_.join();
    }

    uint16_t port() const { return port_; }
    uint64_t answered() const { return answered_; }

private:
    void loop() {
        std::vector<char> buffer(65536);
        while (!stop_) {
            sockaddr_in from{};
            socklen_t fromLength = sizeof(from);
            const int received = ::recvfrom(socket_, buffer.data(), static_cast<int>(buffer.size()), 0,
                                            reinterpret_cast<sockaddr*>(&from), &fromLength);
            if (received <= 0) continue;
            dns::Bytes query(buffer.begin(), buffer.begin() + received);
            dns::Query parsed;
            dns::Bytes reply;
            if (dns::parseQuery(query, parsed)) {
                reply = dns::makeLocalIpResponse(query, parsed, "192.0.2.10");
            }
            if (!reply.empty()) {
                ::sendto(socket_, reinterpret_cast<const char*>(reply.data()),
                         static_cast<int>(reply.size()), 0,
                         reinterpret_cast<sockaddr*>(&from), fromLength);
                ++answered_;
            }
        }
    }

    Socket socket_ = kInvalidSocket;
    uint16_t port_ = 0;
    std::thread thread_;
    std::atomic<bool> stop_{false};
    std::atomic<uint64_t> answered_{0};
};

// ---------------------------------------------------------------- resolver setup

Config makeConfig(uint16_t upstreamPort) {
    Config config;
    config.listenPort = 0;
    config.cacheEntries = 4096;
    config.systemDns = false;
    config.interceptInjectedDns = false;
    config.blockSystemDnsTcp = false;
    config.captivePortalAndLocalBypass = false;
    config.dnssecValidation = true;
    UpstreamConfig upstream;
    upstream.name = "fake";
    upstream.type = "plain";
    upstream.address = "127.0.0.1:" + std::to_string(upstreamPort);
    config.upstreams.push_back(upstream);
    config.defaultUpstream = "fake";
    config.defaultTarget = "fake";
    return config;
}

RuleConfig blockRule() {
    RuleConfig rule;
    rule.name = "block-me";
    rule.hostnames = {"blocked.test"};
    rule.action = "block";
    rule.blockMode = "nxdomain";
    return rule;
}

RuleConfig localRule() {
    RuleConfig rule;
    rule.name = "local-me";
    rule.hostnames = {"local.test"};
    rule.action = "local";
    rule.localIp = "10.1.2.3";
    return rule;
}

struct Query {
    dns::Bytes bytes;
    dns::Query parsed;
};

Query makeQuery(const std::string& name, uint16_t type = dns::kTypeA) {
    Query query;
    query.bytes = dns::makeQuery(7, name, type);
    if (query.bytes.empty() || !dns::parseQuery(query.bytes, query.parsed)) {
        throw std::runtime_error("cannot build query for " + name);
    }
    return query;
}

std::string uniqueName(uint64_t index, const std::string& suffix) {
    return "q" + std::to_string(index) + "." + suffix;
}

struct PathResult {
    std::string path;
    double microsecondsPerQuery = 0;
    LatencyStats latency;
};

PathResult measurePath(Resolver& resolver, const std::string& label,
                       const std::vector<Query>& queries) {
    std::vector<double> latencies;
    latencies.reserve(queries.size());
    const double cpuBefore = threadCpuSeconds();
    for (const Query& query : queries) {
        const auto start = Clock::now();
        const dns::Bytes reply = resolver.resolve(query.bytes, query.parsed);
        const auto elapsed = std::chrono::duration<double, std::micro>(Clock::now() - start).count();
        if (reply.empty()) throw std::runtime_error("empty reply on path " + label);
        latencies.push_back(elapsed);
    }
    const double cpuAfter = threadCpuSeconds();
    if (std::getenv("NS9_PERF_DEBUG")) {
        std::cerr << "debug: " << label << " thread cpu delta " << (cpuAfter - cpuBefore)
                  << " s for " << queries.size() << " queries\n";
    }
    PathResult result;
    result.path = label;
    result.microsecondsPerQuery =
        (cpuAfter - cpuBefore) * 1e6 / static_cast<double>(queries.size());
    result.latency = latencyStats(std::move(latencies));
    return result;
}

// ---------------------------------------------------------------- reporting

struct Report {
    std::ostringstream text;
    std::vector<std::pair<std::string, double>> numbers;  // ordered headline values

    void record(const std::string& name, double value) { numbers.emplace_back(name, value); }
    void line(const std::string& value) { text << value << '\n'; }
};

std::string formatBytes(double bytes) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(1);
    if (bytes >= 1024.0 * 1024.0) {
        out << bytes / (1024.0 * 1024.0) << " MiB";
    } else if (bytes >= 1024.0) {
        out << bytes / 1024.0 << " KiB";
    } else {
        out << bytes << " B";
    }
    return out.str();
}

std::string formatMs(double milliseconds) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(3) << milliseconds << " ms";
    return out.str();
}

void printStats(Report& report, const std::string& label, const LatencyStats& stats) {
    std::ostringstream line;
    line << "  " << std::left << std::setw(26) << label << std::right
         << " p50 " << formatMs(stats.p50 / 1000.0) << "  p90 " << formatMs(stats.p90 / 1000.0)
         << "  p99 " << formatMs(stats.p99 / 1000.0) << "  p999 " << formatMs(stats.p999 / 1000.0)
         << "  max " << formatMs(stats.max / 1000.0) << "  n=" << stats.count;
    report.line(line.str());
}

// ---------------------------------------------------------------- main sections

void measureQueryPaths(Report& report, uint16_t upstreamPort, size_t queries) {
    Logger logger;
    Resolver resolver(makeConfig(upstreamPort), logger);
    const Query hit = makeQuery("cache.test");
    resolver.resolve(hit.bytes, hit.parsed);  // prime the cache

    auto build = [queries](size_t count, const std::string& suffix) {
        std::vector<Query> list;
        list.reserve(count);
        for (size_t i = 0; i < count; ++i) {
            list.push_back(makeQuery(uniqueName(i, suffix)));
        }
        return list;
    };

    report.line("[query paths] CPU microseconds per query (single worker)");
    std::vector<PathResult> results;
    results.push_back(measurePath(resolver, "cache hit",
                                  std::vector<Query>(std::min<size_t>(queries * 200, 200000), hit)));
    {
        std::vector<Query> blocked(std::min<size_t>(queries * 100, 100000),
                                   makeQuery("blocked.test"));
        results.push_back(measurePath(resolver, "rule blocked", blocked));
        std::vector<Query> local(std::min<size_t>(queries * 100, 100000),
                                 makeQuery("local.test"));
        results.push_back(measurePath(resolver, "local answer", local));
    }
    results.push_back(measurePath(resolver, "upstream resolved",
                                  build(std::min<size_t>(queries * 20, 20000), "resolved.test")));
    for (const PathResult& result : results) {
        std::ostringstream line;
        line << "  " << std::left << std::setw(26) << result.path << std::right << std::fixed
             << std::setprecision(3) << result.microsecondsPerQuery << " us/query";
        report.line(line.str());
        report.record("query_cpu_us." + result.path, result.microsecondsPerQuery);
        report.record("query_latency_p50_us." + result.path, result.latency.p50);
        report.record("query_latency_p99_us." + result.path, result.latency.p99);
    }
    const size_t perWorker = std::max<size_t>(1, std::min<size_t>(queries * 20, 20000) / 4);
    std::vector<std::vector<Query>> workerQueries;
    for (int worker = 0; worker < 4; ++worker) {
        std::vector<Query> list;
        list.reserve(perWorker);
        for (size_t i = 0; i < perWorker; ++i) {
            list.push_back(makeQuery(uniqueName(worker * perWorker + i, "parallel.test")));
        }
        workerQueries.push_back(std::move(list));
    }
    std::atomic<uint64_t> done{0};
    std::vector<double> workerCpu(4, 0.0);
    std::vector<std::thread> workers;
    for (int worker = 0; worker < 4; ++worker) {
        workers.emplace_back([&, worker] {
            Logger workerLogger;
            Resolver workerResolver(makeConfig(upstreamPort), workerLogger);
            const double before = threadCpuSeconds();
            for (const Query& query : workerQueries[worker]) {
                workerResolver.resolve(query.bytes, query.parsed);
                ++done;
            }
            workerCpu[worker] = threadCpuSeconds() - before;
        });
    }
    for (std::thread& worker : workers) worker.join();
    const double totalCpu = std::accumulate(workerCpu.begin(), workerCpu.end(), 0.0);
    const double perQuery = totalCpu * 1e6 / static_cast<double>(done.load());
    std::ostringstream line;
    line << "  " << std::left << std::setw(26) << "upstream, 4 workers" << std::right << std::fixed
         << std::setprecision(3) << perQuery << " us/query (n=" << done << ")";
    report.line(line.str());
    report.record("query_cpu_us.upstream_4workers", perQuery);
}

void measureLoadShapes(Report& report, uint16_t upstreamPort) {
    report.line("[load shapes] latency percentiles");
    Logger logger;
    Resolver resolver(makeConfig(upstreamPort), logger);

    auto single = [&](size_t count) {
        std::vector<double> latencies;
        for (size_t i = 0; i < count; ++i) {
            const Query query = makeQuery(uniqueName(i, "single.test"));
            const auto start = Clock::now();
            resolver.resolve(query.bytes, query.parsed);
            latencies.push_back(
                std::chrono::duration<double, std::micro>(Clock::now() - start).count());
        }
        return latencyStats(std::move(latencies));
    };
    printStats(report, "single query (n=200)", single(200));

    auto burst = [&](size_t count) {
        std::vector<Query> queries;
        queries.reserve(count);
        for (size_t i = 0; i < count; ++i) queries.push_back(makeQuery(uniqueName(i, "burst.test")));
        std::vector<double> latencies;
        for (const Query& query : queries) {
            const auto start = Clock::now();
            resolver.resolve(query.bytes, query.parsed);
            latencies.push_back(
                std::chrono::duration<double, std::micro>(Clock::now() - start).count());
        }
        return latencyStats(std::move(latencies));
    };
    printStats(report, "100-query burst", burst(100));
    printStats(report, "1000-query burst", burst(1000));

    // Saturated: four workers for one second, counting completed queries.
    const auto window = std::chrono::milliseconds(1000);
    std::atomic<uint64_t> completed{0};
    std::mutex latencyMutex;
    std::vector<double> allLatencies;
    const auto start = Clock::now();
    std::vector<std::thread> workers;
    for (int worker = 0; worker < 4; ++worker) {
        workers.emplace_back([&, worker] {
            Logger workerLogger;
            Resolver workerResolver(makeConfig(upstreamPort), workerLogger);
            std::vector<double> local;
            uint64_t i = 0;
            while (Clock::now() - start < window) {
                const Query query =
                    makeQuery(uniqueName(worker * 1000000 + i++, "saturated.test"));
                const auto queryStart = Clock::now();
                workerResolver.resolve(query.bytes, query.parsed);
                local.push_back(
                    std::chrono::duration<double, std::micro>(Clock::now() - queryStart).count());
                ++completed;
            }
            std::lock_guard<std::mutex> lock(latencyMutex);
            allLatencies.insert(allLatencies.end(), local.begin(), local.end());
        });
    }
    for (std::thread& worker : workers) worker.join();
    const double seconds =
        std::chrono::duration<double>(Clock::now() - start).count();
    printStats(report, "saturated, 4 workers", latencyStats(allLatencies));
    std::ostringstream line;
    line << "  saturated throughput: " << std::fixed << std::setprecision(0)
         << static_cast<double>(completed) / seconds << " queries/s";
    report.line(line.str());
    report.record("throughput_saturated_qps", static_cast<double>(completed) / seconds);
}

void measureMemoryCheckpoints(Report& report, uint16_t upstreamPort,
                              const std::vector<uint64_t>& checkpoints) {
    report.line("[memory] resident / private bytes");
    Logger logger;
    Resolver resolver(makeConfig(upstreamPort), logger);
    const MemorySample baseline = memoryNow();
    std::ostringstream startLine;
    startLine << "  after start: " << formatBytes(baseline.rssBytes) << " resident, "
              << formatBytes(baseline.privateBytes) << " private";
    report.line(startLine.str());
    report.record("memory_rss_bytes.start", baseline.rssBytes);

    uint64_t done = 0;
    for (const uint64_t checkpoint : checkpoints) {
        for (; done < checkpoint; ++done) {
            const Query query = makeQuery(uniqueName(done, "memory.test"));
            resolver.resolve(query.bytes, query.parsed);
        }
        const MemorySample sample = memoryNow();
        std::ostringstream line;
        line << "  after " << checkpoint << " queries: " << formatBytes(sample.rssBytes)
             << " resident, " << formatBytes(sample.privateBytes) << " private";
        report.line(line.str());
        report.record("memory_rss_bytes." + std::to_string(checkpoint), sample.rssBytes);
    }
}

// Builds a valid A response with `answers` records so cache entries can be
// filled with a controlled reply size.
dns::Bytes makeSizedResponse(const Query& query, size_t answers) {
    const dns::Bytes& q = query.bytes;
    if (q.size() < dns::kHeaderSize) return {};
    dns::Bytes response(q.begin(), q.end());
    response[2] = static_cast<uint8_t>(response[2] | 0x80);  // QR
    response[3] = static_cast<uint8_t>(response[3] & 0xF0);
    const size_t questionEnd = q.size();
    response.resize(questionEnd);
    for (size_t i = 0; i < answers; ++i) {
        const uint8_t record[] = {0xC0, 0x0C, 0x00, 0x01, 0x00, 0x01, 0x00, 0x00,
                                  0x00, 0x3C, 0x00, 0x04, 192, 0, 2, 1};
        response.insert(response.end(), std::begin(record), std::end(record));
    }
    response[6] = static_cast<uint8_t>((answers >> 8) & 0xFF);
    response[7] = static_cast<uint8_t>(answers & 0xFF);
    return response;
}

void measureCacheFootprint(Report& report) {
    report.line("[cache] footprint at 4096 entries");
    for (const size_t answerCount : {size_t{8}, size_t{64}}) {
        const MemorySample baseline = memoryNow();
        Cache cache(4096);
        for (size_t i = 0; i < 4096; ++i) {
            const Query query = makeQuery(uniqueName(i, "cache.test"));
            const dns::Bytes response = makeSizedResponse(query, answerCount);
            cache.put("key-" + std::to_string(i), query.bytes, response, CacheProvenance{});
        }
        const MemorySample after = memoryNow();
        const double delta = after.privateBytes - baseline.privateBytes;
        std::ostringstream line;
        line << "  " << std::left << std::setw(26)
             << (std::to_string(answerCount * 16 + 30) + "-byte replies") << std::right
             << " 4096 entries: " << formatBytes(delta) << " private ("
             << std::fixed << std::setprecision(0) << delta / 4096.0 << " B/entry), size="
             << cache.size();
        report.line(line.str());
        report.record("cache_footprint_bytes." + std::to_string(answerCount * 16 + 30), delta);
    }
}

void measureQueryLogFootprint(Report& report) {
    report.line("[query log] footprint at 5000 rows");
    const MemorySample baseline = memoryNow();
    QueryLogModel model(nullptr, 5000);
    for (int i = 0; i < 5000; ++i) {
        ResolveEvent event;
        event.clientIp = "127.0.0.1";
        event.queryName = "row" + std::to_string(i) + ".example.test";
        event.queryType = dns::kTypeA;
        event.action = "Resolved";
        event.target = "fake";
        event.usedServer = "fake";
        event.rcode = 0;
        event.latencyMs = static_cast<uint32_t>(i % 50);
        event.query = dns::makeQuery(static_cast<uint16_t>(i), event.queryName, dns::kTypeA);
        event.response = event.query;
        model.addEvent(event);
    }
    const MemorySample after = memoryNow();
    const double delta = after.privateBytes - baseline.privateBytes;
    std::ostringstream line;
    line << "  5000 rows: " << formatBytes(delta) << " private (" << std::fixed
         << std::setprecision(0) << delta / 5000.0 << " B/row), rows=" << model.rowCount();
    report.line(line.str());
    report.record("query_log_5000_bytes", delta);
}

void measureForwardProxy(Report& report, uint16_t upstreamPort, int clients,
                         int idleSeconds) {
    report.line("[forward proxy] 128 idle clients");
    Logger logger;
    Resolver resolver(makeConfig(upstreamPort), logger);
    ForwardProxyConfig proxyConfig;
    proxyConfig.enabled = true;
    // Pick a free loopback port by binding once and releasing it.
    Socket probe = ::socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = 0;
    ::bind(probe, reinterpret_cast<sockaddr*>(&address), sizeof(address));
    socklen_t length = sizeof(address);
    ::getsockname(probe, reinterpret_cast<sockaddr*>(&address), &length);
    proxyConfig.port = ntohs(address.sin_port);
    closeSocket(probe);

    const MemorySample baseline = memoryNow();
    ForwardProxy proxy(resolver, logger, proxyConfig);
    proxy.start();

    std::vector<Socket> connections;
    for (int i = 0; i < clients; ++i) {
        Socket client = ::socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in server{};
        server.sin_family = AF_INET;
        server.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        server.sin_port = htons(proxyConfig.port);
        if (::connect(client, reinterpret_cast<sockaddr*>(&server), sizeof(server)) != 0) {
            closeSocket(client);
            break;
        }
        connections.push_back(client);
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    const MemorySample after = memoryNow();
    const double delta = after.privateBytes - baseline.privateBytes;
    std::ostringstream line;
    line << "  " << connections.size() << " connected idle clients: " << formatBytes(delta)
         << " private (" << std::fixed << std::setprecision(0)
         << delta / std::max<size_t>(1, connections.size()) << " B/client)";
    report.line(line.str());
    report.record("forward_proxy_idle_bytes_per_client",
                  delta / std::max<size_t>(1, connections.size()));

    if (idleSeconds > 0) {
        const double cpuBefore = processCpuSeconds();
        const auto start = Clock::now();
        std::this_thread::sleep_for(std::chrono::seconds(idleSeconds));
        const double elapsed = std::chrono::duration<double>(Clock::now() - start).count();
        const double cpu = processCpuSeconds() - cpuBefore;
        std::ostringstream idle;
        idle << "  idle CPU over " << idleSeconds << " s: " << std::fixed << std::setprecision(4)
             << (cpu / elapsed * 100.0) << "% of one core";
        report.line(idle.str());
        report.record("forward_proxy_idle_cpu_percent", cpu / elapsed * 100.0);
    }

    for (Socket connection : connections) closeSocket(connection);
    proxy.stop();
}

}  // namespace

int main(int argc, char** argv) {
    QCoreApplication application(argc, argv);
#ifdef _WIN32
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        std::cerr << "WSAStartup failed\n";
        return 1;
    }
#endif
    bool smoke = false;
    bool json = false;
    uint64_t queries = 1000;
    int proxyClients = 128;
    int proxyIdleSeconds = 0;
    int idleSeconds = 0;
    int soakHours = 0;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--smoke") smoke = true;
        else if (arg == "--json") json = true;
        else if (arg == "--queries" && i + 1 < argc) queries = std::stoull(argv[++i]);
        else if (arg == "--proxy-clients" && i + 1 < argc) proxyClients = std::stoi(argv[++i]);
        else if (arg == "--proxy-idle-seconds" && i + 1 < argc) proxyIdleSeconds = std::stoi(argv[++i]);
        else if (arg == "--idle-seconds" && i + 1 < argc) idleSeconds = std::stoi(argv[++i]);
        else if (arg == "--soak-hours" && i + 1 < argc) soakHours = std::stoi(argv[++i]);
        else {
            std::cerr << "usage: app_perf_harness [--smoke] [--json] [--queries N]"
                         " [--proxy-clients N] [--proxy-idle-seconds N] [--idle-seconds N]"
                         " [--soak-hours N]\n";
            return 2;
        }
    }

    const size_t pathQueries = smoke ? 50 : 1000;
    const std::vector<uint64_t> checkpoints = smoke
        ? std::vector<uint64_t>{100, 500, 1000}
        : std::vector<uint64_t>{10000, 100000, queries};

    Report report;
    FakeUpstream upstream;
    report.line("9NS app performance harness");
    report.line("  fake upstream on 127.0.0.1:" + std::to_string(upstream.port()));
    report.line("");

    measureQueryPaths(report, upstream.port(), pathQueries);
    report.line("");
    measureLoadShapes(report, upstream.port());
    report.line("");
    measureMemoryCheckpoints(report, upstream.port(), checkpoints);
    report.line("");
    measureCacheFootprint(report);
    report.line("");
    measureQueryLogFootprint(report);
    report.line("");
    measureForwardProxy(report, upstream.port(), proxyClients, proxyIdleSeconds);

    if (idleSeconds > 0) {
        report.line("");
        report.line("[idle] process CPU with the harness idle");
        const double cpuBefore = processCpuSeconds();
        const auto start = Clock::now();
        std::this_thread::sleep_for(std::chrono::seconds(idleSeconds));
        const double elapsed = std::chrono::duration<double>(Clock::now() - start).count();
        const double cpu = processCpuSeconds() - cpuBefore;
        std::ostringstream line;
        line << "  idle CPU over " << idleSeconds << " s: " << std::fixed << std::setprecision(4)
             << (cpu / elapsed * 100.0) << "% of one core";
        report.line(line.str());
        report.record("idle_cpu_percent", cpu / elapsed * 100.0);
    }

    if (soakHours > 0) {
        report.line("");
        report.line("[soak] " + std::to_string(soakHours) + " h at a slow query rate");
        Logger logger;
        Resolver resolver(makeConfig(upstream.port()), logger);
        std::vector<double> samples;
        const auto start = Clock::now();
        const auto end = start + std::chrono::hours(soakHours);
        uint64_t index = 0;
        while (Clock::now() < end) {
            const Query query = makeQuery(uniqueName(index++, "soak.test"));
            resolver.resolve(query.bytes, query.parsed);
            if (index % 1000 == 0) {
                samples.push_back(memoryNow().privateBytes);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        // Least-squares slope in bytes per hour.
        double slope = 0;
        if (samples.size() >= 2) {
            double sumX = 0, sumY = 0, sumXY = 0, sumXX = 0;
            const double n = static_cast<double>(samples.size());
            for (size_t i = 0; i < samples.size(); ++i) {
                const double x = static_cast<double>(i);
                const double y = samples[i];
                sumX += x; sumY += y; sumXY += x * y; sumXX += x * x;
            }
            const double denominator = n * sumXX - sumX * sumX;
            if (denominator != 0) {
                slope = (n * sumXY - sumX * sumY) / denominator;
            }
        }
        std::ostringstream line;
        line << "  growth line: " << std::fixed << std::setprecision(0) << slope
             << " bytes per sample (" << samples.size() << " samples)";
        report.line(line.str());
        report.record("soak_growth_bytes_per_sample", slope);
    }

    if (json) {
        std::cout << "{\n";
        for (size_t i = 0; i < report.numbers.size(); ++i) {
            std::cout << "  \"" << report.numbers[i].first << "\": " << std::fixed
                      << std::setprecision(3) << report.numbers[i].second
                      << (i + 1 < report.numbers.size() ? "," : "") << "\n";
        }
        std::cout << "}\n";
    } else {
        std::cout << report.text.str();
    }
#ifdef _WIN32
    WSACleanup();
#endif
    return 0;
}
