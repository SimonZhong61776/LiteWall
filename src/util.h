#pragma once

#include <windows.h>

#include <string>

namespace lw {

template <typename T>
using ComPtr = Microsoft::WRL::ComPtr<T>;

std::wstring Utf8ToWide(const std::string& text);
std::string WideToUtf8(const std::wstring& text);
std::wstring HrHex(HRESULT hr);
std::wstring GetExecutablePath();
std::wstring DirectoryName(const std::wstring& path);
std::wstring FileName(const std::wstring& path);
std::wstring FileStem(const std::wstring& path);
std::wstring JoinPath(const std::wstring& dir, const std::wstring& name);
std::wstring NormalizePath(const std::wstring& path);
bool FileExists(const std::wstring& path);
bool EnsureDirectory(const std::wstring& dir);
bool IsDirectoryWritable(const std::wstring& dir);
std::wstring GetDataDir();
std::wstring GetSettingsPath();
std::wstring TrimError(const std::wstring& text);

void InitLogging();
bool LoggingEnabled();
void LogLine(const wchar_t* format, ...);

}  // namespace lw
