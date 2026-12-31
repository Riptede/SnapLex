#pragma once
#include "dictionary.h"
#include <memory>
namespace screen {
enum class Mode { Word, Sentence, Area, Translate };
struct Query {
    Mode mode{};
    POINT at{};
    RECT box{};
    std::wstring text;
    profile::Engine engine{profile::Engine::Memory};
    bool withEmail = false;
};
struct Reply {
    Selection selection;
    dict::Result entries;
    std::wstring translated, error;
    profile::Engine engine{};
};
constexpr UINT response = WM_APP + 20;
// One OCR worker and lazy per-provider workers for this still frame.
class Jobs {
    struct State;
    std::shared_ptr<State> state;

  public:
    using Runner = std::function<std::wstring(const Query&, const std::function<bool()>&)>;
    Jobs(HWND target, std::shared_ptr<Frame> frame, Runner run = {});
    ~Jobs();
    void submit(Query request);
    void translate(const std::wstring& text, const std::vector<profile::Engine>& sources, bool withEmail);
    void cancel();
    std::unique_ptr<Reply> receive();
};
} // namespace screen
