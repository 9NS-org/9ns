#include "core/config/RuntimeError.h"

#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#include <winhttp.h>
#endif

namespace runtime_errors {

Category classifyNativeError(Domain domain, std::uint32_t nativeCode) noexcept {
#ifdef _WIN32
    switch (domain) {
    case Domain::Win32:
        switch (nativeCode) {
        case ERROR_ACCESS_DENIED: return Category::PermissionDenied;
        case ERROR_FILE_NOT_FOUND:
        case ERROR_PATH_NOT_FOUND: return Category::NotFound;
        case ERROR_SEM_TIMEOUT:
        case ERROR_TIMEOUT: return Category::TimedOut;
        case ERROR_NETWORK_UNREACHABLE:
        case ERROR_HOST_UNREACHABLE: return Category::NetworkUnreachable;
        default: return Category::Unknown;
        }
    case Domain::Winsock:
        switch (nativeCode) {
        case WSAEACCES: return Category::PermissionDenied;
        case WSAETIMEDOUT: return Category::TimedOut;
        case WSAECONNREFUSED: return Category::ConnectionRefused;
        case WSAENETUNREACH:
        case WSAEHOSTUNREACH: return Category::NetworkUnreachable;
        case WSAHOST_NOT_FOUND:
        case WSATRY_AGAIN: return Category::NameResolutionFailed;
        default: return Category::Unknown;
        }
    case Domain::WinHttp:
        switch (nativeCode) {
        case ERROR_WINHTTP_TIMEOUT: return Category::TimedOut;
        case ERROR_WINHTTP_CANNOT_CONNECT: return Category::ConnectionFailed;
        case ERROR_WINHTTP_NAME_NOT_RESOLVED: return Category::NameResolutionFailed;
        default: return Category::Unknown;
        }
    }
#else
    (void)domain;
    (void)nativeCode;
#endif
    return Category::Unknown;
}

RuntimeError fromNativeError(Domain domain, std::uint32_t nativeCode, std::string diagnostic) {
    return {domain, classifyNativeError(domain, nativeCode), nativeCode, std::move(diagnostic)};
}

}
