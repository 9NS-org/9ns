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
int driverServiceState() {
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scm) {
        return 0;
    }
    int state = 0;
    SC_HANDLE svc = OpenServiceW(scm, service::kDriverServiceName, SERVICE_QUERY_STATUS);
    if (svc) {
        SERVICE_STATUS_PROCESS ssp{};
        DWORD needed = 0;
        state = 2;
        if (QueryServiceStatusEx(svc, SC_STATUS_PROCESS_INFO, reinterpret_cast<LPBYTE>(&ssp), sizeof(ssp), &needed)) {
            state = (ssp.dwCurrentState == SERVICE_RUNNING) ? 1 : 2;
        }
        CloseServiceHandle(svc);
    }
    CloseServiceHandle(scm);
    return state;
}
UINT CALLBACK driverFileQueue(PVOID, UINT notification, UINT_PTR, UINT_PTR) {
    switch (notification) {
        case SPFILENOTIFY_COPYERROR:
        case SPFILENOTIFY_RENAMEERROR:
        case SPFILENOTIFY_DELETEERROR:
        case SPFILENOTIFY_NEEDMEDIA: return FILEOP_ABORT;
        case SPFILENOTIFY_TARGETNEWER: return FALSE;
        default: return TRUE;
    }
}
bool installDriverPackage(const std::wstring& driverDir, std::wstring& errorOut) {
    struct NonInteractiveSetup {
        BOOL previous = SetupSetNonInteractiveMode(TRUE);
        ~NonInteractiveSetup() { SetupSetNonInteractiveMode(previous); }
    } nonInteractive;
    std::wstring infPath = driverDir + L"\\NineNsFlt.inf";
    if (!PathFileExistsW(infPath.c_str())) {
        errorOut = L"Driver package files missing from the install folder.";
        return false;
    }
    if (!SetupCopyOEMInfW(infPath.c_str(), nullptr, SPOST_PATH, 0, nullptr, 0, nullptr, nullptr)) {
        errorOut = L"The driver package could not be registered (Windows error " +
                   std::to_wstring(GetLastError()) + L"). Check the driver signature and catalog.";
        return false;
    }

    HINF hInf = SetupOpenInfFileW(infPath.c_str(), nullptr, INF_STYLE_WIN4, nullptr);
    if (hInf == INVALID_HANDLE_VALUE) {
        errorOut = L"Driver INF could not be opened.";
        return false;
    }

    wchar_t section[LINE_LEN] = {};
    if (!SetupDiGetActualSectionToInstallW(hInf, L"DefaultInstall", section, LINE_LEN, nullptr, nullptr)) {
        SetupCloseInfFile(hInf);
        errorOut = L"The driver INF has no compatible installation section.";
        return false;
    }
    BOOL ok = SetupInstallFromInfSectionW(nullptr, hInf, section, SPINST_FILES,
                                          nullptr, driverDir.c_str(), SP_COPY_NEWER,
                                          driverFileQueue, nullptr, nullptr, nullptr);

    if (ok) {
        const std::wstring services = std::wstring(section) + L".Services";
        ok = SetupInstallServicesFromInfSectionW(hInf, services.c_str(), 0);
    }
    const DWORD code = GetLastError();
    SetupCloseInfFile(hInf);
    if (!ok) {
        errorOut = L"Driver service installation failed (Windows error " + std::to_wstring(code) + L").";
        return false;
    }
    return true;
}
std::wstring registeredLocation() {
    wchar_t path[MAX_PATH] = {};
    DWORD size = sizeof(path);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, kUninstallKey, L"InstallLocation",
                     RRF_RT_REG_SZ, nullptr, path, &size) != ERROR_SUCCESS) return {};
    return path;
}

bool readPreviousManifest(const std::wstring& dest, protected_paths::InstallManifest& manifest,
                          std::wstring& error) {
    HANDLE file = CreateFileW((dest + L"\\install-manifest.txt").c_str(), GENERIC_READ, FILE_SHARE_READ,
                              nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        error = L"The existing installation manifest cannot be read. Use its original installer to recover it.";
        return false;
    }
    LARGE_INTEGER length{};
    const bool validSize = GetFileSizeEx(file, &length) && length.QuadPart > 0 && length.QuadPart <= 1024 * 1024;
    std::string text(validSize ? static_cast<size_t>(length.QuadPart) : 0, '\0');
    DWORD read = 0;
    const bool ok = validSize && ReadFile(file, text.data(), static_cast<DWORD>(text.size()), &read, nullptr) &&
                    read == text.size();
    CloseHandle(file);
    if (!ok) { error = L"The existing installation manifest is unreadable or exceeds 1 MiB."; return false; }
    if (!setup::parsePreviousManifest(text, manifest, error)) return false;
    if (std::none_of(manifest.files.begin(), manifest.files.end(), [](const std::wstring& entry) {
            return _wcsicmp(entry.c_str(), L"9ns.exe") == 0;
        })) { error = L"The manifest does not identify a recoverable 9NS installation."; return false; }
    protected_paths::DeletionPlan plan;
    const auto check = protected_paths::planManifestDeletions(manifest, dest, plan);
    if (!check.ok) { error = widen(check.error); return false; }
    return true;
}

bool serviceIsStopped(const wchar_t* name, std::wstring& error) {
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scm) { error = L"Cannot query Windows services."; return false; }
    SC_HANDLE svc = OpenServiceW(scm, name, SERVICE_QUERY_STATUS);
    const DWORD code = GetLastError();
    CloseServiceHandle(scm);
    if (!svc) {
        if (code == ERROR_SERVICE_DOES_NOT_EXIST) return true;
        error = L"Cannot inspect service " + std::wstring(name) + L" (Windows error " + std::to_wstring(code) + L").";
        return false;
    }
    SERVICE_STATUS_PROCESS status{};
    DWORD needed = 0;
    const bool ok = QueryServiceStatusEx(svc, SC_STATUS_PROCESS_INFO, reinterpret_cast<BYTE*>(&status),
                                         sizeof(status), &needed) != 0;
    CloseServiceHandle(svc);
    if (!ok || status.dwCurrentState != SERVICE_STOPPED) {
        error = L"Stop service " + std::wstring(name) + L" before continuing, then retry setup. "
                L"Stop 9NS normally so it can restore adapter DNS. Setup will not force-stop it.";
        return false;
    }
    return true;
}

bool maintenancePreflight(protected_paths::InstallManifest& previous, std::wstring& error) {
    if (!IsUserAnAdmin()) { error = L"Run setup as Administrator."; return false; }
    const auto check = protected_paths::validateInstallDestination(g_options.destination);
    if (!check.ok) { error = widen(check.error); return false; }
    if (!g_registeredDir.empty() && protected_paths::normalizePath(g_registeredDir) != protected_paths::normalizePath(g_options.destination)) {
        error = L"The requested folder does not match the registered installation."; return false;
    }
    if (isReparsePoint(g_options.destination) || !PathIsDirectoryW(g_options.destination.c_str()) ||
        !parentChainIsProtected(g_options.destination + L"\\maintenance-check", error)) {
        if (error.empty()) error = L"The installation directory is missing or untrusted.";
        return false;
    }
    if (!validateExtractedTree(g_options.destination, error) || !readPreviousManifest(g_options.destination, previous, error)) return false;
    protected_paths::DeletionPlan plan;
    const auto result = protected_paths::planTeardown(previous, g_options.destination, plan);
    if (!result.ok) { error = widen(result.error); return false; }
    return true;
}

bool stopOwnedService(const wchar_t* name, const std::wstring& expectedExe, bool remove, std::wstring& error) {
    SC_HANDLE manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!manager) { error = L"Cannot open Service Control Manager."; return false; }
    SC_HANDLE svc = OpenServiceW(manager, name, SERVICE_QUERY_CONFIG | SERVICE_QUERY_STATUS | SERVICE_STOP | (remove ? DELETE : 0));
    const DWORD opened = GetLastError();
    CloseServiceHandle(manager);
    if (!svc) {
        if (opened == ERROR_SERVICE_DOES_NOT_EXIST) return true;
        error = L"Cannot open service " + std::wstring(name) + L": " + std::to_wstring(opened); return false;
    }
    DWORD needed = 0;
    QueryServiceConfigW(svc, nullptr, 0, &needed);
    std::vector<BYTE> bytes(needed);
    bool owned = needed && QueryServiceConfigW(svc, reinterpret_cast<QUERY_SERVICE_CONFIGW*>(bytes.data()), needed, &needed);
    if (owned) {
        const auto* config = reinterpret_cast<QUERY_SERVICE_CONFIGW*>(bytes.data());
        std::wstring command = config->lpBinaryPathName;
        wchar_t expanded[32768] = {};
        const DWORD length = ExpandEnvironmentStringsW(command.c_str(), expanded, 32768);
        if (length && length <= 32768) command = expanded;
        if (command.compare(0, 12, L"\\SystemRoot\\") == 0) {
            wchar_t windows[MAX_PATH] = {};
            if (GetWindowsDirectoryW(windows, MAX_PATH)) command = std::wstring(windows) + command.substr(11);
        }
        if (command.compare(0, 4, L"\\??\\") == 0) command.erase(0, 4);
        int count = 0;
        LPWSTR* args = CommandLineToArgvW(command.c_str(), &count);
        owned = args && count > 0 && protected_paths::normalizePath(args[0]) == protected_paths::normalizePath(expectedExe);
        if (args) LocalFree(args);
    }
    if (!owned) { CloseServiceHandle(svc); error = L"Service binary identity does not match 9NS: " + std::wstring(name); return false; }
    const ULONGLONG deadline = GetTickCount64() + 60000;
    bool stopped = false;
    do {
        SERVICE_STATUS_PROCESS status{};
        if (!QueryServiceStatusEx(svc, SC_STATUS_PROCESS_INFO, reinterpret_cast<BYTE*>(&status), sizeof(status), &needed)) break;
        if (status.dwCurrentState == SERVICE_STOPPED) { stopped = true; break; }
        if (status.dwCurrentState != SERVICE_STOP_PENDING) {
            SERVICE_STATUS ignored{};
            if (!ControlService(svc, SERVICE_CONTROL_STOP, &ignored) && GetLastError() != ERROR_SERVICE_NOT_ACTIVE) break;
        }
        Sleep(200);
    } while (GetTickCount64() < deadline);
    const bool ok = stopped && (!remove || DeleteService(svc));
    CloseServiceHandle(svc);
    if (!ok) error = L"Service could not be stopped/deleted: " + std::wstring(name) + L". No payload files were removed.";
    return ok;
}


bool findInstalledProcesses(AppProcesses& found, std::wstring& error) {
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) { error = L"Cannot enumerate application processes."; return false; }
    PROCESSENTRY32W entry{}; entry.dwSize = sizeof(entry);
    bool ok = Process32FirstW(snapshot, &entry) != FALSE;
    if (ok) do {
        if (_wcsicmp(entry.szExeFile, L"9ns.exe") != 0) continue;
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, entry.th32ProcessID);
        if (!process) {
            if (GetLastError() == ERROR_INVALID_PARAMETER) continue;
            ok = false; break;
        }
        wchar_t image[32768] = {}; DWORD length = 32768;
        if (!QueryFullProcessImageNameW(process, 0, image, &length)) { CloseHandle(process); ok = false; break; }
        if (protected_paths::normalizePath(image) == protected_paths::normalizePath(g_options.destination + L"\\9ns.exe"))
            found.entries.emplace_back(entry.th32ProcessID, process);
        else CloseHandle(process);
    } while (Process32NextW(snapshot, &entry));
    if (ok && GetLastError() != ERROR_NO_MORE_FILES) ok = false;
    CloseHandle(snapshot);
    if (!ok) error = L"Cannot verify a running 9NS process image. No process was terminated.";
    return ok;
}

BOOL CALLBACK requestAppShutdown(HWND window, LPARAM data) {
    const auto* processes = reinterpret_cast<const AppProcesses*>(data);
    DWORD pid = 0; GetWindowThreadProcessId(window, &pid);
    for (const auto& entry : processes->entries) {
        if (entry.first == pid && WaitForSingleObject(entry.second, 0) == WAIT_TIMEOUT) {
            const UINT message = RegisterWindowMessageW(L"9NS.MaintenanceShutdown");
            if (message) PostMessageW(window, message, 0, 0);
            PostMessageW(window, WM_CLOSE, 0, 0);
            break;
        }
    }
    return TRUE;
}

bool quiesceInstallation(bool removing, std::wstring& error) {
    AppProcesses processes;
    if (!findInstalledProcesses(processes, error)) return false;
    report(10, L"Requesting graceful GUI shutdown and stopping the background service...");
    EnumWindows(requestAppShutdown, reinterpret_cast<LPARAM>(&processes));
    if (!stopOwnedService(service::kServiceName, g_options.destination + L"\\9ns.exe", removing, error)) return false;
    report(15, L"Waiting for the application and its DNS watchdog to exit...");
    const ULONGLONG deadline = GetTickCount64() + 60000;
    for (;;) {
        AppProcesses remaining;
        if (!findInstalledProcesses(remaining, error)) return false;
        if (remaining.entries.empty()) break;
        if (GetTickCount64() >= deadline) {
            error = L"9NS or its watchdog is still running. Exit 9NS from its tray menu and retry. Nothing was force-terminated.";
            return false;
        }
        Sleep(200);
    }
    report(20, L"Restoring saved adapter DNS and clearing the leak-prevention policy...");
    if (!runHidden(g_options.destination + L"\\9ns.exe", L"--restore-dns --quiet")) {
        error = L"DNS restoration failed. Installation files and recovery data were retained. See the service log."; return false;
    }
    return true;
}
bool runAndWait(const std::wstring& application, const std::wstring& arguments, DWORD timeoutMs,
                DWORD& exitCode, std::wstring& error) {
    const std::wstring cmd =
        protected_paths::quoteCommandLineArgument(application) + (arguments.empty() ? L"" : L" " + arguments);
    std::vector<wchar_t> buffer(cmd.begin(), cmd.end());
    buffer.push_back(L'\0');
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, buffer.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                        nullptr, nullptr, &si, &pi)) {
        error = L"Cannot start " + application + L" (Windows error " + std::to_wstring(GetLastError()) + L").";
        return false;
    }
    const DWORD waited = WaitForSingleObject(pi.hProcess, timeoutMs);
    const bool finished = waited == WAIT_OBJECT_0;
    if (finished) GetExitCodeProcess(pi.hProcess, &exitCode);
    if (!finished) TerminateProcess(pi.hProcess, 1);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (!finished) { error = application + L" did not finish in time."; return false; }
    return true;
}

bool serviceStatus(const wchar_t* name, bool& exists, bool& running) {
    exists = false;
    running = false;
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scm) return false;
    SC_HANDLE svc = OpenServiceW(scm, name, SERVICE_QUERY_STATUS);
    CloseServiceHandle(scm);
    if (!svc) return GetLastError() == ERROR_SERVICE_DOES_NOT_EXIST;
    exists = true;
    SERVICE_STATUS_PROCESS status{};
    DWORD needed = 0;
    if (QueryServiceStatusEx(svc, SC_STATUS_PROCESS_INFO, reinterpret_cast<BYTE*>(&status), sizeof(status), &needed))
        running = status.dwCurrentState == SERVICE_RUNNING || status.dwCurrentState == SERVICE_START_PENDING;
    CloseServiceHandle(svc);
    return true;
}
bool removeServiceByName(const wchar_t* name, std::wstring& error) {
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scm) { error = L"Cannot open the Service Control Manager."; return false; }
    SC_HANDLE svc = OpenServiceW(scm, name, SERVICE_STOP | SERVICE_QUERY_STATUS | DELETE);
    const DWORD opened = GetLastError();
    CloseServiceHandle(scm);
    if (!svc) {
        if (opened == ERROR_SERVICE_DOES_NOT_EXIST) return true;
        error = L"Cannot open service " + std::wstring(name) + L" (Windows error " + std::to_wstring(opened) + L").";
        return false;
    }
    constexpr DWORD kTimeoutMs = 60000;
    constexpr DWORD kPollMs = 200;
    const ULONGLONG deadline = GetTickCount64() + kTimeoutMs;
    bool stopped = false;
    while (GetTickCount64() < deadline) {
        SERVICE_STATUS_PROCESS current{};
        DWORD needed = 0;
        if (!QueryServiceStatusEx(svc, SC_STATUS_PROCESS_INFO, reinterpret_cast<BYTE*>(&current),
                                  sizeof(current), &needed)) {
            error = L"Cannot query driver service state (Windows error " + std::to_wstring(GetLastError()) + L").";
            CloseServiceHandle(svc);
            return false;
        }
        if (current.dwCurrentState == SERVICE_STOPPED) {
            stopped = true;
            break;
        }
        if (current.dwCurrentState != SERVICE_STOP_PENDING && current.dwCurrentState != SERVICE_START_PENDING) {
            SERVICE_STATUS ignored{};
            if (!ControlService(svc, SERVICE_CONTROL_STOP, &ignored)) {
                const DWORD code = GetLastError();
                if (code != ERROR_SERVICE_NOT_ACTIVE && code != ERROR_SERVICE_CANNOT_ACCEPT_CTRL) {
                    error = L"Driver service could not be stopped (Windows error " + std::to_wstring(code) + L").";
                    CloseServiceHandle(svc);
                    return false;
                }
            }
        }
        Sleep(kPollMs);
    }
    if (!stopped) {
        error = L"Driver service did not reach STOPPED within 60 seconds; its package and binary were retained.";
        CloseServiceHandle(svc);
        return false;
    }
    const BOOL deleted = DeleteService(svc);
    const DWORD deleteError = deleted ? ERROR_SUCCESS : GetLastError();
    CloseServiceHandle(svc);
    if (!deleted && deleteError != ERROR_SERVICE_MARKED_FOR_DELETE) {
        error = L"Service " + std::wstring(name) + L" could not be deleted (Windows error " +
                std::to_wstring(deleteError) + L"); its package and binary were retained.";
        return false;
    }
    while (GetTickCount64() < deadline) {
        SC_HANDLE manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
        if (!manager) break;
        SC_HANDLE remaining = OpenServiceW(manager, name, SERVICE_QUERY_STATUS);
        const DWORD code = remaining ? ERROR_SUCCESS : GetLastError();
        if (remaining) CloseServiceHandle(remaining);
        CloseServiceHandle(manager);
        if (!remaining && code == ERROR_SERVICE_DOES_NOT_EXIST) return true;
        Sleep(kPollMs);
    }
    error = L"Driver service is stopped but remains registered or delete-pending; its package and binary were retained.";
    return false;
}
std::wstring publishedDriverInf() {
    wchar_t inf[MAX_PATH] = {};
    if (GetWindowsDirectoryW(inf, MAX_PATH) == 0) return {};
    const std::wstring infDir = std::wstring(inf) + L"\\INF";
    WIN32_FIND_DATAW data{};
    HANDLE find = FindFirstFileW((infDir + L"\\oem*.inf").c_str(), &data);
    if (find == INVALID_HANDLE_VALUE) return {};
    std::wstring found;
    do {
        const std::wstring candidate = infDir + L"\\" + data.cFileName;
        HANDLE file = CreateFileW(candidate.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                  FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (file == INVALID_HANDLE_VALUE) continue;
        LARGE_INTEGER length{};
        std::string text;
        if (GetFileSizeEx(file, &length) && length.QuadPart > 0 && length.QuadPart <= 1024 * 1024) {
            text.resize(static_cast<size_t>(length.QuadPart));
            DWORD read = 0;
            if (!ReadFile(file, text.data(), static_cast<DWORD>(text.size()), &read, nullptr)) text.clear();
            else text.resize(read);
        }
        CloseHandle(file);
        if (text.find("NineNsFlt") != std::string::npos) { found = data.cFileName; break; }
    } while (FindNextFileW(find, &data));
    FindClose(find);
    return found;
}
void detectState(DetectedState& state) {
    state = DetectedState{};
    AppProcesses processes;
    std::wstring ignored;
    if (findInstalledProcesses(processes, ignored)) state.guiRunning = !processes.entries.empty();
    if (!serviceStatus(service::kServiceName, state.serviceExists, state.serviceRunning)) {
        state.serviceExists = false;
        state.serviceRunning = false;
    }
    if (!serviceStatus(service::kDriverServiceName, state.driverServiceExists, state.driverRunning)) {
        state.driverServiceExists = false;
        state.driverRunning = false;
    }
    const std::wstring inf = publishedDriverInf();
    state.driverStorePackage = !inf.empty();
    wchar_t windows[MAX_PATH] = {};
    if (GetWindowsDirectoryW(windows, MAX_PATH)) {
        const std::wstring driver = std::wstring(windows) + L"\\System32\\drivers\\NineNsFlt.sys";
        state.driverBinary = PathFileExistsW(driver.c_str()) != FALSE;
    }
    std::wstring data;
    wchar_t common[MAX_PATH] = {};
    if (SHGetFolderPathW(nullptr, CSIDL_COMMON_APPDATA, nullptr, 0, common) == S_OK) {
        data = std::wstring(common) + L"\\9NS";
        state.dataDirPresent = PathIsDirectoryW(data.c_str()) != FALSE;
    }
    state.watchDogRunning = state.guiRunning;
}

std::wstring detectedSummary(const DetectedState& state) {
    auto yes = [](bool value) { return value ? L"Yes" : L"No"; };
    auto detail = [](bool exists, bool running) {
        if (!exists) return std::wstring();
        return running ? std::wstring(L" (running)") : std::wstring(L" (stopped)");
    };
    std::wstring text = L"Detected state:\r\n\r\n";
    text += std::wstring(L"9NS application running: ") + yes(state.guiRunning) + L"\r\n";
    text += std::wstring(L"Background service registered: ") + yes(state.serviceExists) +
            detail(state.serviceExists, state.serviceRunning) + L"\r\n";
    text += std::wstring(L"DNS guard driver service: ") + yes(state.driverServiceExists) +
            detail(state.driverServiceExists, state.driverRunning) + L"\r\n";
    text += std::wstring(L"Driver package in the Windows driver store: ") + yes(state.driverStorePackage) + L"\r\n";
    text += std::wstring(L"Driver binary in System32\\drivers: ") + yes(state.driverBinary) + L"\r\n";
    text += std::wstring(L"Settings in %ProgramData%\\9NS: ") + yes(state.dataDirPresent) + L"\r\n\r\n";
    text += L"Adapter DNS settings are restored before any file is removed.\r\n"
            L"Only files listed in the installation manifest are deleted; unknown files survive.";
    return text;
}

bool preflight(protected_paths::InstallManifest& previous, std::wstring& error) {
    if (!IsWindows10OrGreater()) { error = L"9NS requires Windows 10 or Windows 11."; return false; }
    SYSTEM_INFO info{};
    GetNativeSystemInfo(&info);
    if (info.wProcessorArchitecture != PROCESSOR_ARCHITECTURE_AMD64) {
        error = L"This package requires an x64 Windows system (including the x64 kernel driver).";
        return false;
    }
    if (!IsUserAnAdmin()) { error = L"Run setup as Administrator."; return false; }
    if (!PathFileExistsW(systemHelperPath(L"tar.exe").c_str())) {
        error = L"Windows System32 tar.exe is required. Update Windows before installing.";
        return false;
    }
    HRSRC payload = FindResourceW(nullptr, MAKEINTRESOURCEW(100), RT_RCDATA);
    if (!payload || !SizeofResource(nullptr, payload)) { error = L"The installer payload is missing."; return false; }
    HRSRC license = FindResourceW(nullptr, MAKEINTRESOURCEW(101), RT_RCDATA);
    if (!license || !SizeofResource(nullptr, license)) { error = L"The installer license is missing."; return false; }
    const auto check = protected_paths::validateInstallDestination(g_options.destination);
    if (!check.ok) { error = widen(check.error); return false; }
    if (!g_registeredDir.empty() && protected_paths::normalizePath(g_registeredDir) !=
                                     protected_paths::normalizePath(g_options.destination)) {
        error = L"9NS is already registered in " + g_registeredDir +
                L". Upgrade that location, or uninstall it before choosing another folder.";
        return false;
    }
    if (!parentChainIsProtected(g_options.destination, error)) return false;
    const DWORD attributes = GetFileAttributesW(g_options.destination.c_str());
    if (attributes != INVALID_FILE_ATTRIBUTES) {
        if (!(attributes & FILE_ATTRIBUTE_DIRECTORY) || isReparsePoint(g_options.destination)) {
            error = L"The destination must be a normal, dedicated installation directory."; return false;
        }
        if (!validateExtractedTree(g_options.destination, error)) return false;
        if (!PathIsDirectoryEmptyW(g_options.destination.c_str())) {
            if (!PathFileExistsW((g_options.destination + L"\\install-manifest.txt").c_str())) {
                error = L"Choose an empty folder or an existing 9NS installation with a valid recovery manifest.";
                return false;
            }
            if (!readPreviousManifest(g_options.destination, previous, error)) return false;
        }
    } else if (GetLastError() != ERROR_FILE_NOT_FOUND && GetLastError() != ERROR_PATH_NOT_FOUND) {
        error = L"The destination cannot be inspected."; return false;
    }
    if (!serviceIsStopped(service::kServiceName, error)) return false;
    if (g_options.driver && !serviceIsStopped(service::kDriverServiceName, error)) return false;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) { error = L"Cannot check for running 9NS processes."; return false; }
    PROCESSENTRY32W process{};
    process.dwSize = sizeof(process);
    bool running = false;
    if (!Process32FirstW(snapshot, &process)) {
        CloseHandle(snapshot); error = L"Cannot enumerate running processes."; return false;
    }
    do {
        if (_wcsicmp(process.szExeFile, L"9ns.exe") == 0) { running = true; break; }
    } while (Process32NextW(snapshot, &process));
    CloseHandle(snapshot);
    if (running) {
        error = L"Exit 9NS from its tray menu (not just the window), and wait for its DNS watchdog to exit. "
                L"Setup will not terminate DNS protection or change adapter settings.";
        return false;
    }
    const std::wstring parent = g_options.destination.substr(0, g_options.destination.find_last_of(L'\\'));
    ULARGE_INTEGER free{};
    const ULONGLONG required = std::max<ULONGLONG>(512ULL * 1024 * 1024, 4ULL * SizeofResource(nullptr, payload));
    if (!GetDiskFreeSpaceExW(parent.c_str(), &free, nullptr, nullptr) || free.QuadPart < required) {
        error = L"The destination drive needs at least " + std::to_wstring(required / (1024 * 1024)) + L" MiB free.";
        return false;
    }
    return true;
}

}
