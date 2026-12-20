#pragma once
#include <string>
#include <utility>
#include <vector>
namespace protected_paths {
struct PolicyResult {
    bool ok = true;
    std::string error;
};

inline PolicyResult policyPass() {
    return {};
}

inline PolicyResult policyFail(std::string message) {
    return {false, std::move(message)};
}
struct InstallManifest {
    std::vector<std::wstring> files;
    std::vector<std::wstring> directories;
};
struct DeletionPlan {
    std::vector<std::wstring> files;
    std::vector<std::wstring> directories;
};
bool isLocalAbsolutePath(const std::wstring& path);
bool isDriveRoot(const std::wstring& path);
bool isReservedDeviceName(const std::wstring& name);
PolicyResult validateSegment(const std::wstring& name);
std::wstring normalizePath(const std::wstring& path);
std::vector<std::wstring> splitSegments(const std::wstring& path);
PolicyResult validateLocalPath(const std::wstring& path);
PolicyResult validateInstallDestination(const std::wstring& path);
PolicyResult validateRuntimeDataPath(const std::wstring& path, const std::wstring& trustedRoot);
bool isContainedPath(const std::wstring& root, const std::wstring& candidate);
PolicyResult validateManifestEntry(const std::wstring& relative);
size_t segmentCount(const std::wstring& relative);
void sortDirectoriesDeepestFirst(std::vector<std::wstring>& directories);
PolicyResult planManifestDeletions(const InstallManifest& manifest, const std::wstring& root,
                                   DeletionPlan& out);

PolicyResult planTeardown(const InstallManifest& manifest, const std::wstring& root, DeletionPlan& out);

bool isKnownRuntimeFile(const std::wstring& name);

PolicyResult planDataPurge(const std::wstring& root, const std::wstring& programData,
                           const std::vector<std::wstring>& enumeratedFiles, DeletionPlan& out);
std::string buildManifestFileContent(const InstallManifest& manifest);
std::wstring buildUninstallScript(const InstallManifest& manifest);
std::wstring makeStagingName(const std::string& randomHex);
PolicyResult validateStagingName(const std::wstring& name);
std::wstring quoteCommandLineArgument(const std::wstring& argument);
std::wstring buildUninstallString(const std::wstring& cmdExePath, const std::wstring& uninstallScriptPath);
std::wstring buildNativeUninstallString(const std::wstring& executable, bool quiet = false);
std::wstring buildNativeRepairString(const std::wstring& executable);
bool isSafeNetshValue(const std::wstring& value);
bool isSafeAddressToken(const std::wstring& token);
}  
namespace protected_runtime {
constexpr wchar_t kConfigFileName[] = L"config.json";
constexpr wchar_t kBackupFileName[] = L"system-dns-backup.json";
constexpr wchar_t kServiceLogFileName[] = L"service.log";
constexpr wchar_t kProtectedDirSddl[] = L"D:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)(A;OICI;FR;;;BU)";
bool ensureDataDirectory(std::wstring& out, std::string& error);
}
