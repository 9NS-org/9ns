#pragma once
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include "core/wire/DnsMessage.h"
#include "core/wire/DnsSec.h"

struct CacheProvenance {
    bool authenticatedTransport = false;
    DnsSecStatus status = DnsSecStatus::Indeterminate;
};

std::string cacheKey(const std::string& target, const dns::Query& parsed,
                     const dns::QueryContext& context);
class Cache {
public:
    explicit Cache(size_t maxEntries, uint32_t minTtl = 0, uint32_t maxTtl = 86400, uint32_t negativeTtl = 60);
    bool get(const std::string& key, uint16_t id, dns::Bytes& reply, CacheProvenance& provenance);
    void put(const std::string& key, const dns::Bytes& query, const dns::Bytes& response,
             const CacheProvenance& provenance);
    void flush();
    size_t size();
    uint64_t hits() const { return hits_.load(); }
    uint64_t misses() const { return misses_.load(); }

private:
    bool enabled() const { return maxEntries_ > 0; }

    using Clock = std::chrono::steady_clock;

    struct Entry {
        dns::Bytes response;
        CacheProvenance provenance;
        Clock::time_point storedAt;
        Clock::time_point expiresAt;
        uint64_t seq = 0;
    };

    void evictOverflow();
    size_t maxEntries_;
    uint32_t minTtl_;
    uint32_t maxTtl_;
    uint32_t negativeTtl_;
    DnsSec dnssec_;
    std::atomic<uint64_t> hits_{0};
    std::atomic<uint64_t> misses_{0};
    mutable std::mutex mutex_;
    std::unordered_map<std::string, Entry> entries_;
    std::deque<std::pair<std::string, uint64_t>> order_;
    uint64_t nextSeq_ = 0;
};
