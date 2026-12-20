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
bool configureService(const std::wstring& exe, std::wstring& error) {
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT | SC_MANAGER_CREATE_SERVICE);
    if (!scm) { error = L"Cannot open Service Control Manager."; return false; }
    const std::wstring command = protected_paths::quoteCommandLineArgument(exe) + L" --service";
    SC_HANDLE svc = CreateServiceW(scm, service::kServiceName, service::kServiceDisplayName,
                                   SERVICE_CHANGE_CONFIG, SERVICE_WIN32_OWN_PROCESS, SERVICE_AUTO_START,
                                   SERVICE_ERROR_NORMAL, command.c_str(), nullptr, nullptr, nullptr, nullptr, nullptr);
    bool ok = svc != nullptr;
    if (!svc && GetLastError() == ERROR_SERVICE_EXISTS) {
        svc = OpenServiceW(scm, service::kServiceName, SERVICE_CHANGE_CONFIG);
        ok = svc && ChangeServiceConfigW(svc, SERVICE_NO_CHANGE, SERVICE_NO_CHANGE, SERVICE_NO_CHANGE,
                                         command.c_str(), nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
    }
    if (ok) {
        SERVICE_DESCRIPTIONW description{const_cast<wchar_t*>(service::kServiceDescription)};
        ok = ChangeServiceConfig2W(svc, SERVICE_CONFIG_DESCRIPTION, &description) != 0;
    }
    const DWORD code = GetLastError();
    if (svc) CloseServiceHandle(svc);
    CloseServiceHandle(scm);
    if (!ok) error = L"Windows service registration failed (Windows error " + std::to_wstring(code) + L").";
    return ok;
}

Completion performInstall() {
    std::wstring error;
    if (!openLog(error)) return {1, error};
    report(5, L"Checking Windows, destination, free space and running instances...");
    protected_paths::InstallManifest previous;
    if (!preflight(previous, error)) { report(0, L"Pre-install check failed: " + error); return {3, error}; }
    const std::wstring& dest = g_options.destination;
    report(10, L"Preparing the protected installation directory...");
    if (!CreateDirectoryW(dest.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) {
        error = L"The installation directory could not be created: " + dest;
        report(10, error); return {1, error};
    }
    if (!applyProtectedDacl(dest, L"D:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)(A;OICI;FRFX;;;BU)")) {
        error = L"The installation directory could not be secured: " + dest;
        report(10, error); return {1, error};
    }
    report(20, L"Extracting and verifying the embedded distribution...");
    protected_paths::InstallManifest manifest;
    if (!installPayload(dest, previous, manifest, error)) { report(20, error); return {1, error}; }
    std::wstring warnings;
    auto warn = [&](const std::wstring& message) { warnings += message + L"\r\n"; report(65, L"Warning: " + message); };
    if (g_options.driver) {
        report(50, L"Installing the optional DNS guard driver...");
        if (!installDriverPackage(dest + L"\\driver", error)) warn(error);
        else if (driverServiceState() != 1)
            warn(L"The DNS guard driver is not running. Check driver signing requirements and Windows event logs; "
                 L"setup has not changed test-signing or Secure Boot settings.");
    }
    report(70, L"Configuring shortcuts and Windows integration...");
    const std::wstring exe = dest + L"\\9ns.exe";
    for (const auto& shortcut : {std::pair<bool, int>{g_options.desktop, CSIDL_COMMON_DESKTOPDIRECTORY},
                                 std::pair<bool, int>{g_options.startMenu, CSIDL_COMMON_PROGRAMS}}) {
        if (!shortcut.first) continue;
        wchar_t folder[MAX_PATH] = {};
        if (SHGetFolderPathW(nullptr, shortcut.second, nullptr, 0, folder) != S_OK ||
            !createShortcut(exe, std::wstring(folder) + L"\\9NS.lnk", L"9NS - Advanced System DNS Client", dest))
            warn(shortcut.second == CSIDL_COMMON_PROGRAMS ? L"Start Menu shortcut creation failed." : L"Desktop shortcut creation failed.");
    }
    if (g_options.service && !configureService(exe, error)) warn(error);
    if (!registerUninstaller(dest)) warn(L"Add/Remove Programs registration failed. The uninstall.bat in the install folder is still available.");
    if (!warnings.empty()) {
        report(100, L"Core files installed; some optional integration steps need attention.");
        return {4, L"Core files were installed, but setup reported:\r\n\r\n" + warnings};
    }
    report(100, L"Installation completed successfully. Existing configuration was preserved.");
    return {0, L"9NS is installed and ready.\r\n\r\nExisting configuration in %ProgramData%\\9NS is unchanged. "
               L"Any existing service or driver not selected in setup was left installed. "
               L"A newly registered background service starts on the next Windows boot; setup does not start it now."};
}
Completion performUninstall() {
    std::wstring error;
    if (!openLog(error)) return {1, error};
    report(5, L"Checking the registered installation...");
    const std::wstring& dest = g_options.destination;
    if (g_registeredDir.empty()) {
        error = L"9NS is not installed on this computer.";
        report(0, error);
        return {3, error};
    }
    if (!IsUserAnAdmin()) {
        error = L"Run the uninstaller as Administrator.";
        report(0, error);
        return {3, error};
    }
    protected_paths::InstallManifest manifest;
    if (!readPreviousManifest(dest, manifest, error)) { report(0, error); return {3, error}; }

    DetectedState detected;
    detectState(detected);
    logLine(L"Detected: gui=" + std::to_wstring(detected.guiRunning) +
            L" service=" + std::to_wstring(detected.serviceExists) +
            L" driver=" + std::to_wstring(detected.driverServiceExists) +
            L" driverStore=" + std::to_wstring(detected.driverStorePackage) +
            L" data=" + std::to_wstring(detected.dataDirPresent));

    std::wstring warnings;
    auto warn = [&](const std::wstring& message) { warnings += message + L"\r\n"; report(85, L"Warning: " + message); };

    report(10, L"Closing 9NS and stopping the background service...");
    AppProcesses processes;
    if (!findInstalledProcesses(processes, error)) { report(10, error); return {1, error}; }
    EnumWindows(requestAppShutdown, reinterpret_cast<LPARAM>(&processes));
    {
        std::wstring serviceError;
        if (!stopOwnedService(service::kServiceName, dest + L"\\9ns.exe", true, serviceError) &&
            serviceError.find(L"does not match") == std::wstring::npos)
            warn(serviceError);
    }
    report(18, L"Waiting for 9NS and its DNS watchdog to exit...");
    {
        const ULONGLONG deadline = GetTickCount64() + 10000;
        for (;;) {
            AppProcesses remaining;
            if (!findInstalledProcesses(remaining, error)) { warn(error); break; }
            if (remaining.entries.empty()) break;
            if (GetTickCount64() >= deadline) {
                for (const auto& entry : remaining.entries) TerminateProcess(entry.second, 0);
                Sleep(300);
                break;
            }
            Sleep(200);
        }
    }
    report(28, L"Restoring saved adapter DNS and clearing the leak-prevention policy...");
    if (PathFileExistsW((dest + L"\\9ns.exe").c_str())) {
        DWORD exitCode = 1;
        std::wstring runError;
        if (!runAndWait(dest + L"\\9ns.exe", L"--restore-dns --quiet", 30000, exitCode, runError) || exitCode != 0)
            warn(L"Adapter DNS could not be restored automatically (" +
                 (runError.empty() ? L"9ns.exe returned " + std::to_wstring(exitCode) : runError) +
                 L"). Check each adapter's DNS servers and set them manually.");
        else
            logLine(L"Adapter DNS restored and the leak-prevention policy cleared.");
    }

    report(40, L"Removing the optional DNS guard driver...");
    {
        std::wstring driverError;
        if (!removeServiceByName(service::kDriverServiceName, driverError)) {
            warn(driverError);
        } else {
            const std::wstring inf = publishedDriverInf();
            if (!inf.empty() && !SetupUninstallOEMInfW(inf.c_str(), SUOI_FORCEDELETE, nullptr))
                warn(L"The driver package " + inf + L" could not be removed from the Windows driver store.");
            wchar_t windows[MAX_PATH] = {};
            if (GetWindowsDirectoryW(windows, MAX_PATH)) {
                const std::wstring binary = std::wstring(windows) + L"\\System32\\drivers\\NineNsFlt.sys";
                if (PathFileExistsW(binary.c_str()) && !DeleteFileW(binary.c_str()))
                    warn(L"The driver binary " + binary + L" could not be deleted.");
            }
        }
    }

    report(50, L"Removing shortcuts...");
    std::wstring exeMissing;
    for (const int folderId : {CSIDL_COMMON_DESKTOPDIRECTORY, CSIDL_COMMON_PROGRAMS}) {
        wchar_t folder[MAX_PATH] = {};
        if (SHGetFolderPathW(nullptr, folderId, nullptr, 0, folder) != S_OK) continue;
        const std::wstring link = std::wstring(folder) + L"\\9NS.lnk";
        if (PathFileExistsW(link.c_str()) && !DeleteFileW(link.c_str()))
            warn(folderId == CSIDL_COMMON_PROGRAMS ? L"The Start Menu shortcut could not be deleted."
                                                  : L"The Desktop shortcut could not be deleted.");
    }
    if (RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\9NS") != ERROR_SUCCESS &&
        GetLastError() != ERROR_FILE_NOT_FOUND && GetLastError() != ERROR_PATH_NOT_FOUND)
        warn(L"HKEY_CURRENT_USER\\Software\\9NS could not be removed.");

    report(60, L"Removing installed files...");
    protected_paths::DeletionPlan plan;
    const auto planned = protected_paths::planTeardown(manifest, dest, plan);
    if (!planned.ok) { report(60, widen(planned.error)); return {3, widen(planned.error)}; }
    const std::wstring normalizedRoot = protected_paths::normalizePath(dest);
    const std::wstring runningImage = dest + L"\\uninstall.exe";
    bool fileFailure = false;
    for (const std::wstring& file : plan.files) {
        const std::wstring relative =
            file.size() > normalizedRoot.size() + 1
                ? std::wstring(file.begin() + static_cast<std::ptrdiff_t>(normalizedRoot.size() + 1), file.end())
                : std::wstring();
        if (setup::preserveExistingFile(relative)) continue;
        if (protected_paths::normalizePath(file) == protected_paths::normalizePath(runningImage)) continue;
        if (PathFileExistsW(file.c_str()) && !DeleteFileW(file.c_str())) {
            fileFailure = true;
            warn(L"Cannot delete " + file + L" (Windows error " + std::to_wstring(GetLastError()) + L").");
        }
    }
    for (const std::wstring& directory : plan.directories) {
        if (!RemoveDirectoryW(directory.c_str()) && GetLastError() != ERROR_FILE_NOT_FOUND &&
            GetLastError() != ERROR_PATH_NOT_FOUND) {
            warn(L"Cannot remove directory " + directory + L" (Windows error " +
                 std::to_wstring(GetLastError()) + L"). Unknown files inside it were kept.");
        }
    }

    bool dataPurged = false;
    if (!g_options.keepData) {
        report(72, L"Removing settings, logs and the DNS backup in %ProgramData%\\9NS...");
        wchar_t common[MAX_PATH] = {};
        std::wstring dataDir;
        if (SHGetFolderPathW(nullptr, CSIDL_COMMON_APPDATA, nullptr, 0, common) == S_OK)
            dataDir = std::wstring(common) + L"\\9NS";
        if (!dataDir.empty() && PathIsDirectoryW(dataDir.c_str())) {
            std::vector<std::wstring> names;
            WIN32_FIND_DATAW entry{};
            HANDLE find = FindFirstFileW((dataDir + L"\\*").c_str(), &entry);
            if (find != INVALID_HANDLE_VALUE) {
                do {
                    if (entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
                    names.emplace_back(entry.cFileName);
                } while (FindNextFileW(find, &entry));
                FindClose(find);
            }
            protected_paths::DeletionPlan purge;
            const auto purgePlan = protected_paths::planDataPurge(dataDir, common, names, purge);
            if (!purgePlan.ok) warn(widen(purgePlan.error));
            for (const std::wstring& file : purge.files)
                if (PathFileExistsW(file.c_str()) && !DeleteFileW(file.c_str()))
                    warn(L"Cannot delete " + file + L".");
            if (RemoveDirectoryW(dataDir.c_str())) dataPurged = true;
            else
                warn(L"%ProgramData%\\9NS was kept because it still contains files 9NS did not create.");
        }
    }
    bool arpRemoved = false;
    if (!fileFailure) {
        report(80, L"Removing the Add/Remove Programs entry...");
        if (RegDeleteTreeW(HKEY_LOCAL_MACHINE, kUninstallKey) == ERROR_SUCCESS) arpRemoved = true;
        else if (GetLastError() != ERROR_FILE_NOT_FOUND && GetLastError() != ERROR_PATH_NOT_FOUND)
            warn(L"The Add/Remove Programs entry could not be removed.");
    } else {
        warn(L"The Add/Remove Programs entry was kept so you can retry the uninstall.");
    }
    {
        wchar_t module[32768] = {};
        const DWORD length = GetModuleFileNameW(nullptr, module, 32768);
        if (length && length < 32768) {
            const std::wstring running = module;
            if (PathFileExistsW(running.c_str()) &&
                protected_paths::normalizePath(running) != protected_paths::normalizePath(dest + L"\\9ns.exe")) {
                if (!MoveFileExW(running.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT))
                    warn(L"This uninstaller could not be scheduled for deletion: " + running);
            }
        }
    }

    const std::wstring kept = g_options.keepData
        ? L"Your settings, logs and DNS backup in %ProgramData%\\9NS were kept."
        : (dataPurged ? L"Your settings in %ProgramData%\\9NS were removed."
                      : L"%ProgramData%\\9NS was kept because it contains files 9NS did not create.");
    const std::wstring intro = warnings.empty()
        ? L"9NS was removed from this computer."
        : L"9NS was partially removed. Review the following before retrying:";
    if (!warnings.empty()) {
        report(100, intro);
        return {4, intro + L"\r\n\r\n" + warnings + L"\r\n" + kept +
                       (arpRemoved ? L"" : L"\r\nThe Add/Remove Programs entry was retained.")};
    }
    report(100, L"9NS was removed successfully.");
    return {0, intro + L"\r\n\r\n" + kept +
                   L"\r\n\r\nAny files in the installation folder that 9NS did not create were left in place."};
}

Completion performRepair() {
    std::wstring error;
    if (!openLog(error)) return {1, error};
    report(5, L"Checking the registered installation...");
    if (g_registeredDir.empty()) {
        error = L"9NS is not installed on this computer.";
        report(0, error);
        return {3, error};
    }
    if (!IsUserAnAdmin()) { error = L"Run setup as Administrator."; report(0, error); return {3, error}; }
    protected_paths::InstallManifest previous;
    if (!readPreviousManifest(g_options.destination, previous, error)) { report(0, error); return {3, error}; }
    report(10, L"Closing 9NS and stopping the background service...");
    DetectedState detected;
    detectState(detected);
    AppProcesses processes;
    if (!findInstalledProcesses(processes, error)) { report(10, error); return {1, error}; }
    EnumWindows(requestAppShutdown, reinterpret_cast<LPARAM>(&processes));
    {
        std::wstring serviceError;
        if (!stopOwnedService(service::kServiceName, g_options.destination + L"\\9ns.exe", false, serviceError) &&
            serviceError.find(L"does not match") == std::wstring::npos) {
            report(10, serviceError);
            return {1, serviceError};
        }
    }
    report(18, L"Waiting for 9NS and its DNS watchdog to exit...");
    {
        const ULONGLONG deadline = GetTickCount64() + 15000;
        for (;;) {
            AppProcesses remaining;
            if (!findInstalledProcesses(remaining, error)) { report(18, error); return {1, error}; }
            if (remaining.entries.empty()) break;
            if (GetTickCount64() >= deadline) {
                error = L"9NS is still running. Exit it from the tray menu and retry the repair.";
                report(18, error);
                return {1, error};
            }
            Sleep(200);
        }
    }
    report(25, L"Restoring saved adapter DNS...");
    if (PathFileExistsW((g_options.destination + L"\\9ns.exe").c_str()))
        runHidden(g_options.destination + L"\\9ns.exe", L"--restore-dns --quiet");

    report(35, L"Re-extracting and verifying the application files...");
    protected_paths::InstallManifest manifest;
    if (!installPayload(g_options.destination, previous, manifest, error)) { report(35, error); return {1, error}; }

    std::wstring warnings;
    auto warn = [&](const std::wstring& message) { warnings += message + L"\r\n"; report(70, L"Warning: " + message); };
    const std::wstring exe = g_options.destination + L"\\9ns.exe";
    report(60, L"Configuring shortcuts and Windows integration...");
    for (const auto& shortcut : {std::pair<bool, int>{g_options.desktop, CSIDL_COMMON_DESKTOPDIRECTORY},
                                 std::pair<bool, int>{g_options.startMenu, CSIDL_COMMON_PROGRAMS}}) {
        if (!shortcut.first) continue;
        wchar_t folder[MAX_PATH] = {};
        if (SHGetFolderPathW(nullptr, shortcut.second, nullptr, 0, folder) != S_OK ||
            !createShortcut(exe, std::wstring(folder) + L"\\9NS.lnk", L"9NS - Advanced System DNS Client",
                            g_options.destination))
            warn(shortcut.second == CSIDL_COMMON_PROGRAMS ? L"Start Menu shortcut creation failed."
                                                          : L"Desktop shortcut creation failed.");
    }
    if (g_options.service && !configureService(exe, error)) warn(error);
    if (g_options.driver && !installDriverPackage(g_options.destination + L"\\driver", error)) warn(error);
    if (!registerUninstaller(g_options.destination)) warn(L"Add/Remove Programs registration failed.");
    if (!warnings.empty()) {
        report(100, L"Core files repaired; some optional integration steps need attention.");
        return {4, L"Core files were repaired, but setup reported:\r\n\r\n" + warnings};
    }
    report(100, L"Repair completed successfully.");
    return {0, L"9NS was repaired in " + g_options.destination +
                   L".\r\n\r\nYour settings, logs and DNS backup in %ProgramData%\\9NS were not modified."};
}

DWORD WINAPI installThread(LPVOID) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    Completion result;
    try {
        switch (g_options.mode) {
            case setup::Mode::Uninstall: result = performUninstall(); break;
            case setup::Mode::Repair: result = performRepair(); break;
            default: result = performInstall(); break;
        }
    } catch (const std::exception& e) { result = {1, L"Setup stopped: " + widen(e.what())}; logLine(result.text); }
    if (g_logFailed && (result.code == 0 || result.code == 4)) {
        result.code = 4;
        result.text += L"\r\nSetup could not write the complete log. Check available disk space and permissions.";
    }
    if (g_log != INVALID_HANDLE_VALUE) { CloseHandle(g_log); g_log = INVALID_HANDLE_VALUE; }
    CoUninitialize();
    if (!g_options.silent) {
        auto* completion = new Completion(std::move(result));
        if (!PostMessageW(g_hWnd, kCompleteMessage, 0, reinterpret_cast<LPARAM>(completion))) delete completion;
        return 0;
    }
    consoleOutput(result.text + L"\r\n");
    return static_cast<DWORD>(result.code);
}
} 
