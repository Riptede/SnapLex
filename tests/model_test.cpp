#include "translate.h"
#include <iostream>
#include <fstream>
#include <winrt/base.h>
using namespace models;
namespace {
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
    std::ofstream(library.path(stub) / L"model.bin") << "a";
    if (library.state(stub) != Status::Incomplete)
        return 7;
    library.install(stub, {}, {}, feed);
    if (library.state(stub) != Status::Installed)
        return 8;
    auto other = library.path(stub) / L"other.txt";
    std::ofstream(other) << "keep";
    if (!library.erase(stub) || !fs::exists(other) || library.state(stub) != Status::Absent)
        return 9;
    fs::remove(other);
    fs::remove(library.path(stub));
    return 0;
}
int realTest(const Library& library, const Model& model) {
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
    translate::Session session;
    session.load(model, library);
    for (auto text : {L"They gave up before sunset.", L"Open your inventory and equip the shield.",
                      L"The bank approved my loan."}) {
        auto value = session.run({}, text, [] { return false; }, profile::Engine::Opus);
        std::cout << winrt::to_string(value) << std::endl;
        if (value.find_first_of(L"аеои") == value.npos)
            return 11;
    }
    return 0;
}
} // namespace
int wmain(int argc, wchar_t** argv) try {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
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
        if (argc > 1 &&
            (std::wstring_view(argv[1]) == L"--live" || std::wstring_view(argv[1]) == model.slug)) {
            try {
                result = realTest(library, model);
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
