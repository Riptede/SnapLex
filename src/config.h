#pragma once
#include <windows.h>
#include <string>
#include <filesystem>
namespace config {
constexpr auto title = L"Слово";
constexpr auto registry = L"Software\\TrayTranslate";
inline DWORD read(const wchar_t* key, DWORD fallback = 0) {
    DWORD value{}, size = sizeof(value);
    return RegGetValueW(HKEY_CURRENT_USER, registry, key, RRF_RT_REG_DWORD, nullptr, &value, &size) ==
                   ERROR_SUCCESS
               ? value
               : fallback;
}
inline bool save(const wchar_t* key, DWORD value) {
    return RegSetKeyValueW(HKEY_CURRENT_USER, registry, key, REG_DWORD, &value, sizeof(value)) ==
           ERROR_SUCCESS;
}
inline std::filesystem::path executable() {
    wchar_t path[32768]{};
    GetModuleFileNameW(nullptr, path, 32768);
    return path;
}
inline void dpi() {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
}
inline bool start(const wchar_t* file) {
    auto path = executable().parent_path() / file;
    STARTUPINFOW startup{sizeof startup};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(path.c_str(), nullptr, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &pi))
        return false;
    AllowSetForegroundWindow(pi.dwProcessId);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}
} // namespace config
