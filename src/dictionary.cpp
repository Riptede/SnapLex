#include "dictionary.h"
#include "config.h"
#include <winsqlite/winsqlite3.h>
#include <memory>
#include <set>
#include <winrt/base.h>
#include <stdexcept>
namespace dict {
namespace {
std::wstring normalize(std::wstring s) {
    for (auto& c : s) {
        if (c >= L'A' && c <= L'Z')
            c += 32;
        if (c == L'’')
            c = L'\'';
    }
    auto first = s.find_first_of(L"abcdefghijklmnopqrstuvwxyz0123456789");
    if (first == s.npos)
        return {};
    auto last = s.find_last_of(L"abcdefghijklmnopqrstuvwxyz0123456789");
    return s.substr(first, last - first + 1);
}
class Database {
    std::unique_ptr<sqlite3, decltype(&sqlite3_close)> db{nullptr, sqlite3_close};

  public:
    Database() {
        auto path = config::executable().parent_path() / L"en-ru.db";
        sqlite3* handle = nullptr;
        auto status = sqlite3_open_v2(winrt::to_string(path.wstring()).c_str(), &handle,
                                      SQLITE_OPEN_READONLY, nullptr);
        db.reset(handle);
        if (status != SQLITE_OK)
            throw std::runtime_error("dictionary missing");
    }
    std::vector<std::wstring> query(const char* sql, const std::wstring& key) {
        sqlite3_stmt* statement{};
        if (sqlite3_prepare_v2(db.get(), sql, -1, &statement, nullptr) != SQLITE_OK)
            throw std::runtime_error("invalid database");
        std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> guard(statement, sqlite3_finalize);
        sqlite3_bind_text16(statement, 1, key.c_str(), -1, SQLITE_STATIC);
        std::vector<std::wstring> result;
        while (sqlite3_step(statement) == SQLITE_ROW) {
            if (auto p = sqlite3_column_text16(statement, 0))
                result.emplace_back(static_cast<const wchar_t*>(p));
        }
        return result;
    }
    std::wstring get(const std::wstring& key) {
        auto rows = query("SELECT meanings FROM entries WHERE term=?", key);
        return rows.empty() ? L"" : rows.front();
    }
    std::vector<std::wstring> forms(const std::wstring& key) {
        auto keys = query("SELECT lemma FROM forms WHERE form=? LIMIT 5", key);
        keys.insert(keys.begin(), key);
        return keys;
    }
};
} // namespace
Result lookup(const screen::Selection& s, const translate::Pair& pair) {
    if (pair.source != L"en" || pair.target != L"ru" || s.focus < 0)
        return {};
    Database db;
    int n = int(s.words.size()), at = s.focus;
    std::vector<std::wstring> tokens;
    for (auto& w : s.words)
        tokens.push_back(normalize(w.text));
    Result result;
    result.word = {tokens[at], L"", at, at + 1};
    for (auto& form : db.forms(tokens[at])) {
        auto meaning = db.get(form);
        if (!meaning.empty()) {
            result.word = {form, meaning, at, at + 1};
            break;
        }
    }
    for (int len = std::min(n, 7); len >= 2; --len) {
        for (int i = std::max(0, at - len + 1); i <= at && i + len <= n; ++i) {
            std::wstring tail;
            bool valid = true;
            for (int j = i + 1; j < i + len; ++j) {
                auto& previous = s.words[j - 1].text;
                if (tokens[j].empty() || (!previous.empty() && wcschr(L",;:.!?", previous.back()))) {
                    valid = false;
                    break;
                }
                tail += L" " + tokens[j];
            }
            if (!valid)
                continue;
            for (auto& first : db.forms(tokens[i])) {
                auto phrase = first + tail;
                auto meaning = db.get(phrase);
                if (!meaning.empty()) {
                    result.phrase = {phrase, meaning, i, i + len};
                    return result;
                }
            }
        }
    }
    return result;
}
} // namespace dict
