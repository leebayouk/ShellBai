#include "updater.hpp"
#include "app_common.hpp"

#include <winhttp.h>
#include <bcrypt.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace {

std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return L"";
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

std::vector<int> ParseSemver(const std::wstring& ver) {
    std::vector<int> parts;
    std::wstring clean = ver;
    if (!clean.empty() && (clean[0] == L'v' || clean[0] == L'V')) clean.erase(clean.begin());
    size_t start = 0;
    while (start < clean.size()) {
        size_t dot = clean.find(L'.', start);
        std::wstring seg = (dot == std::wstring::npos) ? clean.substr(start) : clean.substr(start, dot - start);
        int val = 0;
        for (wchar_t c : seg) {
            if (c >= L'0' && c <= L'9') val = val * 10 + (c - L'0');
            else break;
        }
        parts.push_back(val);
        if (dot == std::wstring::npos) break;
        start = dot + 1;
    }
    while (parts.size() < 3) parts.push_back(0);
    return parts;
}

bool IsNewerVersion(const std::wstring& candidate, const std::wstring& current) {
    auto a = ParseSemver(candidate);
    auto b = ParseSemver(current);
    size_t n = std::max(a.size(), b.size());
    a.resize(n, 0);
    b.resize(n, 0);
    for (size_t i = 0; i < n; ++i) {
        if (a[i] != b[i]) return a[i] > b[i];
    }
    return false;
}

bool HttpGetToBuffer(const std::wstring& url, std::string& outBody, DWORD& outStatus,
                     const std::function<void(size_t, size_t)>& onProgress = nullptr) {
    outBody.clear();
    outStatus = 0;

    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t hostBuf[256]{};
    wchar_t pathBuf[2048]{};
    uc.lpszHostName = hostBuf;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = pathBuf;
    uc.dwUrlPathLength = 2048;

    if (!WinHttpCrackUrl(url.c_str(), static_cast<DWORD>(url.size()), 0, &uc)) return false;

    HINTERNET hSession = WinHttpOpen(L"ShellBai-Updater/1.0.17", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return false;

    DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hSession, WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));
    WinHttpSetTimeouts(hSession, 8000, 8000, 15000, 30000);

    HINTERNET hConnect = WinHttpConnect(hSession, hostBuf, uc.nPort, 0);
    if (!hConnect) { WinHttpCloseHandle(hSession); return false; }

    DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", pathBuf, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest) { WinHttpCloseHandle(hConnect); WinHttpCloseHandle(hSession); return false; }

    WinHttpAddRequestHeaders(hRequest, L"Accept: application/vnd.github+json\r\n", static_cast<DWORD>(-1), WINHTTP_ADDREQ_FLAG_ADD);

    bool ok = false;
    if (WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(hRequest, nullptr)) {
        DWORD statusSize = sizeof(outStatus);
        WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &outStatus, &statusSize, WINHTTP_NO_HEADER_INDEX);
        if (outStatus >= 200 && outStatus < 300) {
            size_t totalBytes = 0;
            wchar_t clBuf[64]{};
            DWORD clSz = sizeof(clBuf);
            if (WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX, clBuf, &clSz, WINHTTP_NO_HEADER_INDEX)) {
                totalBytes = static_cast<size_t>(_wcstoui64(clBuf, nullptr, 10));
                if (totalBytes > 0 && totalBytes <= 64 * 1024 * 1024) outBody.reserve(totalBytes);
            }
            DWORD avail = 0;
            while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
                std::vector<char> chunk(avail);
                DWORD readBytes = 0;
                if (!WinHttpReadData(hRequest, chunk.data(), avail, &readBytes) || readBytes == 0) break;
                outBody.append(chunk.data(), readBytes);
                if (onProgress) onProgress(outBody.size(), totalBytes);
                if (outBody.size() > 64 * 1024 * 1024) break;
            }
            ok = true;
        }
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return ok;
}

std::string ExtractJsonStringField(const std::string& json, const std::string& key, size_t startPos = 0, size_t* outEndPos = nullptr) {
    std::string needle = "\"" + key + "\"";
    size_t pos = json.find(needle, startPos);
    if (pos == std::string::npos) return "";
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) return "";
    pos = json.find('"', pos + 1);
    if (pos == std::string::npos) return "";
    size_t end = pos + 1;
    while (end < json.size()) {
        if (json[end] == '"' && json[end - 1] != '\\') break;
        ++end;
    }
    if (end >= json.size()) return "";
    if (outEndPos) *outEndPos = end + 1;
    return json.substr(pos + 1, end - pos - 1);
}

bool ComputeSha256Hex(const std::string& bytes, std::string& outHex) {
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_HASH_HANDLE hHash = nullptr;
    if (BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return false;

    DWORD hashLen = 0, cbData = 0;
    bool ok = false;
    if (BCryptGetProperty(hAlg, BCRYPT_HASH_LENGTH, reinterpret_cast<PUCHAR>(&hashLen), sizeof(hashLen), &cbData, 0) == 0 && hashLen == 32) {
        if (BCryptCreateHash(hAlg, &hHash, nullptr, 0, nullptr, 0, 0) == 0) {
            if (BCryptHashData(hHash, reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())), static_cast<ULONG>(bytes.size()), 0) == 0) {
                std::vector<BYTE> digest(hashLen);
                if (BCryptFinishHash(hHash, digest.data(), hashLen, 0) == 0) {
                    outHex.clear();
                    outHex.reserve(64);
                    char buf[4]{};
                    for (BYTE b : digest) { snprintf(buf, sizeof(buf), "%02x", b); outHex += buf; }
                    ok = true;
                }
            }
            BCryptDestroyHash(hHash);
        }
    }
    BCryptCloseAlgorithmProvider(hAlg, 0);
    return ok;
}

UpdateCheckResult PerformUpdateCheckSync() {
    UpdateCheckResult res;
    std::wstring apiUrl = L"https://api.github.com/repos/" SHELLBAI_GITHUB_OWNER_W L"/" SHELLBAI_GITHUB_REPO_W L"/releases/latest";

    std::string body;
    DWORD status = 0;
    if (!HttpGetToBuffer(apiUrl, body, status)) {
        res.errorMessage = (status == 404) ? L"No published GitHub release found yet." : L"Could not reach GitHub Releases API.";
        return res;
    }

    std::string tag = ExtractJsonStringField(body, "tag_name");
    if (tag.empty()) { res.errorMessage = L"Invalid release response from GitHub."; return res; }

    res.latestTag = Utf8ToWide(tag);
    res.latestVersion = res.latestTag;
    if (!res.latestVersion.empty() && (res.latestVersion[0] == L'v' || res.latestVersion[0] == L'V')) res.latestVersion.erase(res.latestVersion.begin());

    size_t cursor = 0;
    while (true) {
        size_t nextPos = 0;
        std::string url = ExtractJsonStringField(body, "browser_download_url", cursor, &nextPos);
        if (url.empty() || nextPos <= cursor) break;
        cursor = nextPos;
        if (url.size() >= 12 && url.compare(url.size() - 12, 12, "ShellBai.exe") == 0) res.exeDownloadUrl = Utf8ToWide(url);
        else if (url.size() >= 19 && url.compare(url.size() - 19, 19, "ShellBai.exe.sha256") == 0) res.shaDownloadUrl = Utf8ToWide(url);
    }

    res.success = true;
    res.updateAvailable = IsNewerVersion(res.latestVersion, SHELLBAI_VERSION_W) && !res.exeDownloadUrl.empty();
    return res;
}

} // namespace

void StartAsyncUpdateCheck(HWND notifyHwnd) {
    std::thread([notifyHwnd]() {
        auto* result = new UpdateCheckResult(PerformUpdateCheckSync());
        if (IsWindow(notifyHwnd)) {
            if (!PostMessageW(notifyHwnd, WM_SHELLBAI_UPDATE_RESULT, 0, reinterpret_cast<LPARAM>(result))) delete result;
        } else {
            delete result;
        }
    }).detach();
}

bool PerformUpdateInstallSync(HWND notifyHwnd, const UpdateCheckResult& info, bool relaunchShellMode, bool relaunchHub, std::wstring& outError) {
    auto report = [&](int pct, const wchar_t* stage) {
        if (notifyHwnd && IsWindow(notifyHwnd)) {
            auto* txt = new std::wstring(stage);
            if (!PostMessageW(notifyHwnd, WM_SHELLBAI_UPDATE_PROGRESS, static_cast<WPARAM>(pct), reinterpret_cast<LPARAM>(txt))) delete txt;
        }
    };

    if (info.exeDownloadUrl.empty()) { outError = L"Release does not contain a direct ShellBai.exe download URL."; return false; }
    report(5, L"Downloading ShellBai update...");

    std::string exeBytes;
    DWORD status = 0;
    int lastPct = 5;
    auto onProg = [&](size_t got, size_t total) {
        int pct = (total > 0) ? (5 + static_cast<int>((got * 80ULL) / total)) : std::min<int>(80, 5 + static_cast<int>(got / 8192));
        pct = std::clamp<int>(pct, 5, 85);
        if (pct >= lastPct + 2 || pct == 85) {
            lastPct = pct;
            std::wstring msg = L"Downloading update... " + std::to_wstring(pct) + L"%";
            report(pct, msg.c_str());
        }
    };
    if (!HttpGetToBuffer(info.exeDownloadUrl, exeBytes, status, onProg) || exeBytes.size() < 4096) {
        outError = L"Failed to download new ShellBai.exe from GitHub.";
        return false;
    }

    report(88, L"Verifying SHA-256 integrity...");
    if (!info.shaDownloadUrl.empty()) {
        std::string shaText; DWORD shaStatus = 0;
        if (HttpGetToBuffer(info.shaDownloadUrl, shaText, shaStatus) && shaText.size() >= 64) {
            std::string expected;
            for (char c : shaText) {
                if (std::isxdigit(static_cast<unsigned char>(c))) {
                    expected.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
                    if (expected.size() == 64) break;
                }
            }
            std::string actual;
            if (expected.size() == 64 && ComputeSha256Hex(exeBytes, actual) && actual != expected) {
                outError = L"SHA-256 checksum mismatch. Update aborted for safety.";
                return false;
            }
        }
    }

    report(93, L"Installing update...");
    fs::path currentExe = GetExePath();
    fs::path stagedExe = currentExe;
    stagedExe += L".new";

    {
        std::ofstream out(stagedExe, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) { outError = L"Cannot write update file next to ShellBai.exe."; return false; }
        out.write(exeBytes.data(), static_cast<std::streamsize>(exeBytes.size()));
        if (!out.good()) { outError = L"Disk write error while saving update."; return false; }
    }

    // Atomic Windows rename-aside: Windows allows renaming a running .exe even while locked,
    // then immediately moving the verified .new binary into place before exiting.
    fs::path backupExe = currentExe;
    backupExe += L".old";
    DeleteFileW(backupExe.c_str());
    bool swappedInPlace = false;
    if (MoveFileExW(currentExe.c_str(), backupExe.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        if (MoveFileExW(stagedExe.c_str(), currentExe.c_str(), MOVEFILE_REPLACE_EXISTING)) {
            swappedInPlace = true;
        } else {
            // Roll back immediately if moving stagedExe into place failed
            MoveFileExW(backupExe.c_str(), currentExe.c_str(), MOVEFILE_REPLACE_EXISTING);
        }
    }

    wchar_t tempDir[MAX_PATH]{};
    GetTempPathW(MAX_PATH, tempDir);
    fs::path scriptPath = fs::path(tempDir) / L"shellbai_self_update.cmd";

    {
        std::ofstream bat(scriptPath, std::ios::out | std::ios::trunc);
        if (!bat.is_open()) { outError = L"Cannot create temporary updater script."; return false; }
        std::string exeUtf8 = currentExe.string();
        std::string stagedUtf8 = stagedExe.string();
        std::string backupUtf8 = backupExe.string();
        std::string exeName = currentExe.filename().string();
        std::string launchArgs;
        if (relaunchShellMode) launchArgs += " --shell";
        if (relaunchHub) launchArgs += " --hub";
        launchArgs += " --updated";

        bat << "@echo off\n"
            << "set /a tries=0\n"
            << ":waitloop\n"
            << "set /a tries+=1\n"
            << "tasklist /FI \"IMAGENAME eq " << exeName << "\" 2>NUL | find /I \"" << exeName << "\" >NUL\n"
            << "if not errorlevel 1 (\n"
            << "  if %tries% GEQ 3 (\n"
            << "    taskkill /F /IM \"" << exeName << "\" >NUL 2>&1\n"
            << "  )\n"
            << "  ping 127.0.0.1 -n 2 >NUL\n"
            << "  if %tries% LSS 12 goto waitloop\n"
            << ")\n";
        if (!swappedInPlace) {
            bat << "set /a movetries=0\n"
                << ":moveloop\n"
                << "set /a movetries+=1\n"
                << "move /Y \"" << stagedUtf8 << "\" \"" << exeUtf8 << "\" >NUL 2>&1\n"
                << "if errorlevel 1 (\n"
                << "  ping 127.0.0.1 -n 2 >NUL\n"
                << "  if %movetries% LSS 10 goto moveloop\n"
                << ")\n";
        }
        bat << "del /F /Q \"" << backupUtf8 << "\" >NUL 2>&1\n"
            << "start \"\" \"" << exeUtf8 << "\"" << launchArgs << "\n"
            << "del \"%~f0\"\n";
    }

    std::wstring cmd = L"cmd.exe /c \"" + scriptPath.wstring() + L"\"";
    STARTUPINFOW si{}; si.cb = sizeof(si); si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        outError = L"Failed to launch updater swap script.";
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    report(100, L"Restarting ShellBai...");
    return true;
}

void StartAsyncUpdateInstall(HWND notifyHwnd, const UpdateCheckResult& info, bool relaunchShellMode, bool relaunchHub) {
    std::thread([notifyHwnd, info, relaunchShellMode, relaunchHub]() {
        std::wstring err;
        bool ok = PerformUpdateInstallSync(notifyHwnd, info, relaunchShellMode, relaunchHub, err);
        if (notifyHwnd && IsWindow(notifyHwnd)) {
            auto* errPtr = ok ? nullptr : new std::wstring(err);
            if (!PostMessageW(notifyHwnd, WM_SHELLBAI_UPDATE_DONE, ok ? 1 : 0, reinterpret_cast<LPARAM>(errPtr))) {
                delete errPtr;
            }
        }
    }).detach();
}
