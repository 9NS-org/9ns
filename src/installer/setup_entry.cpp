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

using namespace setup_impl;

#ifndef NS9_INSTALLER_TEST
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    int count = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!argv) return 2;
    std::vector<std::wstring> arguments;
    bool silentRequested = false;
    for (int i = 1; i < count; ++i) {
        arguments.emplace_back(argv[i]);
        if (_wcsicmp(argv[i], L"/silent") == 0) silentRequested = true;
    }
    LocalFree(argv);
    g_registeredDir = registeredLocation();
    wchar_t image[32768] = {};
    if (!g_registeredDir.empty() && GetModuleFileNameW(nullptr, image, 32768) &&
        protected_paths::normalizePath(image) == protected_paths::normalizePath(g_registeredDir + L"\\uninstall.exe"))
        g_options.mode = setup::Mode::Uninstall;
    wchar_t programFiles[MAX_PATH] = {};
    if (SHGetFolderPathW(nullptr, CSIDL_PROGRAM_FILES, nullptr, 0, programFiles) != S_OK) return 1;
    g_options.destination = g_registeredDir.empty() ? std::wstring(programFiles) + L"\\9NS" : g_registeredDir;
    std::wstring error;
    if (!setup::parseOptions(arguments, g_options, error)) {
        consoleOutput(error + L"\r\nUse /help for setup options.\r\n");
        if (!silentRequested) MessageBoxW(nullptr, error.c_str(), L"9NS Setup options", MB_OK | MB_ICONERROR);
        return 2;
    }
    if (g_options.help) {
        const std::wstring help = std::wstring(L"9NS Setup ") + kAppVersion + L"\r\n\r\n/silent /acceptlicense   Unattended install (no app launch)\r\n"
            L"/uninstall              Remove 9NS (no /acceptlicense needed)\r\n"
            L"/repair                 Repair the registered 9NS installation\r\n"
            L"/keepdata=yes|no        With /uninstall: keep (default) or remove %ProgramData%\\9NS\r\n"
            L"/dir=<absolute folder>  Install location; existing registration is reused\r\n"
            L"/log=<absolute file>    New UTF-8 log file; parent folder must exist\r\n"
            L"/desktop=yes|no /startmenu=yes|no /service=yes|no /driver=yes|no /launch=yes|no\r\n"
            L"/help or /?             Show this help\r\n\r\n"
            L"Defaults: shortcuts yes; service and driver no; launch yes (never in silent mode).\r\n"
            L"Exit codes: 0 success; 1 installation/log failure; 2 invalid options; 3 preflight failure; "
            L"4 completed with integration warnings; 1602 cancelled.\r\n"
            L"Setup requests elevation; /silent does not bypass UAC. Uninstall always keeps unknown files "
            L"in the installation folder and never deletes a config.json it did not create.\r\n";
        consoleOutput(help);
        if (!silentRequested) MessageBoxW(nullptr, help.c_str(), L"9NS Setup help", MB_OK | MB_ICONINFORMATION);
        return 0;
    }
    for (auto& ch : g_options.destination) if (ch == L'/') ch = L'\\';
    while (g_options.destination.size() > 3 && g_options.destination.back() == L'\\') g_options.destination.pop_back();
    if (g_options.mode != setup::Mode::Install) {
        if (g_registeredDir.empty()) {
            const std::wstring message = L"9NS is not installed on this computer.";
            consoleOutput(message + L"\r\n");
            if (!g_options.silent) MessageBoxW(nullptr, message.c_str(), L"9NS Setup", MB_OK | MB_ICONINFORMATION);
            return 3;
        }
        if (!g_options.destination.empty() &&
            protected_paths::normalizePath(g_options.destination) !=
                protected_paths::normalizePath(g_registeredDir)) {
            const std::wstring message = L"The requested folder does not match the registered installation in " +
                                         g_registeredDir + L".";
            consoleOutput(message + L"\r\n");
            if (!g_options.silent) MessageBoxW(nullptr, message.c_str(), L"9NS Setup", MB_OK | MB_ICONERROR);
            return 3;
        }
        g_options.destination = g_registeredDir;
    }
    // One installer at a time across all Windows sessions, including silent setup.
    HANDLE lock = CreateMutexW(nullptr, FALSE, L"Global\\9NSSetup");
    const bool busy = GetLastError() == ERROR_ALREADY_EXISTS;
    if (!lock || busy) {
        error = L"Another 9NS installer is running, or the setup lock is unavailable.";
        consoleOutput(error + L"\r\n");
        if (!g_options.silent) MessageBoxW(nullptr, error.c_str(), L"9NS Setup", MB_OK | MB_ICONERROR);
        if (lock) CloseHandle(lock);
        return 3;
    }
    if (g_options.silent) {
        const int code = static_cast<int>(installThread(nullptr));
        consoleOutput(L"9NS Setup exit code: " + std::to_wstring(code) + L"\r\nLog: " + g_logPath + L"\r\n");
        CloseHandle(lock);
        return code;
    }
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&controls);
    WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = WndProc; wc.hInstance = instance;
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1)); wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1); wc.lpszClassName = L"9NSSetupClass";
    RegisterClassExW(&wc);
    const UINT dpi = windowDpi(nullptr);
    const int width = MulDiv(kWndWidth, dpi, 96), height = MulDiv(kWndHeight, dpi, 96);
    g_hWnd = CreateWindowExW(WS_EX_APPWINDOW | WS_EX_CONTROLPARENT, wc.lpszClassName,
                             (std::wstring(L"9NS Setup (v") + kAppVersion + L")").c_str(),
                             WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                             (GetSystemMetrics(SM_CXSCREEN) - width) / 2,
                             (GetSystemMetrics(SM_CYSCREEN) - height) / 2,
                             width, height, nullptr, nullptr, instance, nullptr);
    if (!g_hWnd) { CoUninitialize(); CloseHandle(lock); return 1; }
    ShowWindow(g_hWnd, show); UpdateWindow(g_hWnd);
    MSG msg{};
    int status = 0;
    while ((status = GetMessageW(&msg, nullptr, 0, 0)) > 0) {
        if (!IsDialogMessageW(g_hWnd, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    CoUninitialize(); CloseHandle(lock);
    return status == -1 ? 1 : static_cast<int>(msg.wParam);
}
#endif
