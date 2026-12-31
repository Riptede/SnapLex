#include "models.h"
namespace models {
namespace {
constexpr File small[] = {
    {L"README.md", 2101, "5D836A787072C331D07FDF3518A5F5356A5B492D349E801A2F5C985BFDC52FAC"},
    {L"config.json", 287, "8AEA4E5DF7A25E824BDEB73B97F969C56EF13E1CD6FF74CD64F886311099DAA8"},
    {L"shared_vocabulary.json", 2300269,
     "BF1812383ED402163A2ED1B553E175E7DB96A54ED68B6C15566018FDF945ED99"},
    {L"source.spm", 802781, "16BEBEF1389A0B8AB452772C4E35B9E605E5713F8AC7BAA71CA701394EAA086D"},
    {L"target.spm", 1080169, "745998E51BA5B058E38B7AC7765C25C43ED5C1C39CC92B27163B9B2E323C9D7C"},
    {L"model.bin", 78276475, "F5AE1DA30BCB61E877C549BE8FB5A434193893EB97509CCD0B954465F9A8F80C"}};
constexpr File quick[] = {
    {L"README.md", 673, "D908E2A9309412C53DB926E253DCCBE2C642D1AE031A1ACDC2B6895906BFB107"},
    {L"config.json", 223, "66EDC5D58CEB812A41B4B784497001F815C35400884F40984B19DE29E1BC3D69"},
    {L"source_vocabulary.json", 340412, "31879E77B23566883BD5BF97578DEBF459DB708E92765D021D3E594D7DE285CC"},
    {L"target_vocabulary.json", 994826, "3E909E7F2FBC25AED300A9B1B7E1BF4801E0E008CA9B6C927BC77685E5E681F7"},
    {L"src.spm.model", 592273, "A02EDA49B9085BB516903B522F5123F22A730B2BE29337202FF8280B786A680E"},
    {L"tgt.spm.model", 730304, "B428315194A0EEBF6E69C4424EA2E78A1C03E20982ECCD4E6EB446CA128124EC"},
    {L"model.bin", 206686329, "A85A6C072822E1249EBBB1079F9B1903F0F9ABFCC6070576E673D9003FC04A84"}};
constexpr File big[] = {
    {L"README.md", 5048, "13BDB701309D5121D3BBD829FB8B0B3E94C27C7CA018C35D4DE5BB7A8FC3E8E1"},
    {L"config.json", 233, "72901FBD8ABD89FB5CF4A388F26FC681F5C4C58A1E1A88B30B879F107270E7EE"},
    {L"shared_vocabulary.json", 2152164,
     "558FB7414F75540FC3E9F272DAC90CB85272083014978E5A8F81C7E35AE2A49B"},
    {L"source.spm", 802747, "3612ABFE04BF08344BA91115F0E15E228A7A15A621EA856BFD548097DBAEB43C"},
    {L"target.spm", 1017004, "22940E744B3A9FD166A04880938FB61F7DFA8BA4B5D2D3F6371A6C4BA8F3B019"},
    {L"model.bin", 242630403, "FBD24E6FDFA27FB69D4BBCE7968ECCEF693B7A6249EC09733269E96CF2D1A319"}};
} // namespace
// Approximate working memory (decimal MB) and phrase latency (ms) for CPU INT8.
const std::array<Model, modelCount> catalog{
    {{Kind::Small,
      L"opus-en-ru",
      L"OPUS-MT",
      L"Компактная модель",
      L"sankity/opus-mt-en-ru-ct2-int8/resolve/f415671a45be9453962e7c03d64a9c4c837c41d3",
      small,
      {{100, 160}, {10, 150}}},
     {Kind::Quick,
      L"quickmt-en-ru",
      L"QuickMT",
      L"Быстрый перевод",
      L"value-productions/quickmt-en-ru-int8/resolve/a3f196d17092dc1829c1e616ae63abf26eb11165",
      quick,
      {{230, 320}, {10, 150}}},
     {Kind::Big,
      L"opus-big-en-zle",
      L"OPUS-MT Big",
      L"Расширенная версия OPUS",
      L"NothingSoftware/opus-mt-tc-big-en-zle-ct2-int8/resolve/60e35c8d683875ff7ead041d6b9c2ef69237e4e7",
      big,
      {{260, 370}, {20, 350}}}}};
uint64_t Model::bytes() const {
    uint64_t total = 0;
    for (auto& f : files)
        total += f.size;
    return total;
}
const Model* lookup(Kind kind) {
    for (auto& model : catalog)
        if (model.kind == kind)
            return &model;
    return nullptr;
}
} // namespace models
