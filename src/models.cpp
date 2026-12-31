#include "models.h"
#include <bcrypt.h>
#include <winhttp.h>
#include <fstream>
#include <memory>
#include <string_view>
namespace models {
namespace {
using Web = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;
void check(bool ok) {
    if (!ok)
        throw Error{
            L"Не удалось загрузить модель. Проверьте подключение к huggingface.co и повторите установку."};
}
class Download {
    Web session{WinHttpOpen(config::userAgent, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0),
                WinHttpCloseHandle};
    Web connection{nullptr, WinHttpCloseHandle};

  public:
    Download() {
        check(bool(session));
        check(WinHttpSetTimeouts(session.get(), 5000, 8000, 10000, 20000) != 0);
        connection.reset(WinHttpConnect(session.get(), L"huggingface.co", INTERNET_DEFAULT_HTTPS_PORT, 0));
        check(bool(connection));
    }
    void read(const Model& model, const File& file, const Write& write) {
        auto path = L"/" + std::wstring(model.repo) + L"/" + file.name;
        Web req(WinHttpOpenRequest(connection.get(), L"GET", path.c_str(), nullptr, nullptr, nullptr,
                                   WINHTTP_FLAG_SECURE),
                WinHttpCloseHandle);
        check(bool(req));
        DWORD disable = WINHTTP_DISABLE_COOKIES;
        DWORD redirects = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
        check(WinHttpSetOption(req.get(), WINHTTP_OPTION_DISABLE_FEATURE, &disable, sizeof disable) != 0);
        check(WinHttpSetOption(req.get(), WINHTTP_OPTION_REDIRECT_POLICY, &redirects, sizeof redirects) !=
              0);
        check(WinHttpSendRequest(req.get(), nullptr, 0, nullptr, 0, 0, 0) != 0);
        check(WinHttpReceiveResponse(req.get(), nullptr) != 0);
        DWORD status{}, size = sizeof status;
        check(WinHttpQueryHeaders(req.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr,
                                  &status, &size, nullptr) != 0);
        if (status != 200)
            throw Error{L"Сервер загрузки вернул код " + std::to_wstring(status) +
                        L". Повторите установку позже."};
        std::array<BYTE, 65536> chunk;
        for (;;) {
            DWORD n{};
            check(WinHttpReadData(req.get(), chunk.data(), DWORD(chunk.size()), &n) != 0);
            if (!n)
                break;
            write({chunk.data(), n});
        }
    }
};
void verify(bool ok) {
    if (!ok)
        throw Error{L"Проверка файла модели не пройдена. Повторите установку."};
}
struct Hash {
    BCRYPT_HASH_HANDLE handle{};
    Hash() {
        verify(
            BCRYPT_SUCCESS(BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE, &handle, nullptr, 0, nullptr, 0, 0)));
    }
    ~Hash() { BCryptDestroyHash(handle); }
    void append(std::span<const BYTE> bytes) {
        verify(BCRYPT_SUCCESS(
            BCryptHashData(handle, const_cast<BYTE*>(bytes.data()), ULONG(bytes.size()), 0)));
    }
    std::string finish() {
        BYTE out[32];
        verify(BCRYPT_SUCCESS(BCryptFinishHash(handle, out, sizeof out, 0)));
        std::string result;
        constexpr auto digits = "0123456789ABCDEF";
        for (auto n : out) {
            result += digits[n >> 4];
            result += digits[n & 15];
        }
        return result;
    }
};
bool link(const fs::path& path) {
    auto attr = GetFileAttributesW(path.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
}
// Only remove the files listed for this model, never descend into other directories.
bool removeFiles(const fs::path& dir, const Model& model) try {
    if (dir.empty() || link(dir) || link(dir.parent_path()))
        return false;
    if (!fs::exists(dir))
        return true;
    auto remove = [&](const wchar_t* file) {
        auto name = dir / file;
        if (link(name))
            return false;
        return !fs::exists(name) || (fs::is_regular_file(name) && DeleteFileW(name.c_str()));
    };
    // Remove any leftover 0.5.2 files on uninstall so the folder can be reused.
    if (!remove(L"usage-v1.bin") || !remove(L"usage-v1.tmp"))
        return false;
    for (auto& file : model.files)
        if (!remove(file.name))
            return false;
    if (fs::is_empty(dir))
        return RemoveDirectoryW(dir.c_str()) != 0;
    return true;
} catch (...) {
    return false;
}
} // namespace
fs::path home() {
    auto root = config::dataRoot();
    return root.empty() ? root : root / L"models";
}
bool runtime() {
    auto dir = config::executable().parent_path() / L"opus";
    for (auto name : {L"OpusEngine.dll", L"ctranslate2.dll", L"libiomp5md.dll"}) {
        std::error_code ec;
        if (!fs::is_regular_file(dir / name, ec))
            return false;
    }
    return true;
}
fs::path Library::path(const Model& model) const {
    return root.empty() ? fs::path{} : root / model.slug;
}
Status Library::state(const Model& model) const try {
    auto dir = path(model);
    if (dir.empty() || !fs::exists(dir))
        return Status::Absent;
    if (link(root) || link(dir))
        return Status::Incomplete;
    bool any = false, all = true;
    for (auto& file : model.files) {
        auto item = dir / file.name;
        bool present = fs::is_regular_file(item);
        any = any || present;
        if (!present || link(item) || fs::file_size(item) != file.size)
            all = false;
    }
    return all ? Status::Installed : any ? Status::Incomplete : Status::Absent;
} catch (...) {
    return Status::Incomplete;
}
bool Library::erase(const Model& model) const {
    return removeFiles(path(model), model);
}
void Library::install(const Model& model, std::stop_token stop, const Progress& progress,
                      const Fetch& fetch) const try {
    auto finalPath = path(model);
    if (finalPath.empty() || link(root) || link(finalPath))
        throw Error{L"Папка для моделей недоступна."};
    if (state(model) == Status::Installed)
        return;
    auto staging = finalPath;
    staging += L".part";
    auto cancelled = [&] {
        if (stop.stop_requested())
            throw Error{L"Установка отменена."};
    };
    cancelled();
    fs::create_directories(root);
    if (!removeFiles(staging, model) || fs::exists(staging))
        throw Error{L"Не удалось очистить временную папку модели."};
    if (fs::space(root).available < model.bytes() + 1024 * 1024)
        throw Error{L"Недостаточно свободного места для установки модели."};
    if (!fs::create_directory(staging))
        throw Error{L"Не удалось создать папку модели."};
    try {
        std::unique_ptr<Download> transfer;
        if (!fetch)
            transfer = std::make_unique<Download>();
        uint64_t complete = 0;
        for (auto& file : model.files) {
            cancelled();
            uint64_t written = 0;
            std::ofstream output;
            output.exceptions(std::ios::badbit | std::ios::failbit);
            output.open(staging / file.name, std::ios::binary);
            Hash hash;
            Write write = [&](std::span<const BYTE> bytes) {
                cancelled();
                verify(bytes.size() <= file.size - written);
                hash.append(bytes);
                output.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
                written += bytes.size();
                if (progress)
                    progress(complete + written);
            };
            if (fetch)
                fetch(model, file, write);
            else
                transfer->read(model, file, write);
            output.close();
            cancelled();
            verify(written == file.size && hash.finish() == file.sha256);
            complete += written;
        }
        cancelled();
        if (fs::exists(finalPath) && (!erase(model) || fs::exists(finalPath)))
            throw Error{L"Не удалось заменить неполную установку. Проверьте папку модели."};
        fs::rename(staging, finalPath);
    } catch (...) {
        removeFiles(staging, model);
        throw;
    }
} catch (const Error&) {
    throw;
} catch (...) {
    throw Error{L"Не удалось записать модель. Проверьте свободное место и доступ к папке."};
}
} // namespace models
