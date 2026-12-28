#include "core/config/ProtectedDirectory.h"

#include <algorithm>
#include <cwctype>

namespace protected_paths {

namespace {


std::string narrowForError(const std::wstring& text) {
    std::string out;
    out.reserve(text.size());
    for (const wchar_t ch : text) {
        out.push_back(ch < 0x80 ? static_cast<char>(ch) : '?');
    }
    return out;
}

}  // namespace

bool isLocalAbsolutePath(const std::wstring& path) {
    return path.size() >= 3 && ((path[0] >= L'A' && path[0] <= L'Z') || (path[0] >= L'a' && path[0] <= L'z')) &&
           path[1] == L':' && (path[2] == L'\\' || path[2] == L'/');
}

bool isDriveRoot(const std::wstring& path) {
    return isLocalAbsolutePath(path) && path.size() == 3;
}

bool isReservedDeviceName(const std::wstring& name) {
    std::wstring base;
    for (const wchar_t ch : name) {
        if (ch == L'.') {
            break;
        }
        base.push_back(static_cast<wchar_t>(towupper(ch)));
    }
    if (base == L"CON" || base == L"PRN" || base == L"AUX" || base == L"NUL" || base == L"CONIN$" ||
        base == L"CONOUT$") {
        return true;
    }
    if (base.size() == 4 && (base.compare(0, 3, L"COM") == 0 || base.compare(0, 3, L"LPT") == 0) &&
        base[3] >= L'1' && base[3] <= L'9') {
        return true;
    }
    return false;
}

PolicyResult validateSegment(const std::wstring& name) {
    if (name.empty()) {
        return policyFail("path segment is empty");
    }
    if (name == L"." || name == L"..") {
        return policyFail("traversal path segment '" + narrowForError(name) + "'");
    }
    for (const wchar_t ch : name) {
        if (ch < 0x20 || ch == L'<' || ch == L'>' || ch == L':' || ch == L'"' || ch == L'/' || ch == L'\\' ||
            ch == L'|' || ch == L'?' || ch == L'*') {
            return policyFail("illegal character in path segment '" + narrowForError(name) + "'");
        }
    }
    const wchar_t last = name.back();
    if (last == L'.' || last == L' ') {
        return policyFail("path segment ends with a dot or space: '" + narrowForError(name) + "'");
    }
    if (isReservedDeviceName(name)) {
        return policyFail("reserved device name in path segment '" + narrowForError(name) + "'");
    }
    return policyPass();
}

std::wstring normalizePath(const std::wstring& path) {
    std::wstring out;
    out.reserve(path.size());
    for (const wchar_t ch : path) {
        out.push_back(ch == L'/' ? L'\\' : static_cast<wchar_t>(towlower(ch)));
    }
    const size_t rootLength = isLocalAbsolutePath(out) ? 3 : 0;
    std::wstring resolved = out.substr(0, rootLength);
    std::vector<std::wstring> stack;
    size_t i = rootLength;
    while (i < out.size()) {
        size_t next = out.find(L'\\', i);
        if (next == std::wstring::npos) {
            next = out.size();
        }
        const std::wstring segment = out.substr(i, next - i);
        i = next + 1;
        if (segment.empty() || segment == L".") {
            continue;
        }
        if (segment == L"..") {
            if (!stack.empty()) {
                stack.pop_back();
            }
            continue;
        }
        stack.push_back(segment);
    }
    for (const std::wstring& segment : stack) {
        if (!resolved.empty() && resolved.back() != L'\\') {
            resolved += L'\\';
        }
        resolved += segment;
    }
    return resolved;
}

std::vector<std::wstring> splitSegments(const std::wstring& path) {
    std::vector<std::wstring> segments;
    const size_t start = isLocalAbsolutePath(path) ? 3 : 0;
    std::wstring current;
    for (size_t i = start; i < path.size(); ++i) {
        if (path[i] == L'\\' || path[i] == L'/') {
            segments.push_back(current);
            current.clear();
        } else {
            current.push_back(path[i]);
        }
    }
    segments.push_back(current);
    return segments;
}

PolicyResult validateLocalPath(const std::wstring& path) {
    if (!isLocalAbsolutePath(path)) {
        return policyFail("path is not an absolute local path: '" + narrowForError(path) + "'");
    }
    for (const std::wstring& segment : splitSegments(path)) {
        const PolicyResult result = validateSegment(segment);
        if (!result.ok) {
            return result;
        }
    }
    return policyPass();
}

PolicyResult validateInstallDestination(const std::wstring& path) {
    const PolicyResult shape = validateLocalPath(path);
    if (!shape.ok) {
        return shape;
    }
    const std::vector<std::wstring> segments = splitSegments(path);
    if (segments.size() < 2) {
        return policyFail("install destination must be at least two levels below the drive root: '" +
                          narrowForError(path) + "'");
    }
    const std::wstring normalized = normalizePath(path);
    const std::wstring withoutDrive = normalized.substr(2);  // strip "c:"
    for (const wchar_t* shared : {L"\\users", L"\\users\\public", L"\\programdata", L"\\windows",
                                  L"\\program files", L"\\program files (x86)", L"\\temp"}) {
        if (withoutDrive == shared) {
            return policyFail("install destination is a shared or system root: '" + narrowForError(path) + "'");
        }
    }
    return policyPass();
}

PolicyResult validateRuntimeDataPath(const std::wstring& path, const std::wstring& trustedRoot) {
    const PolicyResult shape = validateLocalPath(path);
    if (!shape.ok) {
        return shape;
    }
    if (!isLocalAbsolutePath(trustedRoot)) {
        return policyFail("trusted root is not an absolute local path: '" + narrowForError(trustedRoot) + "'");
    }
    const std::wstring normalizedPath = normalizePath(path);
    const std::wstring prefix = normalizePath(trustedRoot);
    if (normalizedPath.size() <= prefix.size() + 1 || normalizedPath.compare(0, prefix.size(), prefix) != 0 ||
        normalizedPath[prefix.size()] != L'\\') {
        return policyFail("runtime data folder '" + narrowForError(path) + "' is not directly inside '" +
                          narrowForError(trustedRoot) + "'");
    }
    if (normalizedPath.find(L'\\', prefix.size() + 1) != std::wstring::npos) {
        return policyFail("runtime data folder must be exactly one level below the trusted root: '" +
                          narrowForError(path) + "'");
    }
    return policyPass();
}

bool isContainedPath(const std::wstring& root, const std::wstring& candidate) {
    const std::wstring normalizedRoot = normalizePath(root);
    const std::wstring normalizedCandidate = normalizePath(candidate);
    if (normalizedCandidate == normalizedRoot) {
        return true;
    }
    return normalizedCandidate.size() > normalizedRoot.size() + 1 &&
           normalizedCandidate.compare(0, normalizedRoot.size(), normalizedRoot) == 0 &&
           normalizedCandidate[normalizedRoot.size()] == L'\\';
}

PolicyResult validateManifestEntry(const std::wstring& relative) {
    if (relative.empty()) {
        return policyFail("manifest entry is empty");
    }
    if (isLocalAbsolutePath(relative) || relative[0] == L'\\' || relative[0] == L'/') {
        return policyFail("manifest entry must be a relative path: '" + narrowForError(relative) + "'");
    }
    for (const wchar_t ch : relative) {
        if (ch >= 0x80 || ch == L'%' || ch == L'!') {
            return policyFail("manifest entry has a character unsafe in a batch file: '" + narrowForError(relative) +
                              "'");
        }
    }
    for (const std::wstring& segment : splitSegments(relative)) {
        const PolicyResult result = validateSegment(segment);
        if (!result.ok) {
            return result;
        }
    }
    return policyPass();
}

size_t segmentCount(const std::wstring& relative) {
    size_t count = 1;
    for (const wchar_t ch : relative) {
        if (ch == L'\\' || ch == L'/') {
            ++count;
        }
    }
    return count;
}

void sortDirectoriesDeepestFirst(std::vector<std::wstring>& directories) {
    std::sort(directories.begin(), directories.end(), [](const std::wstring& a, const std::wstring& b) {
        const size_t depthA = segmentCount(a);
        const size_t depthB = segmentCount(b);
        if (depthA != depthB) {
            return depthA > depthB;
        }
        return a < b;
    });
}

PolicyResult planManifestDeletions(const InstallManifest& manifest, const std::wstring& root,
                                   DeletionPlan& out) {
    out = {};
    if (!isLocalAbsolutePath(root) || isDriveRoot(root)) {
        return policyFail("manifest deletion root is not a usable absolute local path: '" + narrowForError(root) +
                          "'");
    }
    const std::wstring normalizedRoot = normalizePath(root);
    for (const std::wstring& entry : manifest.files) {
        const PolicyResult result = validateManifestEntry(entry);
        if (!result.ok) {
            out = {};
            return result;
        }
        const std::wstring absolute = normalizedRoot + L"\\" + normalizePath(entry);
        if (!isContainedPath(normalizedRoot, absolute)) {
            out = {};
            return policyFail("manifest file escapes the install root: '" + narrowForError(entry) + "'");
        }
        out.files.push_back(absolute);
    }
    for (const std::wstring& entry : manifest.directories) {
        const PolicyResult result = validateManifestEntry(entry);
        if (!result.ok) {
            out = {};
            return result;
        }
        const std::wstring absolute = normalizedRoot + L"\\" + normalizePath(entry);
        if (!isContainedPath(normalizedRoot, absolute)) {
            out = {};
            return policyFail("manifest directory escapes the install root: '" + narrowForError(entry) + "'");
        }
        out.directories.push_back(absolute);
    }
    sortDirectoriesDeepestFirst(out.directories);
    return policyPass();
}

PolicyResult planTeardown(const InstallManifest& manifest, const std::wstring& root, DeletionPlan& out) {
    out = {};
    const auto check = validateInstallDestination(root);
    if (!check.ok) return check;
    DeletionPlan planned;
    const auto result = planManifestDeletions(manifest, root, planned);
    if (!result.ok) return result;
    std::vector<std::wstring> seen;
    for (const auto* entries : {&planned.files, &planned.directories}) {
        for (const auto& entry : *entries) {
            if (std::find(seen.begin(), seen.end(), entry) != seen.end())
                return policyFail("duplicate teardown entry: '" + narrowForError(entry) + "'");
            seen.push_back(entry);
        }
    }
    for (const auto& file : planned.files) {
        for (const auto& entry : seen) {
            if (entry != file && isContainedPath(file, entry))
                return policyFail("file used as a manifest directory: '" + narrowForError(file) + "'");
        }
    }
    const auto config = normalizePath(root) + L"\\config.json";
    const auto base = normalizePath(root) + L"\\";
    std::erase_if(planned.files, [&](const std::wstring& file) {
        return file == config || file == base + L"install-manifest.txt" || file == base + L"uninstall.exe";
    });
    planned.directories.erase(std::remove(planned.directories.begin(), planned.directories.end(), config), planned.directories.end());
    out = std::move(planned);
    return policyPass();
}

bool isKnownRuntimeFile(const std::wstring& name) {
    if (!validateSegment(name).ok) return false;
    const auto normalized = normalizePath(name);
    for (const auto* file : {L"config.json", L"config.json.tmp", L"system-dns-backup.json",
                             L"system-dns-backup.json.tmp", L"9ns.log", L"service.log"})
        if (normalized == file) return true;
    for (const auto* base : {L"9ns.log.", L"service.log."}) {
        const std::wstring prefix(base);
        if (normalized.compare(0, prefix.size(), prefix) != 0) continue;
        const auto suffix = normalized.substr(prefix.size());
        if (!suffix.empty() && suffix.size() <= 9 && suffix[0] >= L'1' && suffix[0] <= L'9' &&
            std::all_of(suffix.begin(), suffix.end(), [](wchar_t ch) { return ch >= L'0' && ch <= L'9'; })) return true;
    }
    return false;
}

PolicyResult planDataPurge(const std::wstring& root, const std::wstring& programData,
                           const std::vector<std::wstring>& enumeratedFiles, DeletionPlan& out) {
    out = {};
    const auto check = validateRuntimeDataPath(root, programData);
    if (!check.ok) return check;
    if (normalizePath(root) != normalizePath(programData) + L"\\9ns")
        return policyFail("purge root is not the 9NS data directory");
    for (const auto& file : enumeratedFiles) {
        if (!validateSegment(file).ok) { out = {}; return policyFail("unsafe enumerated runtime filename"); }
        if (isKnownRuntimeFile(file)) out.files.push_back(normalizePath(root) + L"\\" + file);
    }
    return policyPass();
}

std::string buildManifestFileContent(const InstallManifest& manifest) {
    std::string text =
        "# 9NS installation manifest.\r\n"
        "# Uninstall removes only the entries listed here; unknown files are preserved.\r\n"
        "[files]\r\n";
    for (const std::wstring& entry : manifest.files) {
        text += narrowForError(entry);
        text += "\r\n";
    }
    text += "[directories]\r\n";
    for (const std::wstring& entry : manifest.directories) {
        text += narrowForError(entry);
        text += "\r\n";
    }
    return text;
}

std::wstring buildUninstallScript(const InstallManifest& manifest) {
    std::vector<std::wstring> directories;
    for (const std::wstring& entry : manifest.files) {
        if (!validateManifestEntry(entry).ok) {
            return {};
        }
    }
    for (const std::wstring& entry : manifest.directories) {
        if (!validateManifestEntry(entry).ok) {
            return {};
        }
        directories.push_back(entry);
    }
    sortDirectoriesDeepestFirst(directories);

    std::wstring script =
        L"@echo off\r\n"
        L"setlocal\r\n"
        L"echo Uninstalling 9NS...\r\n"
        L"\"%~dp09ns.exe\" --uninstall-service >nul 2>&1\r\n"
        L"%SystemRoot%\\System32\\sc.exe stop NineNsFlt >nul 2>&1\r\n"
        L"%SystemRoot%\\System32\\sc.exe delete NineNsFlt >nul 2>&1\r\n"
        L"del /f /q \"%SystemRoot%\\System32\\drivers\\NineNsFlt.sys\" >nul 2>&1\r\n"
        L"reg delete \"HKLM\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\9NS\" /f >nul 2>&1\r\n"
        L"del /f /q \"%PUBLIC%\\Desktop\\9NS.lnk\" >nul 2>&1\r\n"
        L"del /f /q \"%PROGRAMDATA%\\Microsoft\\Windows\\Start Menu\\Programs\\9NS.lnk\" >nul 2>&1\r\n"
        L"echo Removing installed files...\r\n";
    for (const std::wstring& entry : manifest.files) {
        script += L"del /f /q \"%~dp0" + entry + L"\" >nul 2>&1\r\n";
    }
    for (const std::wstring& entry : directories) {
        script += L"rd \"%~dp0" + entry + L"\" >nul 2>&1\r\n";
    }
    script +=
        L"echo 9NS shortcuts and registry entries removed.\r\n"
        L"start /b \"\" \"%SystemRoot%\\System32\\cmd.exe\" /c ping -n 3 127.0.0.1 ^>nul ^& del /f /q "
        L"\"%~dp0uninstall.bat\" ^& rd \"%~dp0\" 2^>nul\r\n";
    return script;
}

std::wstring makeStagingName(const std::string& randomHex) {
    return L"9ns-staging-" + std::wstring(randomHex.begin(), randomHex.end());
}

PolicyResult validateStagingName(const std::wstring& name) {
    const std::wstring prefix = L"9ns-staging-";
    if (name.size() != prefix.size() + 32) {
        return policyFail("staging name has the wrong length: '" + narrowForError(name) + "'");
    }
    if (name.compare(0, prefix.size(), prefix) != 0) {
        return policyFail("staging name has the wrong prefix: '" + narrowForError(name) + "'");
    }
    for (size_t i = prefix.size(); i < name.size(); ++i) {
        const wchar_t ch = name[i];
        const bool hex = (ch >= L'0' && ch <= L'9') || (ch >= L'a' && ch <= L'f') || (ch >= L'A' && ch <= L'F');
        if (!hex) {
            return policyFail("staging name is not hex: '" + narrowForError(name) + "'");
        }
    }
    return policyPass();
}

std::wstring quoteCommandLineArgument(const std::wstring& argument) {
    if (argument.empty()) {
        return L"\"\"";
    }
    bool needsQuotes = false;
    for (const wchar_t ch : argument) {
        if (ch == L' ' || ch == L'\t' || ch == L'\n' || ch == L'\v' || ch == L'"') {
            needsQuotes = true;
            break;
        }
    }
    if (!needsQuotes) {
        return argument;
    }
    std::wstring result;
    result += L'"';
    size_t i = 0;
    while (i < argument.size()) {
        size_t slashes = 0;
        while (i < argument.size() && argument[i] == L'\\') {
            ++slashes;
            ++i;
        }
        if (i == argument.size()) {
            result.append(slashes * 2, L'\\');
        } else if (argument[i] == L'"') {
            result.append(slashes * 2 + 1, L'\\');
            result += L'"';
            ++i;
        } else {
            result.append(slashes, L'\\');
            result += argument[i];
            ++i;
        }
    }
    result += L'"';
    return result;
}

std::wstring buildUninstallString(const std::wstring& cmdExePath, const std::wstring& uninstallScriptPath) {
    return quoteCommandLineArgument(cmdExePath) + L" /c \"\"" + uninstallScriptPath + L"\"\"";
}

std::wstring buildNativeUninstallString(const std::wstring& executable, bool quiet) {
    if (!validateLocalPath(executable).ok) return {};
    return L"\"" + executable + L"\" /uninstall" + (quiet ? L" /silent /keepdata=yes" : L"");
}

std::wstring buildNativeRepairString(const std::wstring& executable) {
    if (!validateLocalPath(executable).ok) return {};
    return L"\"" + executable + L"\" /repair";
}

bool isSafeNetshValue(const std::wstring& value) {
    if (value.empty() || value.size() > 256) {
        return false;
    }
    for (const wchar_t ch : value) {
        if (ch < 0x20 || ch == L'"') {
            return false;
        }
    }
    return true;
}

bool isSafeAddressToken(const std::wstring& token) {
    if (token.empty() || token.size() > 46) {
        return false;
    }
    for (const wchar_t ch : token) {
        const bool hex = (ch >= L'0' && ch <= L'9') || (ch >= L'a' && ch <= L'f') || (ch >= L'A' && ch <= L'F');
        if (!hex && ch != L'.' && ch != L':') {
            return false;
        }
    }
    return true;
}

}
