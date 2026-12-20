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
void removeTreeRecursive(const std::wstring& path) {
    WIN32_FIND_DATAW findData{};
    HANDLE find = FindFirstFileW((path + L"\\*").c_str(), &findData);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(findData.cFileName, L".") == 0 || wcscmp(findData.cFileName, L"..") == 0) {
                continue;
            }
            const std::wstring child = path + L"\\" + findData.cFileName;
            if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                removeTreeRecursive(child);
            } else {
                DeleteFileW(child.c_str());
            }
        } while (FindNextFileW(find, &findData));
        FindClose(find);
    }
    RemoveDirectoryW(path.c_str());
}
struct StagedArchive {
    std::wstring directory;
    std::wstring archivePath;
    HANDLE handle = INVALID_HANDLE_VALUE;

    StagedArchive() = default;
    ~StagedArchive() {
        if (handle != INVALID_HANDLE_VALUE) {
            CloseHandle(handle);
        }
        if (!directory.empty()) {
            removeTreeRecursive(directory);
        }
    }
    StagedArchive(const StagedArchive&) = delete;
    StagedArchive& operator=(const StagedArchive&) = delete;
};
bool createStagedArchive(StagedArchive& staged, const void* data, DWORD size, std::wstring& errorOut) {
    wchar_t tempPath[MAX_PATH] = {};
    if (GetTempPathW(MAX_PATH, tempPath) == 0) {
        errorOut = L"The temporary directory could not be resolved.";
        return false;
    }
    const std::wstring tempRoot = std::wstring(tempPath).substr(0, wcslen(tempPath) - 1); 
    if (isReparsePoint(tempRoot)) {
        errorOut = L"The temporary directory is a reparse point: " + tempRoot;
        return false;
    }

    std::string hex;
    if (!randomHex(hex, 16)) {
        errorOut = L"Randomness for the staging directory name is unavailable.";
        return false;
    }
    const std::wstring name = protected_paths::makeStagingName(hex);
    if (!protected_paths::validateStagingName(name).ok) {
        errorOut = L"The staging directory name is invalid.";
        return false;
    }

    staged.directory = tempRoot + L"\\" + name;
    const wchar_t* stagingSddl = L"D:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)";
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(stagingSddl, SDDL_REVISION_1, &descriptor,
                                                              nullptr)) {
        errorOut = L"The staging directory ACL could not be prepared.";
        return false;
    }
    SECURITY_ATTRIBUTES attributes{};
    attributes.nLength = sizeof(attributes);
    attributes.lpSecurityDescriptor = descriptor;
    attributes.bInheritHandle = FALSE;
    const bool created = CreateDirectoryW(staged.directory.c_str(), &attributes) != 0;
    LocalFree(descriptor);
    if (!created) {
        errorOut = L"The private staging directory could not be created: " + staged.directory;
        return false;
    }
    if (isReparsePoint(staged.directory)) {
        errorOut = L"The staging directory is a reparse point: " + staged.directory;
        return false;
    }

    staged.archivePath = staged.directory + L"\\payload.zip";
    staged.handle = CreateFileW(staged.archivePath.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                                CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (staged.handle == INVALID_HANDLE_VALUE) {
        errorOut = L"The staging archive could not be created: " + staged.archivePath;
        return false;
    }
    if (!writeAllBytes(staged.handle, data, size)) {
        errorOut = L"The staging archive could not be written completely.";
        return false;
    }
    if (SetFilePointer(staged.handle, 0, nullptr, FILE_BEGIN) == INVALID_SET_FILE_POINTER) {
        errorOut = L"The staging archive could not be re-read.";
        return false;
    }
    std::vector<BYTE> readBack(size);
    DWORD total = 0;
    while (total < size) {
        DWORD got = 0;
        if (!ReadFile(staged.handle, readBack.data() + total, size - total, &got, nullptr) || got == 0) {
            errorOut = L"The staging archive could not be re-read.";
            return false;
        }
        total += got;
    }
    if (std::memcmp(readBack.data(), data, size) != 0) {
        errorOut = L"The staging archive does not match the embedded payload.";
        return false;
    }
    return true;
}
bool extractWithTar(const std::wstring& archivePath, const std::wstring& destDir, std::wstring& errorOut) {
    const std::wstring tar = systemHelperPath(L"tar.exe");
    if (tar.empty()) {
        errorOut = L"The System32 tar.exe path could not be resolved.";
        return false;
    }
    const std::wstring arguments = L"-xf " + protected_paths::quoteCommandLineArgument(archivePath) + L" -C " +
                                   protected_paths::quoteCommandLineArgument(destDir);
    if (!runHidden(tar, arguments)) {
        errorOut = L"The distribution archive could not be extracted.";
        return false;
    }
    return true;
}
bool validateExtractedTree(const std::wstring& root, std::wstring& errorOut) {
    WIN32_FIND_DATAW findData{};
    HANDLE find = FindFirstFileW((root + L"\\*").c_str(), &findData);
    if (find == INVALID_HANDLE_VALUE) {
        return GetLastError() == ERROR_FILE_NOT_FOUND;
    }
    bool ok = true;
    do {
        if (wcscmp(findData.cFileName, L".") == 0 || wcscmp(findData.cFileName, L"..") == 0) {
            continue;
        }
        const std::wstring child = root + L"\\" + findData.cFileName;
        if (!protected_paths::isContainedPath(root, child)) {
            errorOut = L"An extracted entry escapes the install root: " + child;
            ok = false;
            break;
        }
        if (findData.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) {
            errorOut = L"An extracted entry is a reparse point: " + child;
            ok = false;
            break;
        }
        if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (!validateExtractedTree(child, errorOut)) {
                ok = false;
                break;
            }
        }
    } while (FindNextFileW(find, &findData));
    FindClose(find);
    return ok;
}
bool moveTreeInto(const std::wstring& src, const std::wstring& relative, const std::wstring& destDir,
                  std::wstring& errorOut) {
    const std::wstring dest = relative.empty() ? destDir : destDir + L"\\" + relative;
    if (isReparsePoint(dest)) {
        errorOut = L"An existing destination entry is a reparse point: " + dest;
        return false;
    }
    const DWORD attributes = GetFileAttributesW(src.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        errorOut = L"A staged entry is missing: " + src;
        return false;
    }
    if (attributes & FILE_ATTRIBUTE_DIRECTORY) {
        if (!relative.empty()) {
            if (!CreateDirectoryW(dest.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) {
                errorOut = L"The install directory could not be created: " + dest;
                return false;
            }
            if (!securePayloadPath(dest, true, errorOut)) return false;
        }
        WIN32_FIND_DATAW findData{};
        HANDLE find = FindFirstFileW((src + L"\\*").c_str(), &findData);
        bool ok = true;
        if (find == INVALID_HANDLE_VALUE) {
            ok = GetLastError() == ERROR_FILE_NOT_FOUND;  // empty directory
        } else {
            do {
                if (wcscmp(findData.cFileName, L".") == 0 || wcscmp(findData.cFileName, L"..") == 0) {
                    continue;
                }
                const std::wstring childRelative =
                    relative.empty() ? std::wstring(findData.cFileName) : relative + L"\\" + findData.cFileName;
                if (!moveTreeInto(src + L"\\" + findData.cFileName, childRelative, destDir, errorOut)) {
                    ok = false;
                    break;
                }
            } while (FindNextFileW(find, &findData));
            FindClose(find);
        }
        if (!ok) {
            return false;
        }
        RemoveDirectoryW(src.c_str());
        return true;
    }
    if (setup::preserveExistingFile(relative) && PathFileExistsW(dest.c_str())) {
        DeleteFileW(src.c_str());
        return true;
    }
    if (!MoveFileExW(src.c_str(), dest.c_str(), MOVEFILE_COPY_ALLOWED | MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        errorOut = L"A staged file could not be moved into the install directory: " + dest;
        return false;
    }
    return securePayloadPath(dest, false, errorOut);
}
bool planStagedTree(const std::wstring& src, const std::wstring& relative, const std::wstring& dest,
                    const protected_paths::InstallManifest& previous,
                    protected_paths::InstallManifest& planned, std::wstring& error) {
    const DWORD attributes = GetFileAttributesW(src.c_str());
    const auto entry = protected_paths::validateManifestEntry(relative);
    if (!entry.ok || attributes == INVALID_FILE_ATTRIBUTES) {
        error = L"Invalid staged package entry: " + relative;
        return false;
    }
    if (_wcsicmp(relative.c_str(), L"install-manifest.txt") == 0 ||
        _wcsicmp(relative.c_str(), L"uninstall.bat") == 0 ||
        _wcsicmp(relative.c_str(), L"uninstall.exe") == 0) {
        error = L"The package contains a reserved setup file: " + relative;
        return false;
    }
    const DWORD existing = GetFileAttributesW((dest + L"\\" + relative).c_str());
    if (existing != INVALID_FILE_ATTRIBUTES &&
        ((existing & FILE_ATTRIBUTE_REPARSE_POINT) ||
         bool(existing & FILE_ATTRIBUTE_DIRECTORY) != bool(attributes & FILE_ATTRIBUTE_DIRECTORY))) {
        error = L"The package conflicts with an existing destination entry: " + relative;
        return false;
    }
    if (attributes & FILE_ATTRIBUTE_DIRECTORY) {
        planned.directories.push_back(relative);
        WIN32_FIND_DATAW data{};
        HANDLE find = FindFirstFileW((src + L"\\*").c_str(), &data);
        if (find == INVALID_HANDLE_VALUE) {
            if (GetLastError() == ERROR_FILE_NOT_FOUND) return true;
            error = L"Cannot enumerate the staged directory: " + relative;
            return false;
        }
        bool ok = true;
        do {
            if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0) continue;
            if (!planStagedTree(src + L"\\" + data.cFileName, relative + L"\\" + data.cFileName,
                                dest, previous, planned, error)) { ok = false; break; }
        } while (FindNextFileW(find, &data));
        const DWORD code = GetLastError();
        FindClose(find);
        if (ok && code != ERROR_NO_MORE_FILES) { error = L"Staged directory enumeration failed: " + relative; return false; }
        return ok;
    }
    if (setup::preserveExistingFile(relative)) return true;
    const bool owned = std::any_of(previous.files.begin(), previous.files.end(), [&](const std::wstring& name) {
        return protected_paths::normalizePath(name) == protected_paths::normalizePath(relative);
    });
    if (existing != INVALID_FILE_ATTRIBUTES && !owned) {
        error = L"A new package file would overwrite an unowned file: " + dest + L"\\" + relative +
                L". Move or rename it before retrying setup.";
        return false;
    }
    planned.files.push_back(relative);
    return true;
}
bool installPayload(const std::wstring& destDir, const protected_paths::InstallManifest& previous,
                    protected_paths::InstallManifest& manifest, std::wstring& errorOut) {
    HRSRC resource = FindResourceW(nullptr, MAKEINTRESOURCEW(100), RT_RCDATA);
    HGLOBAL data = resource ? LoadResource(nullptr, resource) : nullptr;
    const DWORD size = data ? SizeofResource(nullptr, resource) : 0;
    const void* bytes = data ? LockResource(data) : nullptr;
    if (!bytes || !size) { errorOut = L"The embedded distribution archive is missing or empty."; return false; }
    StagedArchive staged;
    if (!createStagedArchive(staged, bytes, size, errorOut)) return false;
    const std::wstring extractDir = staged.directory + L"\\extracted";
    if (!CreateDirectoryW(extractDir.c_str(), nullptr)) { errorOut = L"Cannot create the staging extraction directory."; return false; }
    if (!extractWithTar(staged.archivePath, extractDir, errorOut) || !validateExtractedTree(extractDir, errorOut)) return false;
    const std::wstring root = extractDir + L"\\9ns-windows-x64";
    if (!PathIsDirectoryW(root.c_str()) || !PathFileExistsW((root + L"\\9ns.exe").c_str())) {
        errorOut = L"The archive does not contain the expected 9ns-windows-x64 package and executable.";
        return false;
    }
    WIN32_FIND_DATAW dataEntry{};
    HANDLE find = FindFirstFileW((extractDir + L"\\*").c_str(), &dataEntry);
    if (find == INVALID_HANDLE_VALUE) { errorOut = L"Cannot enumerate the extracted package."; return false; }
    bool layout = true;
    do {
        if (wcscmp(dataEntry.cFileName, L".") != 0 && wcscmp(dataEntry.cFileName, L"..") != 0 &&
            _wcsicmp(dataEntry.cFileName, L"9ns-windows-x64") != 0) layout = false;
    } while (FindNextFileW(find, &dataEntry));
    const DWORD layoutCode = GetLastError();
    FindClose(find);
    if (!layout || layoutCode != ERROR_NO_MORE_FILES) { errorOut = L"Unexpected entries outside the package folder."; return false; }
    std::vector<std::wstring> entries;
    find = FindFirstFileW((root + L"\\*").c_str(), &dataEntry);
    if (find == INVALID_HANDLE_VALUE) { errorOut = L"Cannot enumerate the package contents."; return false; }
    do {
        if (wcscmp(dataEntry.cFileName, L".") != 0 && wcscmp(dataEntry.cFileName, L"..") != 0) entries.emplace_back(dataEntry.cFileName);
    } while (FindNextFileW(find, &dataEntry));
    const DWORD entryCode = GetLastError();
    FindClose(find);
    if (entryCode != ERROR_NO_MORE_FILES) { errorOut = L"Package enumeration failed."; return false; }
    for (const auto& entry : entries)
        if (!planStagedTree(root + L"\\" + entry, entry, destDir, previous, manifest, errorOut)) return false;
    setup::mergePreviousManifest(previous, manifest);
    if (!createUninstallFiles(destDir, manifest, errorOut)) return false;
    for (const auto& entry : entries)
        if (!moveTreeInto(root + L"\\" + entry, entry, destDir, errorOut)) return false;
    return true;
}
}
