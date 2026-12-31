#pragma once
#include <functional>
#include <vector>
#include <string>
#include <string_view>
#include "profile.h"
#include <memory>
namespace translate {
using profile::Engine;
struct Pair {
    std::wstring source = L"en", target = L"ru";
};
struct Error {
    std::wstring message;
};
std::vector<std::wstring> split(std::wstring_view input);
std::wstring parse(std::wstring_view source, std::wstring_view json);
struct Request {
    std::wstring path, headers;
    std::string body;
};
Request laraAuth(const profile::Account& account, const std::wstring& date);
Request prepare(Engine engine, const Pair& pair, const std::wstring& text, const profile::Account& account,
                std::wstring_view laraToken = {});
std::wstring decode(Engine engine, std::wstring_view source, std::wstring_view json);
class Opus;
class Session {
    std::shared_ptr<Opus> model;
    profile::Account authenticated;
    std::wstring token;

  public:
    void load(const models::Model& spec, const models::Library& library);
    std::wstring run(const Pair& pair, const std::wstring& text, const std::function<bool()>& cancelled,
                     Engine engine = Engine::Memory, bool withEmail = false);
};
} // namespace translate
