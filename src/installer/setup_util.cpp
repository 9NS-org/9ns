#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <aclapi.h>
#include <commctrl.h>
#include <sddl.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <setupapi.h>
#include <wincrypt.h>
#include <tlhelp32.h>
#include <VersionHelpers.h>

#include <cstring>
#include <cwchar>
#include <string>
#include <vector>
#include <memory>
#include <new>

#include "core/config/ProtectedDirectory.h"
#include "core/shared/Text.h"
#include "core/platform/WindowsService.h"
#include "installer/SetupOptions.h"
#include "installer/SetupSecurity.h"
#include "version.h"

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "setupapi.lib")

#include "installer/setup_internal.h"

namespace setup_impl {
bool createShortcut(const std::wstring& targetExe, const std::wstring& linkPath, const std::wstring& description, const std::wstring& workingDir) {
    IShellLinkW* psl = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, reinterpret_cast<void**>(&psl));
    if (SUCCEEDED(hr)) {
        psl->SetPath(targetExe.c_str());
        psl->SetDescription(description.c_str());
        psl->SetWorkingDirectory(workingDir.c_str());

        IPersistFile* ppf = nullptr;
        hr = psl->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&ppf));
        if (SUCCEEDED(hr)) {
            hr = ppf->Save(linkPath.c_str(), TRUE);
            ppf->Release();
        }
        psl->Release();
    }
    return SUCCEEDED(hr);
}
bool runHidden(const std::wstring& application, const std::wstring& arguments) {
    const std::wstring cmd =
        protected_paths::quoteCommandLineArgument(application) + (arguments.empty() ? L"" : L" " + arguments);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(L'\0');
    if (!CreateProcessW(application.c_str(), buf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                        nullptr, &si, &pi)) {
        return false;
    }
    const DWORD wait = WaitForSingleObject(pi.hProcess, 60000);
    if (wait != WAIT_OBJECT_0) {
        TerminateProcess(pi.hProcess, ERROR_TIMEOUT);
        WaitForSingleObject(pi.hProcess, 5000);
    }
    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return wait == WAIT_OBJECT_0 && exitCode == 0;
}
std::wstring systemHelperPath(const wchar_t* name) {
    wchar_t systemDir[MAX_PATH] = {};
    const UINT length = GetSystemDirectoryW(systemDir, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) {
        return {};
    }
    return std::wstring(systemDir) + L"\\" + name;
}
bool randomHex(std::string& out, size_t byteCount) {
    HCRYPTPROV provider = 0;
    if (!CryptAcquireContextW(&provider, nullptr, nullptr, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT)) {
        return false;
    }
    std::vector<BYTE> buffer(byteCount);
    const BOOL ok = CryptGenRandom(provider, static_cast<DWORD>(buffer.size()), buffer.data());
    CryptReleaseContext(provider, 0);
    if (!ok) {
        return false;
    }
    static const char kHex[] = "0123456789abcdef";
    out.clear();
    out.reserve(byteCount * 2);
    for (const BYTE b : buffer) {
        out.push_back(kHex[b >> 4]);
        out.push_back(kHex[b & 0x0F]);
    }
    return true;
}

bool isReparsePoint(const std::wstring& path) {
    const DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
}
bool applyProtectedDacl(const std::wstring& path, const wchar_t* sddl) {
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl, SDDL_REVISION_1, &descriptor, nullptr)) {
        return false;
    }
    BOOL daclPresent = FALSE;
    BOOL daclDefaulted = FALSE;
    PACL dacl = nullptr;
    const bool ok = GetSecurityDescriptorDacl(descriptor, &daclPresent, &dacl, &daclDefaulted) && daclPresent &&
                    SetNamedSecurityInfoW(const_cast<LPWSTR>(path.c_str()), SE_FILE_OBJECT,
                                          DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
                                          nullptr, nullptr, dacl, nullptr) == ERROR_SUCCESS;
    LocalFree(descriptor);
    return ok;
}

bool securePayloadPath(const std::wstring& path, bool directory, std::wstring& error) {
#ifdef NS9_INSTALLER_TEST
    (void)path; (void)directory; (void)error;
    return true;
#else
    const wchar_t* sddl = directory ? L"D:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)(A;OICI;FRFX;;;BU)"
                                   : L"D:P(A;;FA;;;SY)(A;;FA;;;BA)(A;;FRFX;;;BU)";
    if (applyProtectedDacl(path, sddl)) return true;
    error = L"Cannot secure the installed entry: " + path;
    return false;
#endif
}
bool parentChainIsProtected(const std::wstring& destDir, std::wstring& errorOut) {
    std::wstring current = destDir;
    for (;;) {
        const size_t slash = current.find_last_of(L'\\');
        if (slash == std::wstring::npos || slash < 2) {
            break;  // reached the drive root
        }
        const bool driveRoot = slash == 2;
        current = current.substr(0, driveRoot ? 3 : slash);
        if (isReparsePoint(current)) {
            errorOut = L"The parent folder is a reparse point: " + current;
            return false;
        }
        PSECURITY_DESCRIPTOR descriptor = nullptr;
        PACL dacl = nullptr;
        if (GetNamedSecurityInfoW(current.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr,
                                  &dacl, nullptr, &descriptor) != ERROR_SUCCESS) {
            errorOut = L"The ACL of the parent folder cannot be read: " + current;
            return false;
        }
        bool weakWrite = dacl == nullptr;
        if (dacl) {
            for (DWORD i = 0; i < dacl->AceCount && !weakWrite; ++i) {
                ACE_HEADER* aceHeader = nullptr;
                if (!GetAce(dacl, i, reinterpret_cast<void**>(&aceHeader))) {
                    weakWrite = true;
                    break;
                }
                if (aceHeader->AceType != ACCESS_ALLOWED_ACE_TYPE) {
                    continue;
                }
                const ACCESS_ALLOWED_ACE* ace = reinterpret_cast<const ACCESS_ALLOWED_ACE*>(aceHeader);
                if (!setup::ancestorAceAllowsMutation(ace->Mask, aceHeader->AceFlags, driveRoot)) {
                    continue;
                }
                const PSID sid = const_cast<PSID>(reinterpret_cast<const void*>(&ace->SidStart));
                for (const WELL_KNOWN_SID_TYPE weak : {WinWorldSid, WinAuthenticatedUserSid, WinBuiltinUsersSid,
                                                       WinInteractiveSid, WinAnonymousSid, WinNetworkSid}) {
                    BYTE buffer[SECURITY_MAX_SID_SIZE];
                    DWORD size = sizeof(buffer);
                    if (CreateWellKnownSid(weak, nullptr, buffer, &size) && EqualSid(sid, buffer)) {
                        weakWrite = true;
                        break;
                    }
                }
            }
        }
        LocalFree(descriptor);
        if (weakWrite) {
            errorOut = L"A parent folder is writable by non-administrators: " + current;
            return false;
        }
        if (driveRoot) break;
    }
    return true;
}
bool writeAllBytes(HANDLE file, const void* data, DWORD size) {
    const BYTE* bytes = static_cast<const BYTE*>(data);
    DWORD total = 0;
    while (total < size) {
        DWORD written = 0;
        if (!WriteFile(file, bytes + total, size - total, &written, nullptr) || written == 0) {
            return false;
        }
        total += written;
    }
    return FlushFileBuffers(file) != 0;
}

} 
