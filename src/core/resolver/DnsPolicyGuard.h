#pragma once
#include <string>

class DnsPolicyGuard {
public:
    DnsPolicyGuard() = default;
    ~DnsPolicyGuard();

    DnsPolicyGuard(const DnsPolicyGuard&) = delete;
    DnsPolicyGuard& operator=(const DnsPolicyGuard&) = delete;
    bool apply(bool interceptInjectedDns, bool blockSystemDnsTcp, std::string& error);
    void clear();

    bool active() const { return active_; }

private:
    bool active_ = false;
};
