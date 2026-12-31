#include "profile.h"
#include <wincrypt.h>
#include <dpapi.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <fstream>
#include <algorithm>
#include <shlobj.h>

std::filesystem::path config::dataRoot() {
    PWSTR base{};
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &base)))
        return {};
    std::filesystem::path parent(base);
    CoTaskMemFree(base);
    auto path = parent / title;
    // Reuse an existing installation in place. Never merge two profiles or copy keys.
    std::error_code ec;
    if (!std::filesystem::exists(path, ec) && !ec) {
        auto previous = parent / L"Slovo";
        if (std::filesystem::is_directory(previous, ec))
            return previous;
    }
    return path;
}

namespace profile {
namespace fs = std::filesystem;
using namespace winrt::Windows::Data::Json;
namespace {
struct Guard {
    HANDLE handle = CreateMutexW(nullptr, FALSE, L"Local\\SnapLex.History");
    bool locked{};
    Guard() {
        if (handle) {
            auto status = WaitForSingleObject(handle, 500);
            locked = status == WAIT_OBJECT_0 || status == WAIT_ABANDONED;
        }
    }
    ~Guard() {
        if (locked)
            ReleaseMutex(handle);
        if (handle)
            CloseHandle(handle);
    }
};
constexpr auto filename = L"history.bin";
struct Blob : DATA_BLOB {
    Blob() : DATA_BLOB{} {}
    ~Blob() {
        if (pbData) {
            SecureZeroMemory(pbData, cbData);
            LocalFree(pbData);
        }
    }
};
std::wstring readFile(const fs::path& file) {
    if (file.empty() || !fs::exists(file))
        return {};
    auto size = fs::file_size(file);
    if (!size || size > 16 * 1024 * 1024)
        throw std::runtime_error("size");
    std::vector<BYTE> data(size);
    std::ifstream input(file, std::ios::binary);
    if (!input.read(reinterpret_cast<char*>(data.data()), size))
        throw std::runtime_error("read");
    DATA_BLOB raw{DWORD(size), data.data()};
    Blob out;
    if (!CryptUnprotectData(&raw, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out) ||
        out.cbData % 2)
        throw std::runtime_error("unprotect");
    return {reinterpret_cast<const wchar_t*>(out.pbData), out.cbData / sizeof(wchar_t)};
}
bool writeFile(const fs::path& file, std::wstring_view value) {
    if (file.empty() || file.parent_path().empty())
        return false;
    DATA_BLOB raw{DWORD(value.size() * sizeof(wchar_t)),
                  reinterpret_cast<BYTE*>(const_cast<wchar_t*>(value.data()))};
    Blob out;
    if (!CryptProtectData(&raw, config::title, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN,
                          &out) ||
        out.cbData > 16 * 1024 * 1024)
        return false;
    fs::create_directories(file.parent_path());
    auto tmp = file;
    tmp += L".tmp";
    std::ofstream stream(tmp, std::ios::binary | std::ios::trunc);
    stream.write(reinterpret_cast<char*>(out.pbData), out.cbData);
    stream.close();
    if (stream &&
        MoveFileExW(tmp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return true;
    DeleteFileW(tmp.c_str());
    return false;
}
std::vector<Row> rows(const fs::path& file) {
    auto json = readFile(file);
    std::vector<Row> result;
    if (json.empty())
        return result;
    auto array = JsonArray::Parse(json);
    for (auto item : array) {
        auto fields = item.GetArray();
        result.push_back({std::wstring(fields.GetStringAt(0)), std::wstring(fields.GetStringAt(1)),
                          std::wstring(fields.GetStringAt(2)), std::wstring(fields.GetStringAt(3))});
    }
    return result;
}
} // namespace
Store::Store() : root(config::dataRoot()) {}
bool Account::valid(Engine e) const {
    auto visible = [](wchar_t c) { return c >= 33 && c <= 126; };
    if (id.empty() || id.size() > 254 || !std::all_of(id.begin(), id.end(), visible))
        return false;
    if (e == Engine::Memory) {
        auto at = id.find(L'@'), dot = id.rfind(L'.');
        if (at == id.npos || at == 0 || at > 64 || at != id.rfind(L'@') || dot == id.npos ||
            dot <= at + 1 || dot + 2 >= id.size() || id.front() == L'.' || id[at - 1] == L'.' ||
            id[at + 1] == L'.' || id.find(L"..") != id.npos)
            return false;
        for (size_t i = 0; i < id.size(); ++i) {
            auto c = id[i];
            if (i == at || iswalnum(c))
                continue;
            if (i < at ? !wcschr(L".!#$%&'*+-/=?^_\x60{|}~", c) : c != L'.' && c != L'-')
                return false;
        }
        return true;
    }
    if (key.size() < 8 || key.size() > 512 || !std::all_of(key.begin(), key.end(), visible))
        return false;
    if (e == Engine::Cloudflare)
        return id.size() == 32 &&
               std::all_of(id.begin(), id.end(), [](wchar_t c) { return iswxdigit(c) != 0; });
    return e == Engine::Lara;
}
fs::path Store::file(Engine e) const {
    if (root.empty())
        return {};
    switch (e) {
    case Engine::Memory:
        return root / L"mymemory.bin";
    case Engine::Cloudflare:
        return root / L"cloudflare.bin";
    case Engine::Lara:
        return root / L"lara.bin";
    default:
        return {};
    }
}
Account Store::account(Engine e) const try {
    auto data = readFile(file(e));
    if (data.empty())
        return {};
    auto arr = JsonArray::Parse(data);
    return {std::wstring(arr.GetStringAt(0)), std::wstring(arr.GetStringAt(1))};
} catch (...) {
    return {};
}
bool Store::save(Engine e, const Account& data) const try {
    if (!data.valid(e))
        return false;
    JsonArray a;
    a.Append(JsonValue::CreateStringValue(data.key));
    a.Append(JsonValue::CreateStringValue(data.id));
    return writeFile(file(e), a.Stringify());
} catch (...) {
    return false;
}
bool Store::forget(Engine e) const try {
    auto path = file(e);
    return !path.empty() && (!fs::exists(path) || fs::remove(path));
} catch (...) {
    return false;
}
std::vector<Row> Store::history() const {
    Guard lock;
    if (!lock.locked || root.empty())
        throw std::runtime_error("history");
    return rows(root / filename);
}
bool Store::clear() const try {
    Guard lock;
    return lock.locked && !root.empty() && (!fs::exists(root / filename) || fs::remove(root / filename));
} catch (...) {
    return false;
}
bool Store::append(Row row) const try {
    if (root.empty() || row.original.empty() || row.translation.empty())
        return false;
    Guard lock;
    if (!lock.locked)
        return false;
    SYSTEMTIME t{};
    GetLocalTime(&t);
    wchar_t time[30]{};
    swprintf_s(time, L"%02u.%02u.%04u  %02u:%02u", t.wDay, t.wMonth, t.wYear, t.wHour, t.wMinute);
    row.time = time;
    auto items = rows(root / filename);
    std::erase_if(items,
                  [&](auto& old) { return row.original == old.original && row.provider == old.provider; });
    items.insert(items.begin(), std::move(row));
    JsonArray result;
    size_t chars = 0;
    for (auto& r : items) {
        if (result.Size() >= 100)
            break;
        JsonArray a;
        for (auto s : {&r.original, &r.translation, &r.provider, &r.time})
            a.Append(JsonValue::CreateStringValue(*s));
        chars += a.Stringify().size();
        if (chars > 2000000)
            break;
        result.Append(a);
    }
    return result.Size() && writeFile(root / filename, result.Stringify());
} catch (...) {
    return false;
}
} // namespace profile
