#include "launcher.h"
#include "translate.h"
#include <winrt/base.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Security.Cryptography.h>
#include <winrt/Windows.Security.Cryptography.Core.h>
#include <winrt/Windows.Storage.Streams.h>
#include <iostream>
using namespace launcher;
namespace {
// Compute a reference signature independently from the synthetic fixture, using WinRT.
std::wstring testSignature(const std::wstring& testKey) {
    using namespace winrt::Windows::Security::Cryptography;
    using namespace winrt::Windows::Security::Cryptography::Core;
    auto bytes = [](const std::wstring& text) {
        return CryptographicBuffer::ConvertStringToBinary(text, BinaryStringEncoding::Utf8);
    };
    auto mac = MacAlgorithmProvider::OpenAlgorithm(MacAlgorithmNames::HmacSha256());
    auto key = mac.CreateKey(bytes(testKey));
    auto message = bytes(L"POST\n/v2/auth\nqWKXDVtQw7Zbi3mye5ORVg==\napplication/json\n"
                         L"Wed, 21 Oct 2015 07:28:00 GMT");
    return std::wstring(CryptographicBuffer::EncodeToBase64String(CryptographicEngine::Sign(key, message)));
}
} // namespace
int main() try {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    using namespace winrt::Windows::Data::Json;
    profile::Routes routing;
    using List = std::vector<Engine>;
    if (!routing.sources(true, false).empty() || routing.sources(false, false) != List{Engine::Memory})
        return 21;
    for (DWORD i = 0; i < 64; ++i) {
        routing.bits = i;
        if (routing.sources(false, true) != List{Engine::Opus} || !routing.sources(true, true).empty())
            return 22;
        for (bool word : {true, false}) {
            auto sources = routing.sources(word, false);
            for (auto e : profile::cloud) {
                bool expected = (i & (1u << (int(e) + (word ? 3 : 0)))) != 0;
                if ((std::count(sources.begin(), sources.end(), e) == 1) != expected)
                    return 23;
                routing.set(e, word, !expected);
                if (routing.enabled(e, word) == expected)
                    return 24;
                routing.set(e, word, expected);
                if (routing.bits != i)
                    return 25;
            }
        }
    }
    profile::Account mail{L"", L"a+b@example.org"},
        cf{L"test-key-123456", L"0123456789abcdefABCDEF0123456789"},
        lara{L"test-secret-1234", L"test-key-id"};
    if (!mail.valid(Engine::Memory) || !cf.valid(Engine::Cloudflare) || !lara.valid(Engine::Lara) ||
        profile::Account{L"bad\r\nHeader", cf.id}.valid(Engine::Cloudflare) ||
        profile::Account{cf.key, L"../bad"}.valid(Engine::Cloudflare))
        return 1;
    for (auto bad : {L"", L"@x.com", L"bad\r\naddress", L"x@localhost", L"x@.org", L"a@@b.org", L"a@b.c.",
                     L"a b@example.net"})
        if (profile::Account{L"", bad}.valid(Engine::Memory))
            return 26;
    auto anonymous = translate::prepare(Engine::Memory, {}, L"a & b", {});
    auto identified = translate::prepare(Engine::Memory, {}, L"a & b", mail);
    if (anonymous.path != L"/get?langpair=en%7Cru&q=a%20%26%20b" ||
        identified.path != anonymous.path + L"&de=a%2Bb%40example.org")
        return 27;
    std::wstring text = L"Hello, \"traveller\"!\nNext";
    auto workers = translate::prepare(Engine::Cloudflare, {}, text, cf);
    auto req = JsonObject::Parse(winrt::to_hstring(workers.body));
    if (workers.path != L"/client/v4/accounts/" + cf.id + L"/ai/run/@cf/meta/m2m100-1.2b" ||
        workers.headers.find(L"Authorization: Bearer " + cf.key) == std::wstring::npos ||
        req.GetNamedString(L"text") != text || req.GetNamedString(L"source_lang") != L"en" ||
        req.GetNamedString(L"target_lang") != L"ru" ||
        translate::decode(Engine::Cloudflare, text,
                          LR"({"result":{"translated_text":"Тест"},"success":true})") != L"Тест")
        return 2;
    auto auth = translate::laraAuth(lara, L"Wed, 21 Oct 2015 07:28:00 GMT");
    if (auth.path != L"/v2/auth" || auth.body != R"({"id":"test-key-id"})" ||
        auth.headers.find(L"Content-MD5: qWKXDVtQw7Zbi3mye5ORVg==") == std::wstring::npos ||
        auth.headers.find(L"Authorization: Lara:" + testSignature(lara.key) + L"\r\n") ==
            std::wstring::npos ||
        auth.headers.find(lara.key) != std::wstring::npos)
        return 28;
    auto translation = translate::prepare(Engine::Lara, {}, text, lara, L"test-token");
    auto payload = JsonObject::Parse(winrt::to_hstring(translation.body));
    if (translation.path != L"/v2/translate" ||
        translation.headers.find(L"Bearer test-token") == std::wstring::npos ||
        translation.headers.find(lara.key) != std::wstring::npos || payload.GetNamedString(L"q") != text ||
        payload.GetNamedString(L"source") != L"en" || payload.GetNamedString(L"target") != L"ru" ||
        translate::decode(Engine::Lara, text, LR"({"translation":"Тест"})") != L"Тест" ||
        translate::decode(Engine::Lara, text, L"{}\n{\"translation\":\"Привет\"}\r\n") != L"Привет")
        return 3;
    for (auto e : {Engine::Cloudflare, Engine::Lara}) {
        try {
            translate::prepare(e, {}, text, {});
            return 4;
        } catch (translate::Error const&) {
        }
        try {
            translate::decode(e, text, L"{}");
            return 5;
        } catch (translate::Error const&) {
        }
    }
    try {
        translate::prepare(Engine::Lara, {}, text, lara, L"bad\r\nHeader");
        return 29;
    } catch (translate::Error const&) {
    }
    auto temp =
        config::executable().parent_path() / (L"profile-fixture-" + std::to_wstring(GetCurrentProcessId()));
    profile::Store store(temp);
    for (auto e : profile::cloud) {
        auto data = e == Engine::Memory ? mail : e == Engine::Cloudflare ? cf : lara;
        if (!store.save(e, data) || store.account(e).key != data.key || store.account(e).id != data.id)
            return 6;
    }
    for (auto e : profile::cloud)
        if (!store.account(e).valid(e) || !store.forget(e) || store.account(e).valid(e))
            return 7;
    for (int i = 0; i < 101; ++i) {
        if (!store.append({L"Word " + std::to_wstring(i), L"Значение", L"Словарь", L""}))
            return 8;
    }
    if (!store.append({L"Word 77", L"Семь", L"Словарь", L""}))
        return 9;
    Runtime runtime;
    Panel pane;
    pane.rows = store.history();
    if (pane.rows.size() != 100 || pane.rows[0].translation != L"Семь" ||
        pane.rows.back().original != L"Word 1")
        return 10;
    if (!store.clear() || !store.history().empty())
        return 11;
    std::filesystem::remove(temp);
    pane.filter(L"семЬ");
    if (pane.filtered.size() != 1)
        return 12;
    pane.filter(L"wOrD");
    if (pane.filtered.size() != 100)
        return 13;
    if (!models::runtime())
        return 14;
    Gdiplus::Bitmap bitmap(Panel::W, Panel::H, PixelFormat32bppRGB);
    Painter p(bitmap);
    if (std::wstring_view(config::title) != L"SnapLex" || p.width(config::title, 27, Weight::Bold) > 142 ||
        p.width(config::title, 20, Weight::Bold) > 110)
        return 42;
    for (auto page : {History, Detail, Providers, Neural}) {
        pane.page = page;
        for (auto e : profile::cloud) {
            pane.saved = true;
            pane.allowed = true;
            pane.provider = e;
            pane.draw(p);
            if (page == Providers) {
                auto has = [&](int id) {
                    return std::any_of(pane.targets.begin(), pane.targets.end(),
                                       [&](auto& t) { return t.second == id; });
                };
                if (!has(Words) || !has(Phrases) || !has(Forget) || !has(Reset) || !has(Choose) ||
                    has(Email) != (e == Engine::Memory))
                    return 30;
            }
            for (auto [b, id] : pane.targets)
                if (pane.hit(b.cx(), b.cy()) != id || b.x < 0 || b.y < 0 || b.right() > pane.W ||
                    b.bottom() > pane.H)
                    return 15;
            if (pane.hit(90, 520) != Capture || pane.hit(50, 175) != History)
                return 16;
        }
    }
    pane.page = Neural;
    pane.draw(p);
    for (int i = 0; i < models::modelCount; i++) {
        if (pane.hit(760, 240 + i * 111) != ModelAction + i ||
            pane.hit(374, 267 + i * 111) != ModelInfo + i)
            return 31;
        auto& m = models::catalog[i];
        const auto& perf = m.estimates;
        if (p.width(m.description, 14) > 188)
            return 33;
        for (auto t : {perf.workingMB, perf.phraseMs})
            if (t.low <= 0 || t.high <= t.low || p.width(Panel::range(t, L" МБ"), 17, Weight::Medium) > 170)
                return 34;
        auto summary =
            std::to_wstring(m.megabytes()) + L" МБ   ·   ОЗУ " + Panel::range(perf.workingMB, L" МБ");
        if (p.width(summary, 13) > 188)
            return 39;
    }
    auto validTargets = [&] {
        for (auto [b, id] : pane.targets)
            if (pane.hit(b.cx(), b.cy()) != id || b.x < 0 || b.y < 0 || b.right() > pane.W ||
                b.bottom() > pane.H)
                return false;
        return true;
    };
    for (int i = 0; i < models::modelCount; ++i) {
        pane.toggleModelInfo(i);
        if (pane.expandedModel != i || !pane.targets.empty())
            return 35;
        pane.draw(p);
        int cy = 228 + 85 * i;
        if (!validTargets() || pane.hit(534, cy) != ModelInfo + i || pane.hit(760, cy) != ModelAction + i ||
            pane.hit(760, cy + 68) != None)
            return 36;
    }
    pane.toggleModelInfo(2);
    if (pane.expandedModel != -1)
        return 37;
    pane.installed = {models::Status::Installed, models::Status::Installed, models::Status::Absent};
    pane.downloading = 2;
    pane.local = true;
    pane.active = models::Kind::Small;
    pane.draw(p);
    if (pane.hit(635, 240) != ModelAction || pane.hit(784, 240) != ModelDelete ||
        pane.hit(637, 351) != ModelAction + 1 || pane.hit(760, 462) != CancelDownload)
        return 32;
    for (int i = 0; i < models::modelCount; ++i) {
        pane.toggleModelInfo(i);
        pane.draw(p);
        if (!validTargets() || pane.hit(635, 228) != ModelAction || pane.hit(784, 228) != ModelDelete ||
            pane.hit(760, i == 2 ? 398 : 476) != CancelDownload || pane.active != models::Kind::Small ||
            pane.downloading != 2)
            return 38;
    }
    pane.downloading = -1;
    pane.toggleModelInfo(0);
    pane.draw(p);
    if (!validTargets() || pane.hit(635, 228) != ModelAction || pane.hit(784, 228) != ModelDelete)
        return 40;
    pane.installed[0] = models::Status::Absent;
    pane.draw(p);
    if (!validTargets() || pane.hit(767, 140) != DisableMissing || pane.hit(760, 228) != ModelAction)
        return 41;
    return 0;
} catch (...) {
    return 20;
}
