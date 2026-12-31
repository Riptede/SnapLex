#pragma once
#include "config.h"
#include <array>
#include <span>
#include <functional>
#include <stop_token>

namespace models {
namespace fs = std::filesystem;
// Stable IDs stored in the profile and passed to the native engine. 1 was OPUS-MT Big in 0.4.
enum class Kind : DWORD { None, Big, Small, Quick };
struct File {
    const wchar_t* name;
    uint64_t size;
    const char* sha256;
};
struct Range {
    int low, high;
};
struct Performance {
    Range workingMB, phraseMs;
};
struct Model {
    Kind kind;
    const wchar_t *slug, *name, *description, *repo;
    std::span<const File> files;
    Performance estimates;
    uint64_t bytes() const;
    int megabytes() const { return int((bytes() + 500000) / 1000000); }
};
inline constexpr int modelCount = 3;
extern const std::array<Model, modelCount> catalog;
const Model* lookup(Kind kind);
inline Kind selected() {
    return Kind(config::read(L"Opus"));
}
inline bool choose(Kind kind) {
    return config::save(L"Opus", DWORD(kind));
}
fs::path home();
bool runtime();
enum class Status { Absent, Incomplete, Installed };
struct Error {
    std::wstring message;
};
using Progress = std::function<void(uint64_t)>;
using Write = std::function<void(std::span<const unsigned char>)>;
using Fetch = std::function<void(const Model&, const File&, const Write&)>;
class Library {
    fs::path root;

  public:
    explicit Library(fs::path dir = home()) : root(std::move(dir)) {}
    fs::path path(const Model& model) const;
    Status state(const Model& model) const;
    void install(const Model& model, std::stop_token stop, const Progress& progress,
                 const Fetch& fetch = {}) const;
    bool erase(const Model& model) const;
};
} // namespace models
