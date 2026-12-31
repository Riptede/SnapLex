#include "translate.h"
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <wincrypt.h>
#include <algorithm>
#include <objbase.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <memory>
#include <cwctype>
namespace translate {
using namespace winrt::Windows::Data::Json;
namespace {
constexpr auto quota = L"Лимит бесплатного перевода исчерпан. Словарь доступен.";
constexpr auto offline = L"Сервер не ответил. Проверьте подключение и повторите запрос.";
using Handle = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;
void check(bool ok) {
    if (!ok)
        throw Error{offline};
}
std::wstring escape(std::wstring_view str) {
    std::wstring out;
    constexpr auto digits = L"0123456789ABCDEF";
    for (unsigned char ch : winrt::to_string(str)) {
        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '.' ||
            ch == '-' || ch == '_' || ch == '~')
            out += ch;
        else {
            out += L'%';
            out += digits[ch >> 4];
            out += digits[ch & 15];
        }
    }
    return out;
}
} // namespace
class Opus {
    using Create = void* (*)(const wchar_t*, models::Kind);
    using Translate = char* (*)(void*, const char*);
    using Close = void (*)(void*);
    Translate translate{};
    Close close{};
    void* engine{};

  public:
    Opus(const models::Model& spec, const models::Library& library) {
        if (library.state(spec) != models::Status::Installed)
            throw Error{L"Установите модель в разделе «Нейросети» лаунчера."};
        auto folder = config::executable().parent_path() / L"opus";
        // Load only on the translation thread, once per snapshot. Keep runtime DLLs mapped until exit.
        auto lib = LoadLibraryExW((folder / L"OpusEngine.dll").c_str(), nullptr,
                                  LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (lib) {
            auto create = reinterpret_cast<Create>(GetProcAddress(lib, "modelCreate"));
            translate = reinterpret_cast<Translate>(GetProcAddress(lib, "opusTranslate"));
            close = reinterpret_cast<Close>(GetProcAddress(lib, "opusClose"));
            if (create && translate && close)
                engine = create(library.path(spec).c_str(), spec.kind);
        }
        if (!engine)
            throw Error{L"Не удалось загрузить модель. Проверьте папку opus и компоненты Visual C++ x64."};
    }
    ~Opus() { close(engine); }
    std::wstring run(const std::wstring& input) {
        std::unique_ptr<char, decltype(&CoTaskMemFree)> out(
            translate(engine, winrt::to_string(input).c_str()), CoTaskMemFree);
        if (!out)
            throw Error{L"Модель не смогла перевести этот текст. Выделите фрагмент поменьше."};
        return std::wstring(winrt::to_hstring(std::string_view(out.get())));
    }
};
namespace {
const wchar_t* host(Engine e) {
    switch (e) {
    case Engine::Memory:
        return L"api.mymemory.translated.net";
    case Engine::Cloudflare:
        return L"api.cloudflare.com";
    case Engine::Lara:
        return L"api.laratranslate.com";
    default:
        throw Error{L"Неизвестный переводчик."};
    }
}
std::wstring digest(BCRYPT_ALG_HANDLE algorithm, std::string input, ULONG size, std::string secret = {}) {
    BYTE bytes[32]{};
    if (!BCRYPT_SUCCESS(BCryptHash(algorithm,
                                   secret.empty() ? nullptr : reinterpret_cast<PUCHAR>(secret.data()),
                                   ULONG(secret.size()), reinterpret_cast<PUCHAR>(input.data()),
                                   ULONG(input.size()), bytes, size)))
        throw Error{L"Не удалось подписать запрос Lara."};
    wchar_t encoded[64]{};
    DWORD n = DWORD(std::size(encoded));
    check(CryptBinaryToStringW(bytes, size, CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, encoded, &n) != 0);
    return encoded;
}
std::wstring utcDate() {
    SYSTEMTIME t{};
    GetSystemTime(&t);
    wchar_t date[WINHTTP_TIME_FORMAT_BUFSIZE]{};
    check(WinHttpTimeFromSystemTime(&t, date) != 0);
    return date;
}
struct Unauthorized {};
std::wstring request(HINTERNET connection, Engine e, Request data, bool retryAuth = false) {
    Handle req(WinHttpOpenRequest(connection, data.body.empty() ? L"GET" : L"POST", data.path.c_str(),
                                  nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                  WINHTTP_FLAG_SECURE | WINHTTP_FLAG_ESCAPE_DISABLE),
               WinHttpCloseHandle);
    check(bool(req));
    DWORD disable = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES;
    check(WinHttpSetOption(req.get(), WINHTTP_OPTION_DISABLE_FEATURE, &disable, sizeof(disable)) != 0);
    DWORD len = DWORD(data.body.size());
    check(WinHttpSendRequest(req.get(), data.headers.empty() ? nullptr : data.headers.c_str(),
                             DWORD(data.headers.size()), len ? data.body.data() : nullptr, len, len,
                             0) != 0);
    check(WinHttpReceiveResponse(req.get(), nullptr) != 0);
    DWORD status{}, size = sizeof status;
    check(WinHttpQueryHeaders(req.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr,
                              &status, &size, nullptr) != 0);
    if (retryAuth && status == 401)
        throw Unauthorized{};
    if (status == 401 || status == 403 || status == 400 || status == 404)
        throw Error{e == Engine::Memory
                        ? L"Сервис отклонил запрос. Проверьте текст и адрес почты."
                        : L"Сервис отклонил запрос. Проверьте идентификатор, ключ и доступ к API."};
    if (status == 402 || status == 429)
        throw Error{e == Engine::Memory ? quota
                                        : L"Достигнут лимит сервиса. Проверьте квоту или повторите позже."};
    check(status == 200);
    std::string body;
    for (;;) {
        char buffer[8192];
        DWORD read{};
        check(WinHttpReadData(req.get(), buffer, sizeof buffer, &read) != 0);
        if (!read)
            break;
        if (body.size() + read > 1024 * 1024)
            throw Error{offline};
        body.append(buffer, read);
    }
    return std::wstring(winrt::to_hstring(body));
}
} // namespace
Request laraAuth(const profile::Account& account, const std::wstring& date) {
    if (!account.valid(Engine::Lara))
        throw Error{L"Сохраните данные Lara Translate в лаунчере."};
    JsonObject obj;
    obj.SetNamedValue(L"id", JsonValue::CreateStringValue(account.id));
    Request req{L"/v2/auth", {}, winrt::to_string(obj.Stringify())};
    auto md5 = digest(BCRYPT_MD5_ALG_HANDLE, req.body, 16);
    // Sign the exact bytes sent to Lara. Only the key ID goes into the request body.
    auto signature = digest(BCRYPT_HMAC_SHA256_ALG_HANDLE,
                            winrt::to_string(L"POST\n/v2/auth\n" + md5 + L"\napplication/json\n" + date),
                            32, winrt::to_string(account.key));
    req.headers = L"Content-Type: application/json\r\nContent-MD5: " + md5 + L"\r\nX-Lara-Date: " + date +
                  L"\r\nAuthorization: Lara:" + signature + L"\r\n";
    return req;
}
Request prepare(Engine e, const Pair& pair, const std::wstring& text, const profile::Account& account,
                std::wstring_view laraToken) {
    Request req;
    if (e == Engine::Memory) {
        req.path =
            L"/get?langpair=" + escape(pair.source) + L"%7C" + escape(pair.target) + L"&q=" + escape(text);
        if (!account.id.empty()) {
            if (!account.valid(e))
                throw Error{L"Проверьте адрес почты MyMemory в лаунчере."};
            req.path += L"&de=" + escape(account.id);
        }
        return req;
    }
    if (!account.valid(e))
        throw Error{L"Сначала сохраните данные сервиса в разделе «Переводчики»."};
    req.headers = L"Content-Type: application/json; charset=utf-8\r\n";
    JsonObject row;
    auto put = [&](auto name, const std::wstring& val) {
        row.SetNamedValue(name, JsonValue::CreateStringValue(val));
    };
    if (e == Engine::Cloudflare) {
        req.path = L"/client/v4/accounts/" + account.id + L"/ai/run/@cf/meta/m2m100-1.2b";
        req.headers += L"Authorization: Bearer " + account.key + L"\r\n";
        put(L"text", text);
        put(L"source_lang", pair.source);
        put(L"target_lang", pair.target);
    } else if (e == Engine::Lara) {
        if (laraToken.empty() || laraToken.size() > 16384 ||
            !std::all_of(laraToken.begin(), laraToken.end(), [](auto c) { return c >= 33 && c <= 126; }))
            throw Error{L"Lara Translate не вернула действительный токен."};
        req.path = L"/v2/translate";
        req.headers += L"Authorization: Bearer " + std::wstring(laraToken) +
                       L"\r\nX-No-Trace: true\r\nX-Lara-Date: " + utcDate() + L"\r\n";
        put(L"q", text);
        put(L"source", pair.source);
        put(L"target", pair.target);
        put(L"content_type", L"text/plain");
    } else
        throw Error{L"Неизвестный сервис."};
    req.body = winrt::to_string(row.Stringify());
    return req;
}
std::wstring decode(Engine e, std::wstring_view source, std::wstring_view json) try {
    if (e == Engine::Memory)
        return parse(source, json);
    winrt::hstring value;
    if (e == Engine::Cloudflare) {
        auto response = JsonObject::Parse(winrt::hstring(json));
        if (!response.GetNamedBoolean(L"success", true))
            throw Error{L"Cloudflare отклонил запрос. Проверьте доступ к Workers AI и квоту."};
        value = response.GetNamedObject(L"result").GetNamedString(L"translated_text");
    } else if (e == Engine::Lara) {
        // /v2/translate can stream newline-delimited JSON. The final object holds the translation.
        JsonObject obj;
        if (!JsonObject::TryParse(winrt::hstring(json), obj)) {
            auto last = json.find_last_not_of(L" \n\r\t");
            if (last == json.npos)
                throw Error{offline};
            json = json.substr(0, last + 1);
            // A trimmed view isn't NUL-terminated, as required by WinRT string references.
            obj = JsonObject::Parse(winrt::hstring(json.substr(json.rfind(L'\n') + 1)));
        }
        value = obj.GetNamedString(L"translation");
    }
    if (value.empty())
        throw Error{offline};
    return std::wstring(value);
} catch (winrt::hresult_error const&) {
    throw Error{L"Сервис прислал некорректный ответ."};
}
std::vector<std::wstring> split(std::wstring_view input) {
    std::vector<std::wstring> parts;
    while (!input.empty()) {
        while (!input.empty() && iswspace(input.front()))
            input.remove_prefix(1);
        if (input.empty())
            break;
        size_t end = 0, space = 0, sentence = 0;
        unsigned bytes = 0;
        while (end < input.size() && input[end] != L'\r' && input[end] != L'\n') {
            wchar_t ch = input[end];
            const bool surrogate =
                IS_HIGH_SURROGATE(ch) && end + 1 < input.size() && IS_LOW_SURROGATE(input[end + 1]);
            bytes += surrogate ? 4 : ch < 128 ? 1 : ch < 2048 ? 2 : 3;
            if (bytes > 500)
                break;
            if (iswspace(ch)) {
                space = end;
                if (end && wcschr(L".!?", input[end - 1]))
                    sentence = end;
            }
            end += surrogate ? 2 : 1;
        }
        if (bytes > 500 && space)
            end = sentence ? sentence : space;
        auto part = input.substr(0, end);
        while (!part.empty() && iswspace(part.back()))
            part.remove_suffix(1);
        if (!part.empty())
            parts.emplace_back(part);
        input.remove_prefix(end);
    }
    return parts;
}
std::wstring parse(std::wstring_view source, std::wstring_view json) {
    JsonObject obj;
    if (!JsonObject::TryParse(winrt::hstring(json), obj))
        throw Error{offline};
    if (obj.GetNamedBoolean(L"quotaFinished", false) || obj.GetNamedNumber(L"responseStatus", 0) == 429)
        throw Error{quota};
    if (obj.GetNamedNumber(L"responseStatus", 0) != 200)
        throw Error{offline};
    // The service sometimes ranks an incomplete human match above the full machine translation.
    for (auto const& value : obj.GetNamedArray(L"matches", JsonArray())) {
        if (value.ValueType() != JsonValueType::Object)
            continue;
        auto row = value.GetObject();
        if (std::wstring_view(row.GetNamedString(L"segment", L"")) != source)
            continue;
        auto target = row.GetNamedString(L"translation", L"");
        if (!target.empty())
            return std::wstring(target);
    }
    throw Error{L"Сервис вернул только похожую фразу. Попробуйте изменить выделение."};
}
void Session::load(const models::Model& spec, const models::Library& library) {
    model.reset();
    model = std::make_shared<Opus>(spec, library);
}
std::wstring Session::run(const Pair& pair, const std::wstring& text,
                          const std::function<bool()>& cancelled, Engine e, bool withEmail) {
    if (cancelled())
        return {};
    if (e == Engine::Opus) {
        // CTranslate2 joins worker threads on destruction. Never run this from a TLS destructor.
        if (!model) {
            auto spec = models::lookup(models::selected());
            if (!spec)
                throw Error{L"Выберите локальную модель в разделе «Нейросети»."};
            load(*spec, models::Library{});
        }
        std::wstring output;
        for (auto& part : split(text)) {
            if (cancelled())
                return {};
            if (!output.empty())
                output += L"\n";
            output += model->run(part);
        }
        return output;
    }
    profile::Account account;
    if (e != Engine::Memory || withEmail) {
        account = profile::Store{}.account(e);
        if (!account.valid(e))
            throw Error{L"Проверьте данные сервиса в разделе «Переводчики»."};
    }
    Handle session(WinHttpOpen(config::userAgent, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0),
                   WinHttpCloseHandle);
    check(bool(session));
    check(WinHttpSetTimeouts(session.get(), 3000, 4000, 4000, 7000) != 0);
    Handle conn(WinHttpConnect(session.get(), host(e), INTERNET_DEFAULT_HTTPS_PORT, 0), WinHttpCloseHandle);
    check(bool(conn));
    std::wstring output;
    if (e == Engine::Lara) {
        if (authenticated.id != account.id || authenticated.key != account.key)
            token.clear();
        for (int attempt = 0; attempt < 2 && !cancelled(); ++attempt) {
            if (token.empty()) {
                auto auth = request(conn.get(), e, laraAuth(account, utcDate()));
                JsonObject obj;
                if (!JsonObject::TryParse(auth, obj))
                    throw Error{L"Не удалось войти в Lara Translate."};
                token = std::wstring(obj.GetNamedString(L"token", L""));
                authenticated = account;
            }
            if (cancelled())
                return {};
            try {
                return decode(e, text,
                              request(conn.get(), e, prepare(e, pair, text, account, token), attempt == 0));
            } catch (Unauthorized const&) {
                token.clear();
            }
        }
        return {};
    }
    auto chunks = e == Engine::Memory ? split(text) : std::vector<std::wstring>{text};
    for (auto& part : chunks) {
        if (cancelled())
            return {};
        if (!output.empty())
            output += L"\n";
        output += decode(e, part, request(conn.get(), e, prepare(e, pair, part, account)));
    }
    return output;
}
} // namespace translate
