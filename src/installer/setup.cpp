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

Page g_page = Page::Welcome;
std::vector<HWND> g_pages[kPageCount];
setup::Options g_options;
std::wstring g_registeredDir;
std::wstring g_logPath;
HANDLE g_log = INVALID_HANDLE_VALUE;
bool g_logFailed = false;
UINT g_dpi = 96;
bool g_custom = false;
int g_exitCode = ERROR_INSTALL_USEREXIT;
HWND g_hWnd = nullptr;
HWND g_hEditDest = nullptr;
HWND g_hChkDesktop = nullptr;
HWND g_hChkStartMenu = nullptr;
HWND g_hChkService = nullptr;
HWND g_hChkDriver = nullptr;
HWND g_hChkLaunch = nullptr;
HWND g_hProgress = nullptr;
HWND g_hStatus = nullptr;
HWND g_hBtnInstall = nullptr;
HWND g_hBtnCancel = nullptr;
HWND g_hBtnBack = nullptr;
HWND g_hTitle = nullptr;
HWND g_hSubtitle = nullptr;
HWND g_hAccept = nullptr;
HWND g_hTypical = nullptr;
HWND g_hCustom = nullptr;
HWND g_hReview = nullptr;
HWND g_hDetails = nullptr;
HWND g_hFinish = nullptr;
HWND g_hChkRemoveData = nullptr;
HWND g_hDetected = nullptr;
HFONT g_hFontNormal = nullptr;
HFONT g_hFontTitle = nullptr;
DetectedState g_detected;

bool g_installing = false;
bool registerUninstaller(const std::wstring& destDir) {
    const wchar_t* subkey = kUninstallKey;
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, subkey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &hKey, nullptr) == ERROR_SUCCESS) {
        std::wstring name = L"9NS";
        std::wstring ver = kAppVersion;
        std::wstring pub = L"9NS Team";
        std::wstring icon = destDir + L"\\9ns.exe,0";
        const std::wstring uninstCmd = protected_paths::buildNativeUninstallString(destDir + L"\\uninstall.exe");
        const std::wstring quietCmd = protected_paths::buildNativeUninstallString(destDir + L"\\uninstall.exe", true);

        bool ok = true;
        auto setString = [&](const wchar_t* key, const std::wstring& value) {
            if (RegSetValueExW(hKey, key, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                              static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t))) != ERROR_SUCCESS) ok = false;
        };
        setString(L"DisplayName", name);
        setString(L"DisplayVersion", ver);
        setString(L"Publisher", pub);
        setString(L"DisplayIcon", icon);
        setString(L"InstallLocation", destDir);
        setString(L"UninstallString", uninstCmd);
        setString(L"QuietUninstallString", quietCmd);

        DWORD sizeKb = 120 * 1024;
        if (RegSetValueExW(hKey, L"EstimatedSize", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&sizeKb), sizeof(sizeKb)) != ERROR_SUCCESS) ok = false;
        // Add/Remove Programs offers Repair only for MSI products, so advertising one here
        // would be a dead button. Repair is a documented command line on uninstall.exe.
        const DWORD noModify = 1;
        if (RegSetValueExW(hKey, L"NoModify", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&noModify), sizeof(noModify)) != ERROR_SUCCESS) ok = false;
        if (RegSetValueExW(hKey, L"NoRepair", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&noModify), sizeof(noModify)) != ERROR_SUCCESS) ok = false;

        RegCloseKey(hKey);
        return ok;
    }
    return false;
}

// Writes install-manifest.txt and the manifest-driven uninstall script. The
// script deletes only product-owned entries (explicit del lines and plain rd),
// so unknown files in the tree survive an uninstall. The manifest is validated
// against the install root before anything is written.
bool createUninstallFiles(const std::wstring& destDir, protected_paths::InstallManifest& manifest,
                          std::wstring& errorOut) {
    for (const auto* recovery : {L"install-manifest.txt", L"uninstall.exe", L"uninstall.bat"}) {
        if (std::none_of(manifest.files.begin(), manifest.files.end(), [&](const std::wstring& file) {
                return _wcsicmp(file.c_str(), recovery) == 0;
            })) manifest.files.push_back(recovery);
    }
    wchar_t module[32768] = {};
    const DWORD moduleLength = GetModuleFileNameW(nullptr, module, 32768);
    if (!moduleLength || moduleLength >= 32768) { errorOut = L"Cannot locate the running installer."; return false; }
    const std::wstring nativeUninstaller = destDir + L"\\uninstall.exe";
    const bool runningUninstaller = protected_paths::normalizePath(module) == protected_paths::normalizePath(nativeUninstaller);
    protected_paths::DeletionPlan plan;
    const protected_paths::PolicyResult check = protected_paths::planManifestDeletions(manifest, destDir, plan);
    if (!check.ok) {
        errorOut = widen(check.error);
        return false;
    }
    const std::string manifestText = protected_paths::buildManifestFileContent(manifest);
    const std::wstring script = protected_paths::buildUninstallScript(manifest);
    if (script.empty()) {
        errorOut = L"The uninstall script could not be planned from the manifest.";
        return false;
    }
    std::string random;
    if (!randomHex(random, 16)) { errorOut = L"Cannot create atomic recovery filenames."; return false; }
    const std::wstring tempManifest = destDir + L"\\manifest-" + widen(random) + L".tmp";
    const std::wstring tempScript = destDir + L"\\uninstall-" + widen(random) + L".tmp";
    const std::wstring tempNative = destDir + L"\\native-" + widen(random) + L".tmp";
    auto stageFile = [&](const std::wstring& path, const std::string& bytes) {
        HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                  FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;
        const bool ok = writeAllBytes(file, bytes.data(), static_cast<DWORD>(bytes.size()));
        CloseHandle(file);
        if (!ok) DeleteFileW(path.c_str());
        return ok;
    };
    // Manifest entries are ASCII, so the batch file needs no UTF-16 BOM.
    const std::string scriptBytes(script.begin(), script.end());
    if (!stageFile(tempManifest, manifestText)) { errorOut = L"Cannot stage the recovery manifest."; return false; }
    if (!stageFile(tempScript, scriptBytes)) {
        DeleteFileW(tempManifest.c_str()); errorOut = L"Cannot stage the uninstall script."; return false;
    }
    if (!runningUninstaller && (!CopyFileW(module, tempNative.c_str(), TRUE) || !securePayloadPath(tempNative, false, errorOut))) {
        DeleteFileW(tempManifest.c_str()); DeleteFileW(tempScript.c_str()); DeleteFileW(tempNative.c_str());
        errorOut = L"Cannot stage the native uninstaller."; return false;
    }
    const bool manifestWritten = MoveFileExW(tempManifest.c_str(), (destDir + L"\\install-manifest.txt").c_str(),
                                             MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    const bool scriptWritten = manifestWritten && MoveFileExW(tempScript.c_str(), (destDir + L"\\uninstall.bat").c_str(),
                                                              MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    const bool nativeWritten = scriptWritten && (runningUninstaller || MoveFileExW(tempNative.c_str(), nativeUninstaller.c_str(),
        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH));
    DeleteFileW(tempManifest.c_str());
    DeleteFileW(tempScript.c_str());
    DeleteFileW(tempNative.c_str());
    if (!nativeWritten) { errorOut = L"Cannot commit the recovery manifest and uninstaller. No payload files were replaced."; return false; }
    return true;
}

// Only the worker writes the log; UI updates are posted and applied on the UI thread.
void logLine(const std::wstring& text) {
    if (g_log == INVALID_HANDLE_VALUE) return;
    SYSTEMTIME now{};
    GetLocalTime(&now);
    wchar_t time[40] = {};
    swprintf(time, 40, L"[%04u-%02u-%02u %02u:%02u:%02u] ", now.wYear, now.wMonth,
             now.wDay, now.wHour, now.wMinute, now.wSecond);
    const std::string bytes = narrow(std::wstring(time) + text + L"\r\n");
    if (!writeAllBytes(g_log, bytes.data(), static_cast<DWORD>(bytes.size()))) g_logFailed = true;
}

void report(int progress, const std::wstring& text) {
    logLine(text);
    if (!g_options.silent) {
        auto* update = new StatusUpdate{progress, text};
        if (!PostMessageW(g_hWnd, kStatusMessage, 0, reinterpret_cast<LPARAM>(update))) delete update;
    }
}

bool openLog(std::wstring& error) {
    g_logPath = g_options.logPath;
    if (g_logPath.empty()) {
        wchar_t temp[MAX_PATH] = {};
        const DWORD length = GetTempPathW(MAX_PATH, temp);
        std::string random;
        if (!length || length >= MAX_PATH || !randomHex(random, 16)) {
            error = L"Cannot create a setup log in the temporary folder.";
            return false;
        }
        const wchar_t* prefix = g_options.mode == setup::Mode::Uninstall ? L"9NS-Uninstall-"
                               : g_options.mode == setup::Mode::Repair ? L"9NS-Repair-"
                               : L"9NS-Setup-";
        g_logPath = std::wstring(temp) + prefix + widen(random) + L".log";
    }
    const auto check = protected_paths::validateLocalPath(g_logPath);
    if (!check.ok) { error = widen(check.error); return false; }
    // Never overwrite an existing file (including links), even with /log.
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"D:P(A;;FA;;;SY)(A;;FA;;;BA)", SDDL_REVISION_1, &descriptor, nullptr)) {
        error = L"The setup log permissions could not be prepared.";
        return false;
    }
    SECURITY_ATTRIBUTES attributes{sizeof(attributes), descriptor, FALSE};
    g_log = CreateFileW(g_logPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &attributes,
                        CREATE_NEW, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    const DWORD code = GetLastError();
    LocalFree(descriptor);
    if (g_log == INVALID_HANDLE_VALUE) {
        error = L"Cannot create log: " + g_logPath + L" (Windows error " + std::to_wstring(code) +
                L"). Choose a new filename in an existing folder.";
        return false;
    }
    logLine(std::wstring(L"9NS Setup ") + kAppVersion + L"; destination: " + g_options.destination);
    return true;
}

}  // namespace setup_impl

using namespace setup_impl;

#ifdef NS9_INSTALLER_TEST
// Narrow offline seams: tests supply QTemporaryDir roots and never enter the
// installer, preflight, SCM, registry or adapter paths.
namespace setup_test {
bool plan(const std::wstring& src, const std::wstring& relative, const std::wstring& dest,
          const protected_paths::InstallManifest& previous, protected_paths::InstallManifest& manifest,
          std::wstring& error) { return planStagedTree(src, relative, dest, previous, manifest, error); }
bool place(const std::wstring& src, const std::wstring& relative, const std::wstring& dest,
           std::wstring& error) { return moveTreeInto(src, relative, dest, error); }
bool writeRecovery(const std::wstring& dest, protected_paths::InstallManifest& manifest,
                   std::wstring& error) { return createUninstallFiles(dest, manifest, error); }
bool readRecovery(const std::wstring& dest, protected_paths::InstallManifest& manifest,
                  std::wstring& error) { return readPreviousManifest(dest, manifest, error); }
}  // namespace setup_test
#endif  // NS9_INSTALLER_TEST
