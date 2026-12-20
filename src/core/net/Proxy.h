#pragma once

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

#include "core/wire/DnsMessage.h"

class Logger;
class Resolver;
class Proxy {
public:
    Proxy(Resolver& resolver, Logger& logger, uint16_t port);
    ~Proxy();
    Proxy(const Proxy&) = delete;
    Proxy& operator=(const Proxy&) = delete;
    void start();
    void stop();
    bool hasIpv6Listeners() const { return ipv6Listeners_; }

private:
    static constexpr std::uintptr_t kNoSocket = ~std::uintptr_t{0};
    struct Job {
        std::array<unsigned char, 128> client{};
        int clientLength = 0;
        dns::Bytes query;
        dns::Query parsed;
        std::uintptr_t connection = kNoSocket;
        std::uintptr_t replySocket = kNoSocket;  // UDP listener that received the query
    };

    void receiveLoop();
    void receiveDatagram(std::uintptr_t udpSocket, std::vector<char>& buffer);
    void acceptConnection(std::uintptr_t tcpSocket);
    void workerLoop();
    void enqueue(Job job);
    std::string formatClientIp(const Job& job) const;
    void answerUdp(const Job& job);
    void answerTcp(const Job& job);
    static void release(Job& job);

    Resolver& resolver_;
    Logger& logger_;
    uint16_t port_;

    std::atomic<bool> running_{false};
    std::thread listener_;
    std::vector<std::thread> workers_;

    std::mutex queueMutex_;
    std::condition_variable queueReady_;
    std::deque<Job> queue_;

    std::uintptr_t udp4Socket_ = kNoSocket;
    std::uintptr_t tcp4Socket_ = kNoSocket;
    std::uintptr_t udp6Socket_ = kNoSocket;
    std::uintptr_t tcp6Socket_ = kNoSocket;
    bool ipv6Listeners_ = false;
};
