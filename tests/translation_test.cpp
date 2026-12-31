#include "translate.h"
#include <winrt/base.h>
#include <chrono>
#include <iostream>
int wmain(int argc, wchar_t** argv) try {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    auto parts = translate::split(L"Hello. " + std::wstring(249, L'Я') + L"😀\nYou win.");
    if (parts.size() != 4 || parts.front() != L"Hello." || parts.back() != L"You win.")
        return 1;
    for (auto& s : parts)
        if (winrt::to_string(s).size() > 500)
            return 2;
    auto got = translate::parse(
        L"Sit here",
        LR"({"responseStatus":200,"matches":[{"segment":"here","translation":"здесь"},{"segment":"Sit here","translation":"Сядьте здесь"}]})");
    if (got != L"Сядьте здесь")
        return 3;
    try {
        translate::parse(L"x", LR"({"responseStatus":429})");
        return 4;
    } catch (translate::Error const& ex) {
        if (!ex.message.starts_with(L"Лимит"))
            return 5;
    }
    if (argc == 1)
        return 0;
    bool opus = wcscmp(argv[1], L"--opus") == 0;
    translate::Session session;
    if (!opus) {
        auto word = session.run({}, L"gave", [] { return false; });
        if (word.empty())
            return 11;
        std::cout << "gave -> " << winrt::to_string(word) << std::endl;
    }
    for (auto s : {L"Sit on the river bank.", L"The bank approved my loan.", L"They gave up before sunset.",
                   L"We will run out of time.", L"Open your inventory and equip the shield.",
                   L"The door is locked.\nFind the key near the bridge."}) {
        auto start = std::chrono::steady_clock::now();
        auto out = session.run(
            {}, s, [] { return false; }, opus ? translate::Engine::Opus : translate::Engine::Memory);
        if (out.empty() || out.find_first_of(L"аеои") == out.npos)
            return 9;
        if (opus && models::selected() == models::Kind::Big &&
            std::wstring_view(s).starts_with(L"Sit on") && out.find(L"берег") == out.npos)
            return 10;
        std::cout << std::chrono::duration_cast<std::chrono::milliseconds>(
                         std::chrono::steady_clock::now() - start)
                         .count()
                  << " ms  " << winrt::to_string(out) << std::endl;
    }
    return 0;
} catch (translate::Error const& err) {
    std::cerr << winrt::to_string(err.message);
    return 6;
} catch (winrt::hresult_error const& err) {
    std::cerr << winrt::to_string(err.message());
    return 7;
}
