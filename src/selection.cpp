#include "selection.h"
#include <algorithm>
#include <cmath>
namespace screen {
namespace {
bool stop(const std::wstring& word) {
    auto last = word.find_last_not_of(L"\"')]}”");
    return last != word.npos && wcschr(L".!?", word[last]) && word != L"Mr." && word != L"Dr." &&
           word != L"Mrs.";
}
std::wstring join(const Words& words, bool paragraphs) {
    std::wstring text;
    const Word* prev = nullptr;
    for (auto& w : words) {
        if (prev) {
            if (paragraphs && w.line != prev->line &&
                (stop(prev->text) || w.box.top - prev->box.bottom > prev->box.bottom - prev->box.top))
                text += L'\n';
            else if (text.back() == L'-' && w.line != prev->line)
                text.pop_back();
            else if (!w.text.empty() && !wcschr(L",.!?:;", w.text.front()))
                text += L' ';
        }
        text += w.text;
        prev = &w;
    }
    return text;
}
struct Row {
    int begin, end;
    RECT box;
};
std::vector<Row> rows(const Words& words) {
    std::vector<Row> result;
    for (int i = 0; i < int(words.size()); ++i) {
        auto& w = words[i];
        if (!i || w.line != words[i - 1].line ||
            w.box.left - words[i - 1].box.right > std::max(26L, (w.box.bottom - w.box.top) * 2)) {
            result.push_back({i, i + 1, w.box});
        } else {
            auto& row = result.back();
            row.end = i + 1;
            UnionRect(&row.box, &row.box, &w.box);
        }
    }
    return result;
}
bool adjacentRows(const Row& a, const Row& b) {
    LONG h = std::max(a.box.bottom - a.box.top, b.box.bottom - b.box.top);
    auto gap = b.box.top - a.box.bottom;
    return gap >= -h / 3 && gap <= h &&
           (abs(a.box.left - b.box.left) <= h * 2 ||
            abs((a.box.left + a.box.right) - (b.box.left + b.box.right)) <= h * 3);
}
Words read(const Frame& shot, RECT r, bool retry = false) {
    int z = ((retry || (r.bottom - r.top < 55)) && r.right - r.left <= 1800 && r.bottom - r.top <= 1800)
                ? 2
                : 1;
    Words result;
    int offset = 0;
    for (LONG top = r.top; top < r.bottom; top += 3600)
        for (LONG left = r.left; left < r.right; left += 3600) {
            RECT part{left, top, std::min(left + 3600, r.right), std::min(top + 3600, r.bottom)};
            auto words = recognize(shot.pixels.data(), shot.width() * 4, part, z, retry);
            for (auto& w : words) {
                w.line += offset;
                result.push_back(std::move(w));
            }
            if (!result.empty())
                offset = result.back().line + 1;
        }
    return result;
}
} // namespace
Selection sentence(const Words& words, POINT p) {
    int index = -1;
    LONG distance = 9;
    for (int i = 0; i < int(words.size()); ++i) {
        auto& b = words[i].box;
        auto d = std::max({b.left - p.x, p.x - b.right, 0L}) + std::max({b.top - p.y, p.y - b.bottom, 0L});
        if (d < distance) {
            index = i;
            distance = d;
        }
    }
    if (index < 0)
        return {};
    auto lines = rows(words);
    int row = 0;
    while (lines[row].end <= index)
        ++row;
    int a = row, b = row;
    while (a > 0 && row - a < 4 && adjacentRows(lines[a - 1], lines[a]) &&
           !stop(words[lines[a - 1].end - 1].text))
        --a;
    while (b + 1 < int(lines.size()) && b - row < 4 && adjacentRows(lines[b], lines[b + 1]) &&
           !stop(words[lines[b].end - 1].text))
        ++b;
    int first = index, last = index;
    while (first > lines[a].begin && !stop(words[first - 1].text))
        --first;
    while (last + 1 < lines[b].end && !stop(words[last].text))
        ++last;
    Selection s;
    s.words.assign(words.begin() + first, words.begin() + last + 1);
    s.focus = index - first;
    s.text = join(s.words, false);
    return s;
}
Selection selectWord(const Frame& shot, POINT p, Words& cache, RECT& known) {
    RECT screen = shot.local();
    if (PtInRect(&known, p)) {
        auto found = sentence(cache, p);
        if (found.focus >= 0)
            return found;
    }
    RECT around{p.x - 510, p.y - 132, p.x + 510, p.y + 132};
    IntersectRect(&known, &screen, &around);
    cache = read(shot, known);
    auto found = sentence(cache, p);
    if (found.focus < 0) {
        cache = read(shot, known, true);
        found = sentence(cache, p);
    }
    if (found.focus >= 0) {
        for (auto& w : found.words) {
            if ((known.left > 0 && w.box.left - known.left < 48) ||
                (known.right < screen.right && known.right - w.box.right < 48) ||
                (known.top > 0 && w.box.top - known.top < 18) ||
                (known.bottom < screen.bottom && known.bottom - w.box.bottom < 18)) {
                RECT expanded{p.x - 1630, p.y - 320, p.x + 1630, p.y + 320};
                IntersectRect(&known, &expanded, &screen);
                cache = read(shot, known);
                auto next = sentence(cache, p);
                if (next.focus >= 0)
                    return next;
                break;
            }
        }
    }
    return found;
}
Selection selectRegion(const Frame& shot, RECT region) {
    RECT clip{}, bounds = shot.local();
    if (!IntersectRect(&clip, &bounds, &region))
        return {};
    Selection result;
    result.words = read(shot, clip);
    if (result.words.empty())
        result.words = read(shot, clip, true);
    result.text = join(result.words, true);
    return result;
}
} // namespace screen
