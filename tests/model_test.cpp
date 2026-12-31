#include "translate.h"
#include <iostream>
#include <fstream>
#include <winrt/base.h>
#include <chrono>
#include <psapi.h>
using namespace models;
namespace {
// Keep measurements outside the launcher and the user's model library. A new
// process per sample also resets the peak working set and the inference runtime.
PROCESS_MEMORY_COUNTERS memory() {
    PROCESS_MEMORY_COUNTERS value{sizeof value};
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &value, sizeof value))
        throw std::runtime_error("GetProcessMemoryInfo");
    return value;
}
int sample(const Library& library, const Model& model) {
    using Clock = std::chrono::steady_clock;
    translate::Session session;
    auto before = memory().WorkingSetSize;
    auto start = Clock::now();
    session.load(model, library);
    auto elapsed = [](auto t) {
        return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t).count();
    };
    auto run = [&](const wchar_t* text) {
        auto t = Clock::now();
        auto value = session.run({}, text, [] { return false; }, profile::Engine::Opus);
        if (value.find_first_of(L"аеои") == value.npos)
            throw std::runtime_error("translation");
        return elapsed(t);
    };
    run(L"Open your inventory and equip the shield.");
    auto first = elapsed(start);
    std::cout << winrt::to_string(model.slug) << " first_ms=" << first << " next_ms=";
    for (auto text : {L"They gave up before sunset.", L"I have to get back to work.",
                      L"The bank approved my loan.", L"Please check your connection and try again.",
                      L"You have reached the next level.", L"The door is locked from the inside.",
                      L"Your progress has been saved.", L"Find the missing key near the bridge."})
        std::cout << run(text) << ',';
    std::cout << " paragraph_ms=";
    for (auto text :
         {L"Before you enter the castle, make sure you have enough supplies for the journey. "
          L"The road through the forest can be dangerous after the sun goes down.",
          L"If you want to save this article for later, click the small icon next to the title. "
          L"You can find all saved articles in your personal library."})
        std::cout << run(text) << ',';
    auto after = memory();
    std::cout << " additional_MB=" << (after.WorkingSetSize - before) / 1000000
              << " peak_additional_MB=" << (after.PeakWorkingSetSize - before) / 1000000 << std::endl;
    return 0;
}
int benchmark(const fs::path& root, const Model& model) {
    auto exe = config::executable();
    for (int i = 0; i < 5; ++i) {
        std::wstring args =
            L"\"" + exe.wstring() + L"\" --measure \"" + root.wstring() + L"\" " + model.slug;
        PROCESS_INFORMATION process{};
        STARTUPINFOW startup{sizeof startup};
        if (!CreateProcessW(exe.c_str(), args.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &startup,
                            &process))
            return 21;
        CloseHandle(process.hThread);
        WaitForSingleObject(process.hProcess, INFINITE);
        DWORD code = 1;
        GetExitCodeProcess(process.hProcess, &code);
        CloseHandle(process.hProcess);
        if (code != 0)
            return 22;
    }
    return 0;
}
int lifecycle(const Library& library, const Model& spec) {
    constexpr File files[] = {
        {L"model.bin", 3, "BA7816BF8F01CFEA414140DE5DAE2223B00361A396177A9CB410FF61F20015AD"}};
    auto stub = spec;
    stub.files = files;
    if (library.state(stub) != Status::Absent)
        return 1;
    auto feed = [](const Model&, const File&, const Write& write) {
        const BYTE data[] = {'a', 'b', 'c'};
        write({data, 1});
        write({data + 1, 2});
    };
    std::stop_source cancel;
    try {
        library.install(stub, cancel.get_token(), [&](uint64_t) { cancel.request_stop(); }, feed);
        return 2;
    } catch (const Error&) {
    }
    if (library.state(stub) != Status::Absent || fs::exists(library.path(stub).wstring() + L".part"))
        return 3;
    try {
        library.install(stub, {}, {}, [](const Model&, const File&, const Write& write) {
            const BYTE bad[] = {'a', 'b', 'd'};
            write(bad);
        });
        return 4;
    } catch (const Error&) {
    }
    if (library.state(stub) != Status::Absent)
        return 5;
    uint64_t amount = 0;
    library.install(stub, {}, [&](uint64_t n) { amount = n; }, feed);
    if (amount != 3 || library.state(stub) != Status::Installed)
        return 6;
    auto legacy = library.path(stub) / L"usage-v1.bin";
    std::ofstream(legacy) << "0.5.2";
    std::ofstream(library.path(stub) / L"model.bin") << "a";
    if (library.state(stub) != Status::Incomplete)
        return 7;
    library.install(stub, {}, {}, feed);
    if (library.state(stub) != Status::Installed || fs::exists(legacy))
        return 8;
    auto other = library.path(stub) / L"other.txt";
    std::ofstream(other) << "keep";
    std::ofstream(legacy) << "0.5.2";
    if (!library.erase(stub) || !fs::exists(other) || library.state(stub) != Status::Absent ||
        fs::exists(legacy))
        return 9;
    fs::remove(other);
    fs::remove(library.path(stub));
    return 0;
}
int realTest(const Library& library, const Model& model, bool measure) {
    std::cout << winrt::to_string(model.name) << " " << model.megabytes() << " MB" << std::endl;
    int last = -1;
    library.install(model, {}, [&](uint64_t n) {
        int part = int(n * 4 / model.bytes());
        if (part != last) {
            last = part;
            std::cout << 25 * part << "% " << std::flush;
        }
    });
    if (library.state(model) != Status::Installed)
        return 10;
    if (measure) {
        std::cout << std::endl;
        return benchmark(library.path(model).parent_path(), model);
    }
    translate::Session session;
    session.load(model, library);
    if (!session.run({}, L"Skip me.", [] { return true; }, profile::Engine::Opus).empty())
        return 31;
    for (auto text : {L"They gave up before sunset.", L"Open your inventory and equip the shield.",
                      L"The bank approved my loan.",
                      L"If you are reading this article, remember to save it in your library."}) {
        auto value = session.run({}, text, [] { return false; }, profile::Engine::Opus);
        std::cout << winrt::to_string(value) << std::endl;
        if (value.find_first_of(L"аеои") == value.npos)
            return 11;
    }
    if (fs::exists(library.path(model) / L"usage-v1.bin") ||
        fs::exists(library.path(model) / L"usage-v1.tmp"))
        return 32;
    return 0;
}
} // namespace
int wmain(int argc, wchar_t** argv) try {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    if (argc == 4 && std::wstring_view(argv[1]) == L"--measure") {
        for (auto& model : catalog)
            if (std::wstring_view(argv[3]) == model.slug)
                return sample(Library(argv[2]), model);
        return 23;
    }
    const bool measure = argc > 1 && std::wstring_view(argv[1]) == L"--benchmark";
    auto dir =
        config::executable().parent_path() / (L"tmp-models-" + std::to_wstring(GetCurrentProcessId()));
    if (!fs::create_directory(dir))
        return 12;
    Library library(dir);
    if (!runtime() || lookup(Kind::None))
        return 13;
    int result = 0;
    for (auto& model : catalog) {
        if (lookup(model.kind) != &model || model.bytes() < 70000000)
            return 14;
        for (auto& file : model.files)
            if (strlen(file.sha256) != 64)
                return 15;
        if ((result = lifecycle(library, model)))
            break;
        if ((measure && (argc == 2 || std::wstring_view(argv[2]) == model.slug)) ||
            (argc > 1 &&
             (std::wstring_view(argv[1]) == L"--live" || std::wstring_view(argv[1]) == model.slug))) {
            try {
                result = realTest(library, model, measure);
            } catch (translate::Error const& e) {
                std::cerr << winrt::to_string(e.message) << std::endl;
                result = 16;
            } catch (Error const& e) {
                std::cerr << winrt::to_string(e.message) << std::endl;
                result = 17;
            }
            if (!library.erase(model) || library.state(model) != Status::Absent)
                return 18;
            if (result)
                break;
        }
    }
    fs::remove(dir);
    return result;
} catch (Error const& e) {
    std::cerr << winrt::to_string(e.message) << std::endl;
    return 19;
} catch (...) {
    return 20;
}
