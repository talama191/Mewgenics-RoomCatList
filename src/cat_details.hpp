#pragma once
#include "localization.hpp"
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace roomcats {
using Stats = std::array<std::int32_t, 7>;
enum class MutationTier : unsigned char { Bad, Plain, Useful, Strong, Elite };
enum MutationAspect { Attack, Reach, Survival, Mobility, Mana, Utility, MutationAspectCount };
using MutationEffects = std::array<int, MutationAspectCount>;
inline constexpr unsigned kNoMutationSlot = 32;
struct Trait {
    std::string name;
    std::string effect;
    Stats stat_delta{};
    bool quality = false;
    std::string name_en;
    std::string effect_en;
    unsigned mutation_slot = kNoMutationSlot;
    std::uint64_t mutation_key = 0;
    MutationEffects mechanics{};
    // Worth beyond the stat and aspect points above, so a class-less cat scores `power`.
    int bonus = 0;
    // Effects beyond the stats and aspects, for scoring a fighter whose real stats already include its mutations.
    int special = 0;
    MutationTier tier = MutationTier::Plain;
};
inline int TraitPower(const Trait& trait) {
    static constexpr Stats stat_weights{3, 3, 3, 3, 4, 2, 2};
    int points = trait.bonus;
    for (std::size_t i = 0; i < trait.stat_delta.size(); ++i) points += stat_weights[i] * trait.stat_delta[i];
    for (const auto aspect : trait.mechanics) points += 2 * aspect;
    return points;
}
inline const std::string& TraitName(const Trait& trait) {
    return !Chinese() && !trait.name_en.empty() ? trait.name_en : trait.name;
}
inline const std::string& TraitEffect(const Trait& trait) {
    return !Chinese() && !trait.effect_en.empty() ? trait.effect_en : trait.effect;
}
// What the game draws a cat from: a part id and a texture id for every part slot, plus its fur palette row.
// An id of 0 means the slot draws nothing.
struct CatArtPart { int id = 0, texture = 0; };
struct CatArt {
    bool valid = false;
    int texture = 0, palette = 0;
    CatArtPart body, head, tail, mouth;
    std::array<CatArtPart, 2> leg, arm, eye, brow, ear;
    // The five dwords before the first part record, kept only to log what the game holds next to the fur id.
    std::array<std::uint32_t, 5> header{};
    std::uint64_t Signature() const;
};
struct CatDetails {
    bool valid = false;
    int age = 0;
    Stats real{}, genetic{};
    std::vector<Trait> good, bad, diseases;
    std::uint64_t revision = 0;
    int sex = -1;
    double sexuality = -1;
    std::string marker;
    double inbreeding = -1;
    std::string collar;
    CatArt art;
};
struct NativeCatDetails {
    alignas(16) Stats real{};
    std::vector<std::uint64_t> mutation_keys;
};
using NativeDetailsReader = bool (*)(std::uintptr_t data, NativeCatDetails& result);
void ConfigureCatDetailsReader(NativeDetailsReader reader);
void ClearCatDetailsCache();
CatDetails ReadCatDetails(std::uintptr_t data, std::uint64_t id, int game_day);
// Part records the game keeps at CatData+0x8C: slot code, part id and texture id, 0x54 bytes apart.
CatArt ReadCatArt(const unsigned char* data, std::size_t size);
std::string FormatStat(const CatDetails& details, int stat);
std::int64_t TotalStats(const Stats& stats);
std::string FormatTotalStat(const CatDetails& details);
Stats MutationStatImpact(const CatDetails& details);
std::string FormatSignedStat(std::int64_t value);
std::string FormatSexOrientation(const CatDetails& details);
const char* InbreedingLabel(double coefficient);
Trait LookupDisorder(const std::string& id, std::int64_t level = 1, bool* positive_mutation = nullptr);
bool LookupMutation(std::uint64_t key, Trait& trait, bool& bad);
}
