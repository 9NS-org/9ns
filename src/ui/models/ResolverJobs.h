#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <map>
#include <string>
#include <vector>
#include <QObject>
#include <QString>
#include <QThreadPool>
#include "core/config/Config.h"

class CancelToken {
public:
    void cancel() { cancelled_.store(true, std::memory_order_release); }
    bool isCancelled() const { return cancelled_.load(std::memory_order_acquire); }

private:
    std::atomic<bool> cancelled_{false};
};

struct PingResult {
    QString name;
    QString stamp;
    UpstreamConfig config;
    quint64 generation = 0;
    bool ok = false;
    uint32_t rttMs = 0;
    QString error;
    int requestId = -1;
};

class PingRequestTracker {
public:
    quint64 begin(const UpstreamConfig& config);
    bool accept(const PingResult& result, const std::vector<UpstreamConfig>& current);
    void clear() { pending_.clear(); }

private:
    struct Request {
        UpstreamConfig config;
        quint64 generation = 0;
    };
    quint64 nextGeneration_ = 0;
    std::map<std::string, Request> pending_;
};

class ResolverJobs : public QObject {
    Q_OBJECT

public:

    using Probe = std::function<bool(const UpstreamConfig& config, uint32_t& rttMs, std::string& error)>;
    explicit ResolverJobs(Probe probe, QObject* parent = nullptr);
    ~ResolverJobs() override;
    void setProbe(const Probe& probe) { probe_ = probe; }
    void setConcurrentChecks(int count);
    ResolverJobs(const ResolverJobs&) = delete;
    ResolverJobs& operator=(const ResolverJobs&) = delete;
    void startPing(UpstreamConfig config, quint64 generation, int requestId = -1);
    void cancelAll();

signals:
    void pingFinished(const PingResult& result);

private:
    friend class TestJobs;
    QThreadPool pool_;
    std::vector<std::weak_ptr<CancelToken>> tokens_;
    Probe probe_;
};
