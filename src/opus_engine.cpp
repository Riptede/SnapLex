// Isolate the inference runtime (dynamic CRT) from the small, statically linked UI.
#include <ctranslate2/translator.h>
#include <sentencepiece_processor.h>
#include <fstream>
#include <filesystem>
#include <windows.h>
#include <objbase.h>
#include "models.h"

namespace {
namespace ct = ctranslate2;
namespace fs = std::filesystem;

// MSVC narrow paths may not represent the directory containing a portable install.
struct Reader final : ct::models::ModelReader {
    fs::path dir;
    explicit Reader(const wchar_t* folder) : dir(folder) {}
    std::string get_model_id() const override { return dir.filename().string(); }
    std::unique_ptr<std::istream> get_file(const std::string& name, bool binary) override {
        auto input = std::make_unique<std::ifstream>(dir / name, binary ? std::ios::binary : std::ios::in);
        if (!*input)
            return {};
        return input;
    }
};
struct Engine {
    sentencepiece::SentencePieceProcessor source, target;
    std::unique_ptr<ct::Translator> translator;
    models::Kind kind;
    Engine(const wchar_t* folder, models::Kind id) : kind(id) {
        auto reader = std::make_shared<Reader>(folder);
        auto load = [&](auto& sp, const char* file) {
            auto stream = reader->get_file(file, true);
            if (!stream ||
                !sp.LoadFromSerializedProto(std::string(std::istreambuf_iterator<char>(*stream), {})).ok())
                throw std::runtime_error("SentencePiece");
        };
        load(source, kind == models::Kind::Quick ? "src.spm.model" : "source.spm");
        load(target, kind == models::Kind::Quick ? "tgt.spm.model" : "target.spm");
        ct::models::ModelLoader loader(reader);
        loader.compute_type = ct::ComputeType::INT8;
        ct::ReplicaPoolConfig config;
        config.num_threads_per_replica = 3;
        translator = std::make_unique<ct::Translator>(loader, config);
    }
    std::string run(const char* text) {
        std::vector<std::string> tokens;
        if (!source.Encode(text, &tokens).ok() || tokens.empty())
            return {};
        if (kind == models::Kind::Big)
            tokens.insert(tokens.begin(), ">>rus<<");
        tokens.emplace_back("</s>");
        ct::TranslationOptions options;
        options.max_input_length = 0;
        options.max_decoding_length = std::min<size_t>(510, tokens.size() * 3 + 20);
        auto batch = translator->translate_batch({tokens}, options);
        std::string decoded;
        if (!target.Decode(batch.at(0).hypotheses.at(0), &decoded).ok())
            return {};
        return decoded;
    }
};
} // namespace
extern "C" __declspec(dllexport) void* modelCreate(const wchar_t* folder, models::Kind kind) noexcept try {
    return new Engine(folder, kind);
} catch (...) {
    return nullptr;
}
extern "C" __declspec(dllexport) void opusClose(void* engine) noexcept {
    delete static_cast<Engine*>(engine);
}
extern "C" __declspec(dllexport) char* opusTranslate(void* engine, const char* text) noexcept try {
    auto out = static_cast<Engine*>(engine)->run(text);
    if (out.empty())
        return nullptr;
    auto result = static_cast<char*>(CoTaskMemAlloc(out.size() + 1));
    if (result)
        memcpy(result, out.c_str(), out.size() + 1);
    return result;
} catch (...) {
    return nullptr;
}
