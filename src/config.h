#pragma once
#include <windows.h>
#include <string>
#include <filesystem>
namespace config {
constexpr auto title = L"SnapLex";
constexpr auto userAgent = L"SnapLex/0.6";
constexpr auto registry = L"Software\\SnapLex";
std::filesystem::path dataRoot();
inline DWORD read(const wchar_t* key, DWORD fallback = 0) {
    // Keep the user's previous choices, including explicit opt-outs.
    for (auto path : {registry, L"Software\\TrayTranslate"}) {
        DWORD value{}, size = sizeof(value);
        auto result = RegGetValueW(HKEY_CURRENT_USER, path, key, RRF_RT_REG_DWORD, nullptr, &value, &size);
        if (result == ERROR_SUCCESS)
            return value;
        if (result != ERROR_FILE_NOT_FOUND && result != ERROR_PATH_NOT_FOUND)
            break;
    }
    return fallback;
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
