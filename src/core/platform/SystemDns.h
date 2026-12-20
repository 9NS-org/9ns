#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>
#include "core/shared/Logger.h"

struct InterfaceInfo {
    std::string guid;
    std::string name;
    bool isVpn = false;
};

class SystemDns {
public:
    SystemDns(std::filesystem::path backupPath, Logger& logger);
    ~SystemDns();
    SystemDns(const SystemDns&) = delete;
    SystemDns& operator=(const SystemDns&) = delete;
    bool apply(bool preventLeaks = true, bool ipv6 = true);
    void restore();
    bool restoreLeftover();
    static bool clearLeakPreventionPolicy();
    bool active() const { return active_; }
    static std::vector<InterfaceInfo> listInterfaces();

private:
    struct Saved {
        std::string guid;
        std::string nameServer;
    };

    bool launchWatchdog();
    bool writeBackup(const std::vector<Saved>& saved) const;
    bool readBackup(std::vector<Saved>& out) const;
    void removeBackup() const;
    bool restoreFrom(const std::vector<Saved>& saved);

    std::filesystem::path backupPath_;
    Logger& logger_;
    std::vector<Saved> saved_;
    bool active_ = false;
    bool watchdogStarted_ = false;
};
int runDnsWatchdog(uint32_t parentPid, uint64_t parentStarted, const std::filesystem::path& backupPath);
