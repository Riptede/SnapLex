#include "jobs.h"
#include <winrt/base.h>
#include <atomic>
#include <array>
#include <deque>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <thread>
#include <unordered_map>
namespace screen {
struct Jobs::State {
    HWND target{};
    std::shared_ptr<Frame> frame;
    std::mutex mutex;
    std::condition_variable wake;
    std::atomic<unsigned> serial{0};
    bool closed = false;
    struct Worker {
        std::optional<Query> pending;
        bool started = false;
        std::unordered_map<std::wstring, std::wstring> cache;
        translate::Session session;
    };
    // Slot zero is reserved for OCR. Each worker owns its session and bounded cache.
    std::array<Worker, 2 + size_t(profile::Engine::Opus)> workers;
    std::deque<std::unique_ptr<Reply>> ready;
    Runner run;
    Words words;
    RECT known{};
    void reset() {
        ++serial;
        for (auto& worker : workers)
            worker.pending.reset();
        ready.clear();
    }
    void enqueue(const std::shared_ptr<State>& self, Query q) {
        size_t slot = q.mode == Mode::Translate ? 1 + size_t(q.engine) : 0;
        auto& worker = workers.at(slot);
        if (!worker.started) {
            std::thread([self, slot] { self->loop(slot); }).detach();
            worker.started = true;
        }
        worker.pending = std::move(q);
    }
    void process(Worker& worker, const Query& q, Reply& reply, unsigned id) {
        if (q.mode == Mode::Translate) {
            auto cancelled = [&] { return serial != id; };
            if (cancelled())
                return;
            auto& cache = worker.cache;
            if (auto hit = cache.find(q.text); hit != cache.end())
                reply.translated = hit->second;
            else {
                reply.translated = run ? run(q, cancelled)
                                       : worker.session.run({}, q.text, cancelled, q.engine, q.withEmail);
                if (!cancelled() && !reply.translated.empty()) {
                    if (cache.size() >= 32)
                        cache.clear();
                    cache.emplace(q.text, reply.translated);
                }
            }
            return;
        }
        auto& s = reply.selection;
        if (q.mode == Mode::Area)
            s = selectRegion(*frame, q.box);
        else
            s = selectWord(*frame, q.at, words, known);
        if (s.words.empty()) {
            reply.error = L"Текст не найден. Выделите строку вместе с небольшими полями.";
            return;
        }
        if (q.mode == Mode::Word) {
            try {
                reply.entries = dict::lookup(s);
            } catch (...) {
                reply.error = L"Не удалось открыть en-ru.db. Проверьте папку приложения.";
            }
        }
    }
    void loop(size_t slot) {
        auto& worker = workers[slot];
        auto& pending = worker.pending;
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        for (;;) {
            std::unique_lock lock(mutex);
            wake.wait(lock, [&] { return closed || pending.has_value(); });
            if (closed)
                return;
            auto request = std::move(*pending);
            pending.reset();
            unsigned id = serial;
            lock.unlock();
            auto result = std::make_unique<Reply>();
            try {
                result->engine = request.engine;
                process(worker, request, *result, id);
            } catch (translate::Error const& e) {
                result->error = e.message;
            } catch (...) {
                result->error = request.mode == Mode::Translate
                                    ? L"Не удалось получить перевод. Повторите запрос."
                                    : L"Не удалось распознать текст. Проверьте, установлен ли английский "
                                      L"пакет OCR для Windows.";
            }
            lock.lock();
            if (id == serial && !closed) {
                ready.push_back(std::move(result));
                PostMessageW(target, response, 0, 0);
            }
        }
    }
};
Jobs::Jobs(HWND target, std::shared_ptr<Frame> frame, Runner run) : state(std::make_shared<State>()) {
    state->target = target;
    state->frame = std::move(frame);
    // The view is a separate, short-lived process. Closing it must not wait for WinHTTP.
    state->run = std::move(run);
}
Jobs::~Jobs() {
    std::lock_guard lock(state->mutex);
    ++state->serial;
    state->closed = true;
    state->wake.notify_all();
}
void Jobs::submit(Query request) {
    std::lock_guard lock(state->mutex);
    state->reset();
    state->enqueue(state, std::move(request));
    state->wake.notify_all();
}
void Jobs::translate(const std::wstring& text, const std::vector<profile::Engine>& sources,
                     bool withEmail) {
    std::lock_guard lock(state->mutex);
    state->reset();
    for (auto e : sources)
        state->enqueue(state,
                       {Mode::Translate, {}, {}, text, e, withEmail && e == profile::Engine::Memory});
    state->wake.notify_all();
}
void Jobs::cancel() {
    std::lock_guard lock(state->mutex);
    state->reset();
}
std::unique_ptr<Reply> Jobs::receive() {
    std::lock_guard lock(state->mutex);
    if (state->ready.empty())
        return {};
    auto reply = std::move(state->ready.front());
    state->ready.pop_front();
    return reply;
}
} // namespace screen
