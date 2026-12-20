// Linux SystemDns stub
#ifndef _WIN32

#include "core/platform/SystemDns.h"
#include <utility>

SystemDns::SystemDns(std::filesystem::path backupPath, Logger& logger)
    : backupPath_(std::move(backupPath)), logger_(logger) {}

SystemDns::~SystemDns() = default;

bool SystemDns::apply(bool, bool) {
    return false;
}

void SystemDns::restore() {}

bool SystemDns::restoreLeftover() {
    return false;
}

bool SystemDns::clearLeakPreventionPolicy() {
    return true;
}

std::vector<InterfaceInfo> SystemDns::listInterfaces() {
    return {};
}

bool SystemDns::launchWatchdog() {
    return false;
}

bool SystemDns::writeBackup(const std::vector<Saved>&) const {
    return false;
}

bool SystemDns::readBackup(std::vector<Saved>&) const {
    return false;
}

void SystemDns::removeBackup() const {}

bool SystemDns::restoreFrom(const std::vector<Saved>&) {
    return false;
}

int runDnsWatchdog(uint32_t, uint64_t, const std::filesystem::path&) {
    return 1;
}

#endif
