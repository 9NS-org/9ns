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
namespace {
constexpr UINT_PTR kOrbitTimer = 71;
constexpr int kArtwork = 121;
ULONGLONG orbitStart = 0;

void drawOrbit(const DRAWITEMSTRUCT& item) {
    const auto elapsed = orbitStart ? GetTickCount64() - orbitStart : 0;
    const int frame = static_cast<int>((elapsed % 36000) * 432 / 36000);
    HRSRC resource = FindResourceW(nullptr, MAKEINTRESOURCEW(1000 + frame), RT_RCDATA);
    HGLOBAL data = resource ? LoadResource(nullptr, resource) : nullptr;
    if (!data) return;
    const int side = item.rcItem.right - item.rcItem.left;
    HICON icon = CreateIconFromResourceEx(static_cast<PBYTE>(LockResource(data)), SizeofResource(nullptr, resource),
                                         TRUE, 0x30000, side, side, LR_DEFAULTCOLOR);
    if (!icon) return;
    DrawIconEx(item.hDC, 0, 0, icon, side, side, 0, GetSysColorBrush(COLOR_BTNFACE), DI_NORMAL);
    DestroyIcon(icon);
}
}

HWND addControl(Page page, const wchar_t* type, const wchar_t* text, DWORD style,
                int x, int y, int width, int height, int id = 0, DWORD extended = 0) {
    HWND control = CreateWindowExW(extended, type, text, WS_CHILD | style, x, y, width, height,
                                   g_hWnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(g_hFontNormal), TRUE);
    g_pages[static_cast<int>(page)].push_back(control);
    return control;
}

bool checked(HWND control) { return SendMessageW(control, BM_GETCHECK, 0, 0) == BST_CHECKED; }
void check(HWND control, bool value) { SendMessageW(control, BM_SETCHECK, value ? BST_CHECKED : BST_UNCHECKED, 0); }

std::wstring summary() {
    auto yes = [](bool value) { return value ? L"Yes" : L"No"; };
    return std::wstring(g_registeredDir.empty() ? L"Install" : L"Upgrade / reinstall") + L" 9NS " + kAppVersion + L"\r\n\r\nFolder: " +
           g_options.destination + L"\r\nDesktop shortcut: " + yes(g_options.desktop) +
           L"\r\nStart Menu shortcut: " + yes(g_options.startMenu) + L"\r\nRegister background service: " + yes(g_options.service) +
           L"\r\nInstall kernel DNS guard: " + yes(g_options.driver) + L"\r\nLaunch on Finish: " + yes(g_options.launch) +
           L"\r\n\r\nRuntime configuration and DNS backups in %ProgramData%\\9NS are not modified. "
           L"Existing service/driver integrations are not removed when unchecked.\r\n\r\n"
           L"Setup checks that 9NS is stopped before replacing files. No automatic reboot or DNS redirection. "
           L"The driver requires a Windows-trusted signature (or an already configured test-signing system); "
           L"setup never changes test-signing or Secure Boot.\r\n\r\nA timestamped UTF-8 setup log is saved in %TEMP% "
           L"unless /log= specifies a new file.";
}
std::vector<Page> pageSequence() {
    switch (g_options.mode) {
        case setup::Mode::Uninstall: return {Page::Remove, Page::Progress, Page::Finish};
        case setup::Mode::Repair: return {Page::Review, Page::Progress, Page::Finish};
        default:
            if (!g_custom) return {Page::License, Page::Progress, Page::Finish};
            return {Page::License, Page::Destination, Page::Components, Page::Review, Page::Progress, Page::Finish};
    }
}

constexpr int kDonate = 122;

bool canDonate() {
    return g_page == Page::Finish && g_options.mode == setup::Mode::Install && g_exitCode == 0;
}

void showPage(Page page) {
    KillTimer(g_hWnd, kOrbitTimer);
    orbitStart = 0;
    BOOL animate = TRUE;
    if (page == Page::Progress && SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0) && animate) {
        orbitStart = GetTickCount64();
        SetTimer(g_hWnd, kOrbitTimer, 83, nullptr);
    }
    g_page = page;
    for (int i = 0; i < kPageCount; ++i)
        for (HWND control : g_pages[i]) ShowWindow(control, i == static_cast<int>(page) ? SW_SHOW : SW_HIDE);
    const wchar_t* titles[kPageCount] = {L"Install 9NS",
                               L"Installation folder", L"Components and shortcuts", L"Ready to install",
                               L"Remove 9NS", L"Installing 9NS", L"Setup complete"};
    const std::vector<Page> sequence = pageSequence();
    const auto position = std::find(sequence.begin(), sequence.end(), page);
    const int index = position == sequence.end() ? 0 : static_cast<int>(position - sequence.begin());
    const wchar_t* title = page == Page::Progress && g_options.mode == setup::Mode::Uninstall
        ? L"Removing 9NS"
        : page == Page::Progress && g_options.mode == setup::Mode::Repair ? L"Repairing 9NS"
        : titles[static_cast<int>(page)];
    SetWindowTextW(g_hTitle, title);
    const std::wstring step = std::wstring(L"9NS ") + kAppVersion +
        (g_custom ? L"  |  Custom installation" : L"");
    SetWindowTextW(g_hSubtitle, step.c_str());
    ShowWindow(g_hBtnBack, index > 0 && page != Page::Progress && page != Page::Finish ? SW_SHOW : SW_HIDE);
    ShowWindow(g_hBtnCancel, page == Page::Finish ? SW_HIDE : SW_SHOW);
    ShowWindow(GetDlgItem(g_hWnd, kDonate), canDonate() ? SW_SHOW : SW_HIDE);
    EnableWindow(g_hBtnCancel, page != Page::Progress);
    EnableWindow(g_hBtnInstall, page != Page::Progress && (page != Page::License || checked(g_hAccept)));
    const bool uninstall = g_options.mode == setup::Mode::Uninstall;
    const bool repair = g_options.mode == setup::Mode::Repair;
    SetWindowTextW(g_hBtnInstall, page == Page::Remove ? L"Remove"
                                  : page == Page::License && !g_custom ? L"Install"
                                  : page == Page::Review && repair ? L"Repair"
                                  : page == Page::Review ? L"Install"
                                  : page == Page::Finish ? L"Finish" : L"Next >");
    if (page == Page::Review && uninstall && g_hDetected) SetWindowTextW(g_hReview, detectedSummary(g_detected).c_str());
    else if (page == Page::Review) SetWindowTextW(g_hReview, summary().c_str());
    SetFocus(page == Page::License && !checked(g_hAccept) ? g_hAccept : g_hBtnInstall);
}

std::wstring licenseText() {
    HRSRC resource = FindResourceW(nullptr, MAKEINTRESOURCEW(101), RT_RCDATA);
    HGLOBAL data = resource ? LoadResource(nullptr, resource) : nullptr;
    const char* bytes = data ? static_cast<const char*>(LockResource(data)) : nullptr;
    if (!bytes) return {};
    std::wstring text = widen(std::string(bytes, SizeofResource(nullptr, resource)));
    std::wstring crlf;
    for (wchar_t ch : text) { if (ch == L'\n' && (crlf.empty() || crlf.back() != L'\r')) crlf += L'\r'; crlf += ch; }
    return crlf;
}

void createPages() {

    const std::wstring license = licenseText();
    const std::wstring folder = L"Install for all users in " + g_options.destination;
    addControl(Page::License, L"STATIC", folder.c_str(), SS_PATHELLIPSIS | SS_NOPREFIX, 28, 95, 620, 25);
    addControl(Page::License, L"STATIC", L"Exit 9NS before installing. Existing settings are preserved.", 0, 28, 125, 620, 25);
    addControl(Page::License, L"EDIT", license.c_str(), ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL | WS_TABSTOP,
               28, 160, 620, 200, 0, WS_EX_CLIENTEDGE);
    g_hAccept = addControl(Page::License, L"BUTTON", L"I accept the GNU Affero General Public License v3.0", BS_AUTOCHECKBOX | WS_TABSTOP,
                           28, 370, 620, 26, 110);
    g_hCustom = addControl(Page::License, L"BUTTON", L"Customize folder, shortcuts, service and driver", BS_AUTOCHECKBOX | WS_TABSTOP,
                           28, 405, 620, 26, 112);
    check(g_hAccept, g_options.acceptLicense);
    if (license.empty()) EnableWindow(g_hAccept, FALSE);

    addControl(Page::Destination, L"STATIC", L"Choose a dedicated folder under a protected local directory, such as Program Files. "
               L"Upgrades use the existing registered location. Network shares and reparse points are not supported.", 0, 28, 100, 620, 75);
    g_hEditDest = addControl(Page::Destination, L"EDIT", g_options.destination.c_str(), ES_AUTOHSCROLL | WS_TABSTOP,
                             28, 200, 500, 28, 0, WS_EX_CLIENTEDGE);
    SendMessageW(g_hEditDest, EM_SETLIMITTEXT, MAX_PATH - 1, 0);
    addControl(Page::Destination, L"BUTTON", L"Browse...", WS_TABSTOP, 540, 198, 108, 30, 101);
    addControl(Page::Destination, L"STATIC", L"Configuration and runtime logs stay in %ProgramData%\\9NS. "
               L"Setup never replaces that configuration or changes adapter DNS settings.", 0, 28, 265, 620, 80);
    g_hChkDesktop = addControl(Page::Components, L"BUTTON", L"Create a Desktop shortcut", BS_AUTOCHECKBOX | WS_TABSTOP, 28, 105, 620, 26);
    g_hChkStartMenu = addControl(Page::Components, L"BUTTON", L"Create a Start Menu shortcut", BS_AUTOCHECKBOX | WS_TABSTOP, 28, 145, 620, 26);
    g_hChkService = addControl(Page::Components, L"BUTTON", L"Register background Windows service (auto-start on next boot)", BS_AUTOCHECKBOX | WS_TABSTOP, 28, 185, 620, 26);
    g_hChkDriver = addControl(Page::Components, L"BUTTON", L"Install DNS guard driver (kernel; blocks non-loopback DNS)", BS_AUTOCHECKBOX | WS_TABSTOP, 28, 225, 620, 26);
    g_hChkLaunch = addControl(Page::Components, L"BUTTON", L"Launch 9NS when I click Finish", BS_AUTOCHECKBOX | WS_TABSTOP, 28, 265, 620, 26);
    check(g_hChkDesktop, g_options.desktop); check(g_hChkStartMenu, g_options.startMenu);
    check(g_hChkService, g_options.service); check(g_hChkDriver, g_options.driver); check(g_hChkLaunch, g_options.launch);
    addControl(Page::Components, L"STATIC", L"Driver installation is optional and may fail if its signature is not trusted by Windows. "
               L"Setup does not enable test-signing or disable Secure Boot.\r\n\r\nUnchecking an option does not remove an existing shortcut, service or driver.",
               0, 28, 315, 620, 105);
    g_hReview = addControl(Page::Review, L"EDIT", L"", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL | WS_TABSTOP,
                           28, 100, 620, 330, 0, WS_EX_CLIENTEDGE);
    addControl(Page::Remove, L"STATIC", L"Setup will stop 9NS, restore adapter DNS, remove the background service, "
               L"the optional DNS guard driver and its driver-store package, both shortcuts and the installed files, "
               L"and then delete the Add/Remove Programs entry.", 0, 28, 100, 620, 60);
    g_hDetected = addControl(Page::Remove, L"EDIT", L"", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL,
                             28, 165, 620, 200, 0, WS_EX_CLIENTEDGE);
    g_hChkRemoveData = addControl(Page::Remove, L"BUTTON",
                                  L"Also remove my settings, logs and DNS backup in %ProgramData%\\9NS",
                                  BS_AUTOCHECKBOX | WS_TABSTOP, 28, 380, 620, 26, 120);
    check(g_hChkRemoveData, !g_options.keepData);
    detectState(g_detected);
    SetWindowTextW(g_hDetected, detectedSummary(g_detected).c_str());
    addControl(Page::Progress, L"STATIC", L"", SS_OWNERDRAW, 225, 85, 240, 240, kArtwork);
    g_hProgress = addControl(Page::Progress, PROGRESS_CLASSW, L"", PBS_SMOOTH, 28, 328, 620, 16);
    SendMessageW(g_hProgress, PBM_SETRANGE, 0, MAKELPARAM(0, 100));
    g_hStatus = addControl(Page::Progress, L"STATIC", L"Preparing...", SS_CENTER | SS_NOPREFIX, 28, 352, 620, 40);
    g_hDetails = addControl(Page::Progress, L"EDIT", L"", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL | WS_TABSTOP,
                            28, 397, 620, 50, 0, WS_EX_CLIENTEDGE);
    SendMessageW(g_hDetails, EM_SETLIMITTEXT, 128000, 0);
    g_hFinish = addControl(Page::Finish, L"EDIT", L"", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL | WS_TABSTOP,
                           28, 100, 620, 330, 0, WS_EX_CLIENTEDGE);
}

void nextPage() {
    const std::vector<Page> sequence = pageSequence();
    const auto position = std::find(sequence.begin(), sequence.end(), g_page);
    if (position == sequence.end()) return;
    switch (g_page) {
        case Page::Destination: {
            wchar_t path[MAX_PATH] = {};
            GetWindowTextW(g_hEditDest, path, MAX_PATH);
            std::wstring dest = path;
            for (auto& ch : dest) if (ch == L'/') ch = L'\\';
            while (dest.size() > 3 && dest.back() == L'\\') dest.pop_back();
            const auto check = protected_paths::validateInstallDestination(dest);
            if (!check.ok) { MessageBoxW(g_hWnd, widen(check.error).c_str(), L"Installation folder", MB_OK | MB_ICONWARNING); break; }
            g_options.destination = std::move(dest);
            showPage(Page::Components); break;
        }
        case Page::Components:
            g_options.desktop = checked(g_hChkDesktop); g_options.startMenu = checked(g_hChkStartMenu);
            g_options.service = checked(g_hChkService); g_options.driver = checked(g_hChkDriver);
            g_options.launch = checked(g_hChkLaunch);
            showPage(Page::Review); break;
        case Page::License:
            if (!checked(g_hAccept)) break;
            g_options.acceptLicense = true;
            if (g_custom) { showPage(Page::Destination); break; }
            [[fallthrough]];
        case Page::Remove:
        case Page::Review: {
            if (g_page == Page::Remove) g_options.keepData = !checked(g_hChkRemoveData);
            g_installing = true;
            showPage(Page::Progress);
            HANDLE thread = CreateThread(nullptr, 0, installThread, nullptr, 0, nullptr);
            if (!thread) {
                auto* failure = new Completion{1, L"The setup worker could not be started."};
                PostMessageW(g_hWnd, kCompleteMessage, 0, reinterpret_cast<LPARAM>(failure));
            } else CloseHandle(thread);
            break;
        }
        case Page::Finish:
            if (g_options.launch && g_options.mode == setup::Mode::Install &&
                (g_exitCode == 0 || g_exitCode == 4)) {
                const std::wstring exe = g_options.destination + L"\\9ns.exe";
                if (reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", exe.c_str(), nullptr,
                                                           g_options.destination.c_str(), SW_SHOW)) <= 32)
                    MessageBoxW(g_hWnd, L"9NS could not be launched. Open it from the Start Menu or installation folder.",
                                L"9NS Setup", MB_OK | MB_ICONWARNING);
            }
            DestroyWindow(g_hWnd); break;
        default: break;
    }
}

UINT windowDpi(HWND window) {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (window) {
        using GetWindowDpi = UINT (WINAPI*)(HWND);
        const FARPROC function = GetProcAddress(user32, "GetDpiForWindow");
        GetWindowDpi getDpi = nullptr;
        static_assert(sizeof(getDpi) == sizeof(function), "Windows function pointer sizes must match");
        std::memcpy(&getDpi, &function, sizeof(getDpi));
        if (getDpi) return getDpi(window);
    } else {
        using GetSystemDpi = UINT (WINAPI*)();
        const FARPROC function = GetProcAddress(user32, "GetDpiForSystem");
        GetSystemDpi getDpi = nullptr;
        static_assert(sizeof(getDpi) == sizeof(function), "Windows function pointer sizes must match");
        std::memcpy(&getDpi, &function, sizeof(getDpi));
        if (getDpi) return getDpi();
    }
    HDC context = GetDC(window);
    const int dpi = context ? GetDeviceCaps(context, LOGPIXELSX) : 96;
    if (context) ReleaseDC(window, context);
    return dpi > 0 ? static_cast<UINT>(dpi) : 96;
}

void scaleControls(UINT dpi) {
    if (!dpi) return;
    const HFONT previousNormal = g_hFontNormal;
    const HFONT previousTitle = g_hFontTitle;
    g_hFontNormal = CreateFontW(-MulDiv(16, dpi, 96), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    g_hFontTitle = CreateFontW(-MulDiv(24, dpi, 96), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                              OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    for (HWND child = GetWindow(g_hWnd, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
        RECT rect{};
        GetWindowRect(child, &rect);
        MapWindowPoints(nullptr, g_hWnd, reinterpret_cast<POINT*>(&rect), 2);
        SetWindowPos(child, nullptr, MulDiv(rect.left, dpi, g_dpi), MulDiv(rect.top, dpi, g_dpi),
                     MulDiv(rect.right - rect.left, dpi, g_dpi), MulDiv(rect.bottom - rect.top, dpi, g_dpi),
                     SWP_NOZORDER | SWP_NOACTIVATE);
        SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(child == g_hTitle ? g_hFontTitle : g_hFontNormal), TRUE);
    }
    g_dpi = dpi;
    if (previousNormal) DeleteObject(previousNormal);
    if (previousTitle) DeleteObject(previousTitle);
}

LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    static const setup::Options initialOptions = g_options;
    switch (msg) {
        case WM_CREATE: {
            g_hWnd = hWnd;
            g_hFontNormal = CreateFontW(-16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
            g_hFontTitle = CreateFontW(-24, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                      OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
            g_hTitle = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE, 28, 20, 620, 34, hWnd, nullptr, nullptr, nullptr);
            SendMessageW(g_hTitle, WM_SETFONT, reinterpret_cast<WPARAM>(g_hFontTitle), TRUE);
            g_hSubtitle = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE, 28, 60, 620, 25, hWnd, nullptr, nullptr, nullptr);
            SendMessageW(g_hSubtitle, WM_SETFONT, reinterpret_cast<WPARAM>(g_hFontNormal), TRUE);
            createPages();
            auto button = [&](const wchar_t* text, int x, int id) {
                HWND control = CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                               x, 465, 108, 32, hWnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
                SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(g_hFontNormal), TRUE); return control;
            };
            g_hBtnBack = button(L"< Back", 300, 103);
            g_hBtnInstall = button(L"Next >", 420, IDOK);
            g_hBtnCancel = button(L"Cancel", 540, IDCANCEL);
            button(L"&Donate", 28, kDonate);
            SendMessageW(g_hBtnInstall, BM_SETSTYLE, BS_DEFPUSHBUTTON, TRUE);
            scaleControls(windowDpi(hWnd));
            showPage(pageSequence().front()); break;
        }
        case WM_TIMER:
            if (wParam == kOrbitTimer && g_page == Page::Progress && !IsIconic(hWnd))
                InvalidateRect(GetDlgItem(hWnd, kArtwork), nullptr, FALSE);
            break;
        case WM_DRAWITEM:
            if (wParam == kArtwork) {
                drawOrbit(*reinterpret_cast<const DRAWITEMSTRUCT*>(lParam));
                return TRUE;
            }
            return DefWindowProcW(hWnd, msg, wParam, lParam);
        case WM_DPICHANGED: {
            scaleControls(HIWORD(wParam));
            const RECT* rect = reinterpret_cast<const RECT*>(lParam);
            SetWindowPos(hWnd, nullptr, rect->left, rect->top, rect->right - rect->left, rect->bottom - rect->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            break;
        }
        case WM_COMMAND: {
            const int id = LOWORD(wParam);
            if (id == kDonate && HIWORD(wParam) == BN_CLICKED && canDonate()) {
                constexpr auto url = L"https://github.com/9NS-org/9ns#donate";
                if (reinterpret_cast<INT_PTR>(ShellExecuteW(hWnd, L"open", url, nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
                    MessageBoxW(hWnd, url, L"Donate to 9NS — open this link in your browser", MB_ICONINFORMATION);
            }
            else if (id == 110) EnableWindow(g_hBtnInstall, checked(g_hAccept));
            else if (id == 112 && g_page == Page::License) {
                g_custom = checked(g_hCustom);
                showPage(Page::License);
            }
            else if (id == 101 && !g_installing) {
                BROWSEINFOW bi{}; bi.hwndOwner = hWnd; bi.lpszTitle = L"Select a dedicated 9NS installation folder";
                bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
                PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
                if (pidl) {
                    wchar_t path[MAX_PATH] = {};
                    if (SHGetPathFromIDListW(pidl, path)) SetWindowTextW(g_hEditDest, path);
                    CoTaskMemFree(pidl);
                }
            } else if (id == IDOK && !g_installing) nextPage();
            else if (id == 103 && !g_installing) {
                const std::vector<Page> sequence = pageSequence();
                const auto position = std::find(sequence.begin(), sequence.end(), g_page);
                if (position != sequence.end() && position != sequence.begin()) {
                    if (g_page == Page::Destination) g_options = initialOptions;
                    showPage(*(position - 1));
                }
            } else if (id == IDCANCEL && !g_installing) DestroyWindow(hWnd);
            break;
        }
        case kStatusMessage: {
            std::unique_ptr<StatusUpdate> update(reinterpret_cast<StatusUpdate*>(lParam));
            SendMessageW(g_hProgress, PBM_SETPOS, update->progress, 0);
            SetWindowTextW(g_hStatus, update->text.c_str());
            const int length = GetWindowTextLengthW(g_hDetails);
            SendMessageW(g_hDetails, EM_SETSEL, length, length);
            const std::wstring line = update->text + L"\r\n";
            SendMessageW(g_hDetails, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(line.c_str()));
            break;
        }
        case kCompleteMessage: {
            std::unique_ptr<Completion> result(reinterpret_cast<Completion*>(lParam));
            g_installing = false; g_exitCode = result->code;
            std::wstring text = result->text;
            if (result->code == 1) text += L"\r\n\r\nSetup stopped. Some files may already have been updated; "
                                          L"there is no automatic rollback. Resolve the error and rerun setup.";
            text += L"\r\n\r\nSetup log: " + g_logPath;
            SetWindowTextW(g_hFinish, text.c_str());
            showPage(Page::Finish);
            const bool removed = g_options.mode == setup::Mode::Uninstall;
            const bool repaired = g_options.mode == setup::Mode::Repair;
            SetWindowTextW(g_hTitle, result->code == 0
                ? (removed ? L"Removal complete" : repaired ? L"Repair complete" : L"Installation complete")
                : result->code == 4
                    ? (removed ? L"Removed with warnings" : repaired ? L"Repaired with warnings" : L"Installed with warnings")
                    : L"Setup stopped");
            break;
        }
        case WM_CLOSE: if (!g_installing) DestroyWindow(hWnd); break;
        case WM_DESTROY:
            if (g_hFontNormal) DeleteObject(g_hFontNormal);
            if (g_hFontTitle) DeleteObject(g_hFontTitle);
            PostQuitMessage(g_exitCode); break;
        default: return DefWindowProcW(hWnd, msg, wParam, lParam);
    }
    return 0;
}

void consoleOutput(const std::wstring& text) {
    AttachConsole(ATTACH_PARENT_PROCESS);
    HANDLE output = GetStdHandle(STD_ERROR_HANDLE);
    DWORD written = 0, mode = 0;
    if (GetConsoleMode(output, &mode)) WriteConsoleW(output, text.c_str(), static_cast<DWORD>(text.size()), &written, nullptr);
    else { const std::string bytes = narrow(text); WriteFile(output, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr); }
}

}
