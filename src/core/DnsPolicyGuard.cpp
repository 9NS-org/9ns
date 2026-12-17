#include "core/DnsPolicyGuard.h"
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <string>
#include "core/WindowsService.h"

namespace {
const wchar_t* const kDriverService = service::kDriverServiceName;

struct ScHandle {
    SC_HANDLE handle = nullptr;
    explicit ScHandle(SC_HANDLE h = nullptr) : handle(h) {}
    ~ScHandle() {
        if (handle) CloseServiceHandle(handle);
    }
    ScHandle(const ScHandle&) = delete;
    ScHandle& operator=(const ScHandle&) = delete;
    explicit operator bool() const { return handle != nullptr; }
};

bool serviceRunning(SC_HANDLE svc) {
    SERVICE_STATUS status{};
    if (!QueryServiceStatus(svc, &status)) return false;
    return status.dwCurrentState == SERVICE_RUNNING;
}

bool startDriverService(std::string& error) {
    ScHandle scm(OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT));
    if (!scm) {
        error = "cannot open the service control manager (administrator rights are required)";
        return false;
    }
    ScHandle svc(OpenServiceW(scm.handle, kDriverService, SERVICE_QUERY_STATUS | SERVICE_START));
    if (!svc) {
        error =
            "the NineNsFlt DNS guard driver is not installed; install it from the setup components "
            "to enforce intercept/TCP DNS policy";
        return false;
    }
    if (serviceRunning(svc.handle)) return true;
    if (!StartServiceW(svc.handle, 0, nullptr)) {
        const DWORD code = GetLastError();
        if (code != ERROR_SERVICE_ALREADY_RUNNING) {
            error = "the NineNsFlt DNS guard driver could not be started (" + std::to_string(code) +
                    "); test-signing mode and a trusted driver are required";
            return false;
        }
    }
    // Wait 
    for (int i = 0; i < 20; ++i) {
        if (serviceRunning(svc.handle)) return true;
        Sleep(50);
    }
    error = "the NineNsFlt DNS guard driver did not reach the running state";
    return false;
}

}  // namespace

DnsPolicyGuard::~DnsPolicyGuard() {
    clear();
}

bool DnsPolicyGuard::apply(bool interceptInjectedDns, bool blockSystemDnsTcp, std::string& error) {
    clear();
    if (!interceptInjectedDns && !blockSystemDnsTcp) {
        return true;
    }
    if (!startDriverService(error)) {
        return false;
    }
    active_ = true;
    return true;
}

void DnsPolicyGuard::clear() {
    active_ = false;
}

#else  // !_WIN32

DnsPolicyGuard::~DnsPolicyGuard() = default;

bool DnsPolicyGuard::apply(bool interceptInjectedDns, bool blockSystemDnsTcp, std::string& error) {
    if (interceptInjectedDns || blockSystemDnsTcp) {
        error = "this DNS policy option is not supported on Linux";
        return false;
    }
    return true;
}

void DnsPolicyGuard::clear() {}

#endif
