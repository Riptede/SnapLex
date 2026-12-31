#pragma once
#include "models.h"
#include <vector>

namespace profile {
enum class Engine : DWORD { Memory, Cloudflare, Lara, Opus };
inline constexpr Engine cloud[] = {Engine::Memory, Engine::Cloudflare, Engine::Lara};
inline const wchar_t* name(Engine e) {
    switch (e) {
    case Engine::Cloudflare:
        return L"Cloudflare Workers AI";
    case Engine::Lara:
        return L"Lara Translate";
    case Engine::Opus:
        if (auto model = models::lookup(models::selected()))
            return model->name;
        return L"Локальный перевод";
    default:
        return L"MyMemory";
    }
}
inline const wchar_t* consentKey(Engine e) {
    if (e == Engine::Cloudflare)
        return L"CloudflareConsentV1";
    if (e == Engine::Lara)
        return L"LaraConsentV1";
    return L"MyMemoryConsentV1";
}
inline bool local() {
    return models::selected() != models::Kind::None;
}
struct Routes {
    DWORD bits = 1; // low three bits for sentences/regions, next three for single words
    static constexpr DWORD mask(Engine e, bool word) { return 1u << (DWORD(e) + (word ? 3 : 0)); }
    bool enabled(Engine e, bool word) const { return (bits & mask(e, word)) != 0; }
    void set(Engine e, bool word, bool on) {
        auto flag = mask(e, word);
        bits = on ? bits | flag : bits & ~flag;
    }
    std::vector<Engine> sources(bool word, bool offline) const {
        std::vector<Engine> out;
        if (offline) {
            if (!word)
                out.push_back(Engine::Opus);
        } else {
            for (auto e : cloud)
                if (enabled(e, word))
                    out.push_back(e);
        }
        return out;
    }
    static Routes read() {
        // Never reinterpret a retired provider's index as a new service.
        return {config::read(L"SourcesV1", config::read(L"Translator") ? 0u : 1u) & 63u};
    }
    bool save() const { return config::save(L"SourcesV1", bits); }
};
inline bool useEmail() {
    return config::read(L"MyMemoryEmail") == 1;
}
inline bool recording() {
    return config::read(L"History", 1) != 0;
}
struct Account {
    std::wstring key, id;
    bool valid(Engine e) const;
};
struct Row {
    std::wstring original, translation, provider, time;
};
class Store {
    std::filesystem::path root;
    std::filesystem::path file(Engine e) const;

  public:
    Store();
    explicit Store(std::filesystem::path dir) : root(std::move(dir)) {}
    Account account(Engine e) const;
    bool save(Engine e, const Account& data) const;
    bool forget(Engine e) const;
    std::vector<Row> history() const;
    bool append(Row row) const;
    bool clear() const;
};
} // namespace profile
