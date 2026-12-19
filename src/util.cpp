#include "pch.h"
#include "util.h"

#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace lw {
namespace {

std::wstring g_logPath;
bool g_logEnabled = false;

std::wstring GetEnvironmentString(const wchar_t* name) {
    DWORD needed = GetEnvironmentVariableW(name, nullptr, 0);
    if (needed == 0) return {};
    std::wstring value(needed, L'\0');
    const DWORD n = GetEnvironmentVariableW(name, value.data(), needed);
    value.resize(n);
    return value;
}

bool TryPrepareWritableDir(const std::wstring& dir) {
    if (dir.empty()) return false;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(dir), ec);
    if (ec) return false;
    const std::wstring probe = JoinPath(dir, L".litewall_write_probe");
    HANDLE h = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    CloseHandle(h);
    return true;
}

}  // namespace

std::wstring Utf8ToWide(const std::string& text) {
    if (text.empty()) return {};
    const int needed = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring out(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), out.data(), needed);
    return out;
}

std::string WideToUtf8(const std::wstring& text) {
    if (text.empty()) return {};
    const int needed = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

std::wstring HrHex(HRESULT hr) {
    wchar_t buffer[32];
    swprintf_s(buffer, L"0x%08X", static_cast<unsigned int>(hr));
    return buffer;
}

std::wstring GetExecutablePath() {
    std::wstring buffer(MAX_PATH, L'\0');
    for (;;) {
        const DWORD n = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (n == 0) return {};
        if (n < buffer.size() - 1) {
            buffer.resize(n);
            return buffer;
        }
        buffer.resize(buffer.size() * 2);
    }
}

std::wstring DirectoryName(const std::wstring& path) {
    const size_t pos = path.find_last_of(L"\\/");
    if (pos == std::wstring::npos) return {};
    return path.substr(0, pos);
}

std::wstring FileName(const std::wstring& path) {
    const size_t pos = path.find_last_of(L"\\/");
    return pos == std::wstring::npos ? path : path.substr(pos + 1);
}

std::wstring FileStem(const std::wstring& path) {
    std::wstring name = FileName(path);
    const size_t pos = name.find_last_of(L'.');
    if (pos != std::wstring::npos && pos > 0) name.resize(pos);
    return name;
}

std::wstring JoinPath(const std::wstring& dir, const std::wstring& name) {
    if (dir.empty()) return name;
    if (dir.back() == L'\\' || dir.back() == L'/') return dir + name;
    return dir + L"\\" + name;
}

std::wstring NormalizePath(const std::wstring& path) {
    if (path.empty()) return {};
    const DWORD needed = GetFullPathNameW(path.c_str(), 0, nullptr, nullptr);
    if (needed == 0) return path;
    std::wstring out(needed, L'\0');
    const DWORD n = GetFullPathNameW(path.c_str(), needed, out.data(), nullptr);
    if (n == 0) return path;
    out.resize(n);
    return out;
}

bool FileExists(const std::wstring& path) {
    if (path.empty()) return false;
    const DWORD attr = GetFileAttributesW(path.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

bool EnsureDirectory(const std::wstring& dir) {
    if (dir.empty()) return false;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(dir), ec);
    return !ec;
}

bool IsDirectoryWritable(const std::wstring& dir) {
    return TryPrepareWritableDir(dir);
}

std::wstring GetDataDir() {
    static std::wstring cached;
    if (!cached.empty()) return cached;

    const std::wstring overrideDir = GetEnvironmentString(L"LITEWALL_DATA_DIR");
    if (!overrideDir.empty() && TryPrepareWritableDir(overrideDir)) {
        cached = overrideDir;
        return cached;
    }

    wchar_t buffer[MAX_PATH] = {};
    const DWORD n = GetEnvironmentVariableW(L"APPDATA", buffer, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        const std::wstring appData = JoinPath(std::wstring(buffer, n), L"LiteWall");
        if (TryPrepareWritableDir(appData)) {
            cached = appData;
            return cached;
        }
    }

    const std::wstring portable = JoinPath(DirectoryName(GetExecutablePath()), L"LiteWallData");
    if (TryPrepareWritableDir(portable)) {
        cached = portable;
        return cached;
    }
    cached = DirectoryName(GetExecutablePath());
    return cached;
}

std::wstring GetSettingsPath() {
    return JoinPath(GetDataDir(), L"settings.ini");
}

std::wstring TrimError(const std::wstring& text) {
    std::wstring out = text;
    while (!out.empty() && (out.back() == L'\r' || out.back() == L'\n' || out.back() == L' ' || out.back() == L'.')) out.pop_back();
    return out;
}

void InitLogging() {
    const std::wstring flag = GetEnvironmentString(L"LITEWALL_LOG");
    // A compact diagnostics log is written for each run; set LITEWALL_LOG=0 to disable it.
    if (flag == L"0" || flag == L"false" || flag == L"off") return;
    wchar_t buffer[MAX_PATH] = {};
    std::wstring dir;
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buffer, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        dir = JoinPath(std::wstring(buffer, n), L"LiteWall");
        if (!EnsureDirectory(dir)) dir.clear();
    }
    if (dir.empty()) dir = GetDataDir();
    g_logPath = JoinPath(dir, L"litewall.log");
    std::ofstream trunc(std::filesystem::path(g_logPath), std::ios::binary | std::ios::trunc);
    g_logEnabled = trunc.good();
}

bool LoggingEnabled() {
    return g_logEnabled;
}

void LogLine(const wchar_t* format, ...) {
    if (!g_logEnabled) return;
    wchar_t message[2048];
    va_list args;
    va_start(args, format);
    _vsnwprintf_s(message, _countof(message), _TRUNCATE, format, args);
    va_end(args);

    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t line[2304];
    swprintf_s(line, L"%04u-%02u-%02u %02u:%02u:%02u.%03u  %ls\r\n",
               st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, message);
    const std::string utf8 = WideToUtf8(line);
    std::ofstream file(std::filesystem::path(g_logPath), std::ios::binary | std::ios::app);
    file.write(utf8.data(), static_cast<std::streamsize>(utf8.size()));
}

}  // namespace lw
