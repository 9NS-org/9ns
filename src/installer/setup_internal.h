#pragma once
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
#include <string>
#include <utility>
#include <vector>
#include "core/config/ProtectedDirectory.h"
#include "installer/SetupOptions.h"
#include "version.h"
namespace setup_impl {
constexpr int kWndWidth = 700;
constexpr int kWndHeight = 560;
constexpr UINT kStatusMessage = WM_APP + 1;
constexpr UINT kCompleteMessage = WM_APP + 2;
inline constexpr wchar_t kAppVersion[] = L"" NS9_VERSION;
inline constexpr wchar_t kUninstallKey[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\9NS";

enum class Page { Welcome, License, Mode, Destination, Components, Review, Remove, Progress, Finish };
constexpr int kPageCount = 9;

struct StatusUpdate {
    int progress;
    std::wstring text;
};
struct Completion {
    int code;
    std::wstring text;
};
struct DetectedState {
    bool guiRunning = false;
    bool serviceExists = false;
    bool serviceRunning = false;
    bool driverServiceExists = false;
    bool driverRunning = false;
    bool driverStorePackage = false;
    bool driverBinary = false;
    bool dataDirPresent = false;
    bool watchDogRunning = false;
};

struct AppProcesses {
    std::vector<std::pair<DWORD, HANDLE>> entries;
    ~AppProcesses() { for (const auto& entry : entries) CloseHandle(entry.second); }
};
extern Page g_page;
extern std::vector<HWND> g_pages[kPageCount];
extern setup::Options g_options;
extern std::wstring g_registeredDir;
extern std::wstring g_logPath;
extern HANDLE g_log;
extern bool g_logFailed;
extern UINT g_dpi;
extern bool g_custom;
extern int g_exitCode;
extern DetectedState g_detected;
extern bool g_installing;
extern HWND g_hWnd;
extern HWND g_hEditDest;
extern HWND g_hChkDesktop;
extern HWND g_hChkStartMenu;
extern HWND g_hChkService;
extern HWND g_hChkDriver;
extern HWND g_hChkLaunch;
extern HWND g_hProgress;
extern HWND g_hStatus;
extern HWND g_hBtnInstall;
extern HWND g_hBtnCancel;
extern HWND g_hBtnBack;
extern HWND g_hTitle;
extern HWND g_hSubtitle;
extern HWND g_hAccept;
extern HWND g_hTypical;
extern HWND g_hCustom;
extern HWND g_hReview;
extern HWND g_hDetails;
extern HWND g_hFinish;
extern HWND g_hChkRemoveData;
extern HWND g_hDetected;
extern HFONT g_hFontNormal;
extern HFONT g_hFontTitle;
void logLine(const std::wstring& text);
void report(int progress, const std::wstring& text);
bool openLog(std::wstring& error);
bool createUninstallFiles(const std::wstring& destDir, protected_paths::InstallManifest& manifest,
                          std::wstring& errorOut);
bool registerUninstaller(const std::wstring& destDir);
bool createShortcut(const std::wstring& targetExe, const std::wstring& linkPath,
                    const std::wstring& description, const std::wstring& workingDir);
bool runHidden(const std::wstring& application, const std::wstring& arguments);
std::wstring systemHelperPath(const wchar_t* name);
bool randomHex(std::string& out, size_t byteCount);
bool isReparsePoint(const std::wstring& path);
bool applyProtectedDacl(const std::wstring& path, const wchar_t* sddl);
bool securePayloadPath(const std::wstring& path, bool directory, std::wstring& error);
bool parentChainIsProtected(const std::wstring& destDir, std::wstring& errorOut);
bool writeAllBytes(HANDLE file, const void* data, DWORD size);
bool validateExtractedTree(const std::wstring& root, std::wstring& errorOut);
bool moveTreeInto(const std::wstring& src, const std::wstring& relative, const std::wstring& destDir,
                  std::wstring& errorOut);
bool planStagedTree(const std::wstring& src, const std::wstring& relative, const std::wstring& dest,
                    const protected_paths::InstallManifest& previous,
                    protected_paths::InstallManifest& planned, std::wstring& error);
bool installPayload(const std::wstring& destDir, const protected_paths::InstallManifest& previous,
                    protected_paths::InstallManifest& manifest, std::wstring& errorOut);
int driverServiceState();
bool installDriverPackage(const std::wstring& driverDir, std::wstring& errorOut);
std::wstring registeredLocation();
bool readPreviousManifest(const std::wstring& dest, protected_paths::InstallManifest& manifest,
                          std::wstring& error);
bool stopOwnedService(const wchar_t* name, const std::wstring& expectedExe, bool remove,
                      std::wstring& error);
bool findInstalledProcesses(AppProcesses& found, std::wstring& error);
BOOL CALLBACK requestAppShutdown(HWND window, LPARAM data);
bool runAndWait(const std::wstring& application, const std::wstring& arguments, DWORD timeoutMs,
                DWORD& exitCode, std::wstring& error);
bool removeServiceByName(const wchar_t* name, std::wstring& error);
std::wstring publishedDriverInf();
void detectState(DetectedState& state);
std::wstring detectedSummary(const DetectedState& state);
bool preflight(protected_paths::InstallManifest& previous, std::wstring& error);
bool configureService(const std::wstring& exe, std::wstring& error);
Completion performInstall();
Completion performUninstall();
Completion performRepair();
DWORD WINAPI installThread(LPVOID);
UINT windowDpi(HWND window);
LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
void consoleOutput(const std::wstring& text);
}
