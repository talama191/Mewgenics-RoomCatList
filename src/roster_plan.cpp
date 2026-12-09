#include "roster_plan.hpp"
#include "adult_plan.hpp"
#include "cat_actions.hpp"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <numeric>
#include <tuple>
#include <unordered_map>

namespace roomcats {
namespace {
constexpr int kAdultAge = 2;
constexpr std::size_t kPartySize = 4;
constexpr std::size_t kProtectedMutationSlots = 6;
constexpr int kProtectedMutationValue = 12;
constexpr int kDuplicateWorth = 6; // A cat is spare when every mutation this good that it has is already on a better cat.
using CatIds = std::unordered_set<std::uint64_t>;

// Share of a mutation's worth that is left when this many better cats already carry it.
constexpr double kRedundancy[]{1.0, 0.75, 0.5, 0.35, 0.25};
double RedundancyFactor(int better) {
    return kRedundancy[std::min<std::size_t>(std::max(0, better), std::size(kRedundancy) - 1)];
}

// Who carries each mutation, best cat first. "Better" is the breeding score of the whole cat.
class MutationLedger {
    struct Carrier { double score; std::uint64_t cat; };
    std::unordered_map<std::uint64_t, std::vector<Carrier>> carriers_;
public:
    void Add(std::uint64_t key, std::uint64_t cat, double score) { carriers_[key].push_back({score, cat}); }
    void Sort() {
        for (auto& entry : carriers_)
            std::sort(entry.second.begin(), entry.second.end(), [](const Carrier& a, const Carrier& b) {
                return a.score == b.score ? a.cat < b.cat : a.score > b.score;
            });
    }
    int Better(std::uint64_t key, std::uint64_t cat, double score) const {
        const auto found = carriers_.find(key);
        if (found == carriers_.end()) return 0;
        return static_cast<int>(std::count_if(found->second.begin(), found->second.end(), [&](const Carrier& other) {
            return other.cat != cat && (other.score > score || (other.score == score && other.cat < cat));
        }));
    }
    int Carriers(std::uint64_t key, std::uint64_t cat) const {
        const auto found = carriers_.find(key);
        if (found == carriers_.end()) return 1;
        const bool listed = std::any_of(found->second.begin(), found->second.end(), [&](const Carrier& c) { return c.cat == cat; });
        return static_cast<int>(found->second.size()) + (listed ? 0 : 1);
    }
    std::uint64_t Best(std::uint64_t key) const {
        const auto found = carriers_.find(key);
        return found == carriers_.end() || found->second.empty() ? 0 : found->second.front().cat;
    }
};

struct Room {
    const CatLocation* location;
    int residents = 0;
    double comfort;
    bool breeding = false;
    RoomRole role = RoomRole::General;
    std::vector<std::uint64_t> cats;
};

bool Adult(const Cat& cat) {
    return cat.active && !cat.record_only && cat.details.valid && cat.details.age >= kAdultAge;
}

bool AtHome(const Cat& cat) {
    return !cat.location || (cat.location_key.compare(0, 5, "room:") == 0 &&
        cat.location_key != "room:AdventureBox");
}

bool FertileCandidate(const Cat& cat) {
    const auto& d = cat.details;
    return cat.active && d.valid && d.sex >= 0 && d.sex <= 1 && d.sexuality >= 0 &&
        d.sexuality <= 0.9;
}

struct FamilyMatch {
    int distance = 0;
    bool close = false, incomplete = false;
    int Risk() const { return distance ? 2 * kRosterFamilyDepth + 1 - distance : 0; }
};

class FamilyTree {
    struct Lineage { std::unordered_map<std::uint64_t, int> depths; bool incomplete = false; };
    Pedigree parents_;
    std::unordered_map<std::uint64_t, const Cat*> cats_;
    std::unordered_map<std::uint64_t, Lineage> lineages_;

    const Lineage& ReadLineage(std::uint64_t id) {
        auto result = lineages_.try_emplace(id);
        auto& lineage = result.first->second;
        if (!result.second) return lineage;
        lineage.depths.emplace(id, 0);
        std::vector<std::uint64_t> generation{id};
        for (int depth = 0; depth < kRosterFamilyDepth && !generation.empty(); ++depth) {
            std::vector<std::uint64_t> next;
            for (auto member : generation) {
                const auto parents = parents_.find(member);
                if (parents == parents_.end()) { lineage.incomplete = true; continue; }
                if (bool(parents->second[0]) != bool(parents->second[1])) lineage.incomplete = true;
                for (auto parent : parents->second) {
                    if (parent && lineage.depths.emplace(parent, depth + 1).second) next.push_back(parent);
                }
            }
            generation = std::move(next);
        }
        return lineage;
    }
public:
    explicit FamilyTree(const RoomSnapshot& snapshot): parents_(snapshot.pedigree) {
        for (const auto& cat : snapshot.cats) {
            cats_.emplace(cat.id, &cat);
            if (cat.parents.valid || cat.parents.ids[0] || cat.parents.ids[1])
                parents_.emplace(cat.id, cat.parents.ids);
        }
    }

    FamilyMatch Compare(const Cat& a, const Cat& b) {
        const auto& first = ReadLineage(a.id);
        const auto& second = ReadLineage(b.id);
        FamilyMatch match{0, false, first.incomplete || second.incomplete};
        for (const auto& [id, depth] : first.depths) {
            const auto shared = second.depths.find(id);
            if (shared == second.depths.end()) continue;
            const int distance = depth + shared->second;
            if (!match.distance || distance < match.distance) match.distance = distance;
            match.close |= depth == 0 || shared->second == 0 || distance <= 4;
        }
        return match;
    }

    bool CloseMatingRisk(const Cat& a, std::uint64_t other) {
        const auto found = cats_.find(other);
        return found != cats_.end() && FertileCandidate(a) && FertileCandidate(*found->second) &&
            a.details.sex != found->second->details.sex && Compare(a, *found->second).close;
    }

    bool CloseMatingRisk(std::uint64_t a, std::uint64_t b) {
        const auto found = cats_.find(a);
        return found != cats_.end() && CloseMatingRisk(*found->second, b);
    }
};

const int* Weights(PartyClass, std::size_t role);
const MutationEffects& EffectWeights(PartyClass, std::size_t role);

int HeritableValue(const Trait& trait, PartyClass target) {
    static constexpr Stats general_stats{3, 3, 3, 3, 4, 2, 2};
    static constexpr MutationEffects general_effects{2, 2, 2, 2, 2, 2};
    const auto* role_stats = Weights(target, 0);
    const auto& effects = target == PartyClass::Auto ? general_effects : EffectWeights(target, 0);
    int points = 0;
    for (std::size_t i = 0; i < trait.stat_delta.size(); ++i) {
        const int weight = target == PartyClass::Auto ? general_stats[i] : 2 + role_stats[i];
        points += weight * trait.stat_delta[i];
    }
    for (std::size_t i = 0; i < trait.mechanics.size(); ++i)
        points += std::max(2, effects[i]) * trait.mechanics[i];
    return points + trait.bonus;
}

struct BreedingValue {
    struct Slot { const Trait* trait = nullptr; int value = 0, raw = 0, better = 0; };
    std::array<Slot, kNoMutationSlot> mutations{};
    double genes = 0, adjustment = 0;
    int trait_value = 0;
    std::size_t mutation_slots = 0;
};

BreedingValue ValueForBreeding(const Cat& cat, PartyClass target) {
    const auto& d = cat.details;
    BreedingValue value;
    value.genes = static_cast<double>(TotalStats(d.genetic));
    value.adjustment = (HasCatClass(d) ? 2.0 : 0.0) - 5.0 * d.diseases.size() - 4.0 * d.bad.size();
    if (d.inbreeding > 0) value.adjustment -= 14 * d.inbreeding;
    for (const auto& trait : d.good) {
        if (trait.mutation_slot >= value.mutations.size()) continue;
        auto& slot = value.mutations[trait.mutation_slot];
        const int strength = HeritableValue(trait, target);
        if (!slot.trait || strength > slot.value) slot = {&trait, strength, strength};
    }
    for (const auto& slot : value.mutations) {
        value.mutation_slots += slot.trait != nullptr;
        value.trait_value += slot.value;
    }
    return value;
}

double PairMutationValue(const BreedingValue::Slot& first, const BreedingValue::Slot& second) {
    if (!first.trait || !second.trait) return first.value + second.value;
    if (first.trait->mutation_key == second.trait->mutation_key) return 1.25 * std::max(first.value, second.value);
    // A kitten has one version of this body part. Two different mutations
    // give a choice between the versions and do not give both effects.
    return 0.5 * (first.value + second.value);
}

std::pair<double, double> BreedingWeights(BreedingFocus focus) {
    if (focus == BreedingFocus::GeneticStats) return {1.6, 0.55};
    if (focus == BreedingFocus::Mutations) return {0.85, 2.25};
    return {1.0, 1.35};
}

double BreedScore(const BreedingValue& value, BreedingFocus focus) {
    const auto [genes, traits] = BreedingWeights(focus);
    return genes * value.genes + traits * value.trait_value + value.adjustment;
}

// A mutation is worth less on a cat when better cats already carry it: one more copy adds little.
// The cat's own place is set by its undiscounted breeding score.
BreedingValue ValueForBreeding(const Cat& cat, const RosterOptions& options, const MutationLedger& ledger) {
    auto value = ValueForBreeding(cat, options.breeding_class);
    const double score = BreedScore(value, options.breeding);
    value.trait_value = 0;
    for (auto& slot : value.mutations) {
        if (!slot.trait) continue;
        slot.better = ledger.Better(slot.trait->mutation_key, cat.id, score);
        slot.value = slot.raw > 0 ? static_cast<int>(std::lround(slot.raw * RedundancyFactor(slot.better))) : slot.raw;
        value.trait_value += slot.value;
    }
    return value;
}

MutationLedger BuildLedger(const std::vector<const Cat*>& cats, const RosterOptions& options) {
    MutationLedger ledger;
    for (const auto* cat : cats) {
        const auto value = ValueForBreeding(*cat, options.breeding_class);
        const double score = BreedScore(value, options.breeding);
        for (const auto& slot : value.mutations)
            if (slot.trait && slot.raw > 0) ledger.Add(slot.trait->mutation_key, cat->id, score);
    }
    ledger.Sort();
    return ledger;
}

struct PairChoice {
    const Cat* first = nullptr;
    const Cat* second = nullptr;
    FamilyMatch family;
    int mutation_slots = 0;
};

std::array<std::string, 2> PairMutationReasons(const PairChoice& pair, const RosterOptions& options, const MutationLedger& ledger) {
    struct Highlight { const Cat* parent = nullptr; const Trait* trait = nullptr; double points = 0; };
    const auto first = ValueForBreeding(*pair.first, options, ledger);
    const auto second = ValueForBreeding(*pair.second, options, ledger);
    std::array<Highlight, 2> best{};
    for (std::size_t i = 0; i < first.mutations.size(); ++i) {
        const auto& a = first.mutations[i];
        const auto& b = second.mutations[i];
        const double points = PairMutationValue(a, b);
        if (points <= best.back().points) continue;
        best.back() = a.value >= b.value ? Highlight{pair.first, a.trait, points} : Highlight{pair.second, b.trait, points};
        if (points > best.front().points) std::swap(best.front(), best.back());
    }
    std::array<std::string, 2> reasons;
    for (std::size_t i = 0; i < best.size(); ++i) {
        const auto& row = best[i];
        if (row.trait) reasons[i] = row.parent->name + " · " + TraitName(*row.trait) + " · " + TraitEffect(*row.trait);
    }
    return reasons;
}

PairChoice BestPair(const std::vector<const Cat*>& home, const CatIds& reserved,
                    const CatIds& box_eligible, int can_spare, FamilyTree& family, const RosterOptions& options,
                    const MutationLedger& ledger) {
    struct Candidate { const Cat* cat; BreedingValue value; double score; bool box_eligible; };
    std::array<std::vector<Candidate>, 2> candidates;
    for (const auto* cat : home) {
        if (ProtectedCat(*cat) || !FertileCandidate(*cat) || reserved.count(cat->id)) continue;
        const auto value = ValueForBreeding(*cat, options, ledger);
        candidates[cat->details.sex].push_back({cat, value, BreedScore(value, options.breeding), box_eligible.count(cat->id) != 0});
    }
    for (auto& group : candidates) {
        std::sort(group.begin(), group.end(), [](const Candidate& a, const Candidate& b) {
            return a.score == b.score ? a.cat->id < b.cat->id : a.score > b.score;
        });
    }
    const auto [gene_weight, mutation_weight] = BreedingWeights(options.breeding);
    PairChoice pair;
    double best = -std::numeric_limits<double>::infinity();
    auto compare = [&](const Candidate& a, const Candidate& b) {
        if (int(a.box_eligible) + int(b.box_eligible) > can_spare) return;
        const auto relationship = family.Compare(*a.cat, *b.cat);
        if (relationship.close || (pair.first && relationship.Risk() > pair.family.Risk())) return;
        double genes = 0.25 * (a.value.genes + b.value.genes);
        for (std::size_t i = 0; i < a.cat->details.genetic.size(); ++i)
            genes += std::max(a.cat->details.genetic[i], b.cat->details.genetic[i]);
        double traits = 0;
        int slots = 0;
        for (std::size_t i = 0; i < a.value.mutations.size(); ++i) {
            const double value = PairMutationValue(a.value.mutations[i], b.value.mutations[i]);
            slots += value > 0;
            traits += value;
        }
        const double score = gene_weight * genes + mutation_weight * traits + a.value.adjustment + b.value.adjustment
            + (a.cat->location_key == b.cat->location_key ? 1.0 : 0.0) - (relationship.incomplete ? 0.5 : 0.0);
        if (!pair.first || relationship.Risk() < pair.family.Risk() || score > best ||
            (score == best && std::pair{a.cat->id, b.cat->id} < std::pair{pair.first->id, pair.second->id})) {
            best = score;
            pair = {a.cat, b.cat, relationship, slots};
        }
    };
    // Examine the high-value adults in both box eligibility groups. If all
    // are related, look outside the shortlist for a cross with the best cats.
    std::array<std::vector<const Candidate*>, 2> shortlists;
    for (std::size_t sex = 0; sex < candidates.size(); ++sex) {
        std::array<int, 2> kept{};
        for (const auto& row : candidates[sex])
            if (kept[row.box_eligible]++ < 128) shortlists[sex].push_back(&row);
    }
    for (auto a : shortlists[0]) for (auto b : shortlists[1]) compare(*a, *b);
    if (pair.first && !pair.family.distance) return pair;
    for (int sex = 0; sex < 2; ++sex) {
        if (candidates[sex].size() == shortlists[sex].size()) continue;
        const auto& partners = shortlists[1 - sex];
        for (const auto& row : candidates[sex])
            for (std::size_t i = 0; i < std::min<std::size_t>(partners.size(), 8); ++i) {
                if (sex == 0) compare(row, *partners[i]);
                else compare(*partners[i], row);
            }
    }
    return pair;
}

std::size_t BestRoom(const std::vector<Room>& rooms, const Cat& a, const Cat* b, bool read_comfort, FamilyTree& family) {
    std::size_t best = rooms.size();
    double top = -std::numeric_limits<double>::infinity();
    std::size_t fewest_relative_pairs = std::numeric_limits<std::size_t>::max();
    for (std::size_t i = 0; i < rooms.size(); ++i) {
        const auto& room = rooms[i];
        if (room.role == RoomRole::Arena || room.role == RoomRole::Mutation) continue;
        const int staying = int(a.location_key == room.location->key) +
            int(b && b->location_key == room.location->key);
        const double comfort = read_comfort ?
            RoomComfort(room.comfort + a.comfort_effect + (b ? b->comfort_effect : 0),
                        room.residents + (b ? 2 : 1)) : 0;
        const double score = b ?
            comfort + std::min(comfort, 0.0) * 2 + (read_comfort ? 0.6 * room.location->stimulation : 0) +
                staying * 0.55 - room.residents * 0.7 - (room.breeding ? 500 : 0) :
            std::min(comfort, 4.0) * 2 + staying * 0.55 - room.residents - (room.breeding ? 14 : 0);
        std::size_t relative_pairs = 0;
        for (auto resident : room.cats) {
            relative_pairs += family.CloseMatingRisk(a, resident);
            if (b) relative_pairs += family.CloseMatingRisk(*b, resident);
        }
        if (relative_pairs < fewest_relative_pairs || (relative_pairs == fewest_relative_pairs && score > top)) {
            fewest_relative_pairs = relative_pairs; top = score; best = i;
        }
    }
    return best;
}

constexpr const char* kClasses[]{"Auto", "Fighter", "Hunter", "Thief", "Mage", "Tank", "Cleric",
    "Necromancer", "Psychic", "Druid", "Monk", "Jester", "Tinkerer", "Butcher", "Colorless"};
static_assert(std::size(kClasses)==static_cast<unsigned>(PartyClass::Count));

const int* Weights(PartyClass cls,std::size_t role) {
    static constexpr int auto_weights[kPartySize][7] = {
        {2, 0, 4, 0, 1, 0, 1}, {2, 4, 0, 0, 1, 0, 1},
        {0, 0, 1, 5, 1, 1, 0}, {0, 0, 2, 1, 1, 4, 0}
    };
    // STR, DEX, CON, INT, SPD, CHA, LCK. Prefer stats relevant to each collar.
    static constexpr int class_weights[][7] = {
        {5,1,3,0,2,0,1}, {0,5,1,1,2,0,2}, {1,4,0,0,5,0,2}, {0,0,1,5,2,2,0},
        {3,0,5,0,2,0,0}, {0,0,2,4,1,5,0}, {0,0,2,5,1,4,0}, {0,0,1,5,3,2,0},
        {1,0,3,4,2,3,0}, {3,2,2,0,5,0,1}, {1,1,1,2,3,2,5}, {0,4,1,4,2,0,1},
        {5,2,3,0,2,0,0}, {2,2,2,2,2,1,1}
    };
    const auto index=static_cast<unsigned>(cls);
    return index && index<std::size(kClasses)?class_weights[index-1]:auto_weights[role];
}

int RoleScore(const Cat& cat, PartyClass cls, std::size_t role) {
    const auto* weights=Weights(cls,role);
    int score = -7 * int(cat.details.diseases.size()) - 4 * int(cat.details.bad.size());
    for (std::size_t i = 0; i < cat.details.real.size(); ++i) score += weights[i] * cat.details.real[i];
    return score;
}

const MutationEffects& EffectWeights(PartyClass cls, std::size_t role) {
    // Attack, reach, survival, mobility, mana, and utility. Use the game
    // stat totals above for stat mutations, which are already included there.
    static constexpr MutationEffects frontline{3, 1, 4, 2, 1, 1};
    static constexpr MutationEffects ranged{3, 4, 1, 2, 1, 1};
    static constexpr MutationEffects skirmisher{4, 2, 2, 4, 1, 1};
    static constexpr MutationEffects caster{1, 3, 1, 2, 4, 2};
    static constexpr MutationEffects support{1, 2, 2, 2, 4, 3};
    static constexpr MutationEffects flexible{2, 2, 2, 2, 2, 3};
    switch (cls) {
    case PartyClass::Fighter: case PartyClass::Tank: case PartyClass::Butcher: return frontline;
    case PartyClass::Hunter: return ranged;
    case PartyClass::Thief: case PartyClass::Monk: return skirmisher;
    case PartyClass::Mage: case PartyClass::Necromancer: case PartyClass::Psychic: return caster;
    case PartyClass::Cleric: case PartyClass::Druid: return support;
    case PartyClass::Jester: case PartyClass::Tinkerer: return flexible;
    default:
        const MutationEffects* automatic[]{&frontline, &ranged, &caster, &support};
        return *automatic[role];
    }
}

int MechanicScore(const Trait& trait, PartyClass cls, std::size_t role) {
    return std::inner_product(trait.mechanics.begin(), trait.mechanics.end(), EffectWeights(cls, role).begin(), 0);
}

int AdventureScore(const Cat& cat, PartyClass cls, std::size_t role) {
    int score = RoleScore(cat, cls, role);
    // Real stats already carry the mutation stats, so only the other effects are added.
    for (const auto& trait : cat.details.good) score += MechanicScore(trait, cls, role) + trait.special;
    for (const auto& trait : cat.details.bad) score += std::min(0, MechanicScore(trait, cls, role) + trait.special);
    return score;
}

struct Lineup {
    int score = std::numeric_limits<int>::min();
    std::array<std::uint64_t, kPartySize> cats{};
};

Lineup BestParty(const std::vector<const Cat*>& boxed, const std::vector<const Cat*>& home,
    const CatIds& eligible, const RosterOptions& options, std::uint64_t excluded = 0) {
    constexpr unsigned states = 1 << kPartySize;
    using Lineups = std::array<Lineup, states>;
    Lineups best{};
    best[0].score = 0;
    auto consider = [&](const Cat& cat, bool required) {
        auto next = required ? Lineups{} : best;
        std::array<int,kPartySize> scores{};
        for(std::size_t role=0;role<kPartySize;++role) scores[role]=AdventureScore(cat,options.classes[role],role);
        for (unsigned mask = 0; mask < states; ++mask) {
            if (best[mask].score == std::numeric_limits<int>::min()) continue;
            for (unsigned role = 0; role < kPartySize; ++role) {
                if (mask & (1 << role)) continue;
                auto candidate = best[mask];
                candidate.score += scores[role];
                candidate.cats[role] = cat.id;
                auto& entry = next[mask | (1 << role)];
                if (candidate.score > entry.score ||
                    (candidate.score == entry.score && candidate.cats < entry.cats)) entry = candidate;
            }
        }
        best = std::move(next);
    };
    for (const auto* cat : boxed) consider(*cat, true);
    for (const auto* cat : home)
        if (cat->id!=excluded && eligible.count(cat->id)) consider(*cat, false);
    return best.back();
}

void InferSpecialRooms(std::vector<Room>& rooms,bool valid) {
    if (!valid || rooms.size()<2) return;
    const auto arena=std::min_element(rooms.begin(),rooms.end(),[](const Room& a,const Room& b) {
        return a.comfort-2*a.location->fight_reward < b.comfort-2*b.location->fight_reward;
    });
    if (arena->comfort<=-3) arena->role=RoomRole::Arena;
    if (rooms.size()==2 && arena->role==RoomRole::Arena) return;
    auto mutation=rooms.end();
    for (auto it=rooms.begin();it!=rooms.end();++it)
        if (it->role==RoomRole::General && it->location->mutation>=5 && it->comfort>=0 &&
            (mutation==rooms.end() || it->location->mutation>mutation->location->mutation)) mutation=it;
    if (mutation!=rooms.end()) mutation->role=RoomRole::Mutation;
}

RosterPlan::Team DescribeTeam(const RoomSnapshot& snapshot,const Lineup& lineup,const CatLocation& box,
                              const RosterOptions& options) {
    RosterPlan::Team team;
    team.cats=lineup.cats;
    constexpr const char* stats[]{"STR", "DEX", "CON", "INT", "SPD", "CHA", "LCK"};
    for(std::size_t role=0;role<team.cats.size();++role) {
        const auto cat=std::find_if(snapshot.cats.begin(),snapshot.cats.end(),[&](const Cat& candidate) {
            return candidate.id==team.cats[role];
        });
        if (cat==snapshot.cats.end()) continue;
        const auto cls=options.classes[role];
        const auto* weights=Weights(cls,role);
        std::array<int,7> order{0,1,2,3,4,5,6};
        std::stable_sort(order.begin(),order.end(),[&](int a,int b){return weights[a]>weights[b];});
        team.reasons[role]=std::string(stats[order[0]])+" "+std::to_string(cat->details.real[order[0]])+
            " · "+stats[order[1]]+" "+std::to_string(cat->details.real[order[1]]);
        const Trait* highlight = nullptr;
        int highlight_score = 0;
        for (const auto& trait : cat->details.good) {
            const int value = MechanicScore(trait, cls, role) +
                std::inner_product(trait.stat_delta.begin(), trait.stat_delta.end(), weights, 0);
            if (value > highlight_score) { highlight_score = value; highlight = &trait; }
        }
        if (highlight) team.mutation_reasons[role] = TraitName(*highlight) + " · " + TraitEffect(*highlight);
        if(cat->location_key!=box.key) team.moves.push_back({cat->id,box.key});
        if(options.mark&&Adult(*cat)&&cat->details.marker.empty())
            team.marks.push_back({cat->id,PartyRoleMarker(cls,role)});
    }
    return team;
}

void SuggestDonations(RosterPlan& plan, const RoomSnapshot& snapshot, const std::vector<const Cat*>& home,
                       const std::vector<const Cat*>& boxed, CatIds eligible, CatIds keep, const RosterOptions& options, const MutationLedger& ledger) {
    if (plan.pairs.empty()) {
        // Keep promising adults of both sexes for future outcrosses if today's
        // stock cannot supply a suitable pair.
        for (int sex = 0; sex < 2; ++sex) {
            const Cat* best = nullptr;
            double high = -std::numeric_limits<double>::infinity();
            for (const auto* cat : home) {
                if (!FertileCandidate(*cat) || cat->details.sex != sex) continue;
                const double score = BreedScore(ValueForBreeding(*cat, options, ledger), options.breeding);
                if (score > high) { best = cat; high = score; }
            }
            if (best) keep.insert(best->id);
        }
    }
    for (const auto* cat : home) if (ProtectedCat(*cat)) keep.insert(cat->id);
    for (auto id : keep) eligible.erase(id);
    const auto ready = BestParty(boxed, home, eligible, options);
    if (!ready.cats[0] || home.size() + boxed.size() <= kPartySize + 2) {
        plan.message = Tx("猫咪数量还不足以在保留繁育猫和出征队伍的同时捐赠。");
        return;
    }
    keep.insert(ready.cats.begin(), ready.cats.end());

    struct AdultValue { const Cat* cat; BreedingValue breeding; double score; };
    std::vector<AdultValue> ranked;
    ranked.reserve(home.size());
    for (const auto* cat : home) {
        const auto value = ValueForBreeding(*cat, options, ledger);
        int combat = 0;
        for (std::size_t role = 0; role < kPartySize; ++role)
            combat = std::max(combat, AdventureScore(*cat, options.classes[role], role));
        ranked.push_back({cat, value, BreedScore(value, options.breeding) + 0.35 * combat});
    }
    std::stable_sort(ranked.begin(), ranked.end(), [&](const AdultValue& a, const AdultValue& b) {
        return std::pair{keep.count(a.cat->id), a.score} > std::pair{keep.count(b.cat->id), b.score};
    });
    for (std::size_t stat = 0; stat < Stats{}.size(); ++stat) {
        const auto best = std::max_element(ranked.begin(), ranked.end(), [stat, &keep](const auto& a, const auto& b) {
            return std::pair{a.cat->details.genetic[stat], keep.count(a.cat->id)} <
                std::pair{b.cat->details.genetic[stat], keep.count(b.cat->id)};
        });
        if (best != ranked.end()) keep.insert(best->cat->id);
    }
    for (const auto& row : ranked)
        if (row.breeding.mutation_slots >= kProtectedMutationSlots) keep.insert(row.cat->id);
    CatIds represented;
    for (const auto& row : ranked) if (keep.count(row.cat->id))
        for (const auto& slot : row.breeding.mutations)
            if (slot.value >= kProtectedMutationValue) represented.insert(slot.trait->mutation_key);
    for (const auto& row : ranked) if (!keep.count(row.cat->id)) {
        for (const auto& slot : row.breeding.mutations) {
            if (slot.value >= kProtectedMutationValue && represented.insert(slot.trait->mutation_key).second)
                keep.insert(row.cat->id);
        }
    }
    std::size_t kept_adults = boxed.size() + std::count_if(home.begin(), home.end(), [&](const Cat* cat) {
        return keep.count(cat->id) != 0;
    });
    for (const auto& row : ranked) {
        if (kept_adults >= kPartySize + 2) break;
        if (keep.insert(row.cat->id).second) ++kept_adults;
    }
    std::array<int, 7> recipients{};
    for (auto row = ranked.rbegin(); row != ranked.rend(); ++row) {
        const auto& cat = *row->cat;
        if (keep.count(cat.id)) continue;
        std::vector<int> accepting;
        for (const auto& npc : CatNpcChoices(snapshot, cat.id)) {
            if (!npc.enabled || npc.npc < 0 || npc.npc >= static_cast<int>(recipients.size())) continue;
            if (std::find(accepting.begin(), accepting.end(), npc.npc) != accepting.end()) continue;
            accepting.push_back(npc.npc);
            ++recipients[npc.npc];
        }
        std::vector<MutationStanding> standings;
        bool all_duplicated = false, any_valuable = false;
        for (const auto& slot : row->breeding.mutations) {
            if (!slot.trait) continue;
            const auto key = slot.trait->mutation_key;
            standings.push_back({key, slot.trait->tier, slot.raw, slot.value, slot.better,
                ledger.Carriers(key, cat.id), ledger.Best(key)});
            if (slot.raw < kDuplicateWorth) continue;
            all_duplicated = (!any_valuable || all_duplicated) && slot.better > 0;
            any_valuable = true;
        }
        std::stable_sort(standings.begin(), standings.end(), [](const MutationStanding& a, const MutationStanding& b) {
            return a.raw > b.raw;
        });
        const char* reason = all_duplicated ? Tx("它的好突变都已有更好的猫携带。") : Tx("已为出征和繁育保留其他猫咪。");
        if (!cat.details.bad.empty()) reason = Tx("有先天缺陷，且未入选出征或繁育。");
        else if (!cat.details.diseases.empty()) reason = Tx("有疾病，且未入选出征或繁育。");
        else if (cat.details.inbreeding > 0.1) reason = Tx("已有近亲繁殖记录，且未入选出征或繁育。");
        plan.donations.push_back({cat.id, reason, std::move(accepting), std::move(standings)});
    }
    constexpr int priority[]{6, 4, 3, 0, 5, 1, 2}; // Room unlocks first when eligibility is equally broad.
    for (auto& suggestion : plan.donations)
        std::sort(suggestion.recipients.begin(), suggestion.recipients.end(), [&](int a, int b) {
            return std::pair{recipients[a], priority[a]} < std::pair{recipients[b], priority[b]};
        });
    std::stable_partition(plan.donations.begin(), plan.donations.end(), [](const auto& suggestion) {
        return !suggestion.recipients.empty();
    });
    if (plan.donations.empty()) plan.message = Tx("当前没有建议捐赠的猫咪。");
}
}

const char* PartyClassName(PartyClass cls) {
    const auto index=static_cast<unsigned>(cls);
    return index<std::size(kClasses)?kClasses[index]:kClasses[0];
}

const char* PartyRoleName(std::size_t role) {
    constexpr const char* roles[]{"前排", "物理输出", "法术输出", "辅助"};
    return role < std::size(roles) ? Tx(roles[role]) : "";
}

const char* BreedingFocusName(BreedingFocus focus) {
    if (focus == BreedingFocus::GeneticStats) return Tx("遗传属性优先");
    if (focus == BreedingFocus::Mutations) return Tx("突变优先");
    return Tx("平衡繁育");
}

const char* RoomRoleName(RoomRole role) {
    switch(role) {
    case RoomRole::Breeding: return Tx("Breeding");
    case RoomRole::Arena: return Tx("Arena");
    case RoomRole::Mutation: return Tx("Mutation");
    case RoomRole::Strays: return Tx("Stray appeal");
    default: return Tx("General");
    }
}

const char* RoomRoleMarker(RoomRole role) {
    switch (role) {
    case RoomRole::Breeding: return "stimulation";
    case RoomRole::Arena: return "sword";
    case RoomRole::Mutation: return "evolution";
    case RoomRole::Strays: return "star2";
    default: return "shield2";
    }
}

const char* PartyRoleMarker(PartyClass cls, std::size_t role) {
    constexpr const char* automatic[]{"con", "dex", "int", "health"};
    constexpr const char* by_class[]{"con", "dex", "spd", "int", "con", "health", "int",
        "int", "health", "spd", "lck", "dex", "con"};
    const auto index = static_cast<unsigned>(cls);
    return index && index <= std::size(by_class) ? by_class[index - 1] : automatic[role % kPartySize];
}

const char* DonationGoalName(int npc) {
    constexpr const char* goals[]{"实验任务", "物品储存", "猫咪资料", "扩建房间", "家具商店", "食物储存及神像", "注射器升级"};
    return npc >= 0 && npc < static_cast<int>(std::size(goals)) ? Tx(goals[npc]) : "";
}

const CatLocation* AdventureBox(const RoomSnapshot& snapshot) {
    const auto found = std::find_if(snapshot.locations.begin(), snapshot.locations.end(),
        [](const CatLocation& location) { return location.kind == LocationKind::Box; });
    return found == snapshot.locations.end() ? nullptr : &*found;
}

RosterPlan PlanRoster(const RoomSnapshot& snapshot, RosterGoal goal, const CatIds& box_eligible,
                      const RosterOptions& options) {
    RosterPlan plan;
    plan.goal = goal;
    plan.classes=options.classes;
    if (!snapshot.in_house || !snapshot.valid || snapshot.suspended) {
        plan.message = Tx("请在家园准备好后再规划。");
        return plan;
    }
    const auto* box = AdventureBox(snapshot);
    std::vector<const Cat*> home, boxed;
    std::vector<Room> rooms;
    CatIds eligible;
    int kittens = 0;
    for (const auto& location : snapshot.locations)
        if (location.kind == LocationKind::Room && location.key != "room:AdventureBox")
            rooms.push_back({&location, 0, snapshot.population_comfort_valid ? location.comfort_base : 0});
    for (const auto& cat : snapshot.cats) {
        if (box && cat.location_key == box->key && cat.active && !cat.record_only) {
            boxed.push_back(&cat);
        } else if (AtHome(cat) && Adult(cat)) {
            home.push_back(&cat);
            if (box_eligible.count(cat.id) && !ProtectedCat(cat)) eligible.insert(cat.id);
        } else if (AtHome(cat) && cat.active && !cat.record_only && cat.details.valid) {
            ++kittens;
        }
        // Kittens, unreadable cats and marked cats stay where the player put them.
        if (!Adult(cat) || ProtectedCat(cat)) for (auto& room : rooms)
            if (cat.active && !cat.record_only && cat.location_key == room.location->key) {
                ++room.residents; room.comfort += cat.comfort_effect;
                room.cats.push_back(cat.id);
            }
    }
    std::sort(rooms.begin(), rooms.end(), [](const Room& a, const Room& b) { return a.location->key < b.location->key; });
    std::sort(home.begin(), home.end(), [](const Cat* a, const Cat* b) { return a->id < b->id; });
    if (rooms.empty()) {
        plan.message = Tx("没有可用的房间。");
        return plan;
    }
    InferSpecialRooms(rooms,snapshot.population_comfort_valid);
    FamilyTree family(snapshot);
    std::vector<const Cat*> pool = home;
    pool.insert(pool.end(), boxed.begin(), boxed.end());
    const auto ledger = BuildLedger(pool, options);

    CatIds reserved;
    const int slots = int(kPartySize) - int(boxed.size());
    int spare = goal == RosterGoal::Adventure ? std::max(0, int(eligible.size()) - slots) : int(kPartySize);
    auto assign = [&](const Cat& cat, Room& room) {
        ++room.residents;
        room.comfort += cat.comfort_effect;
        room.cats.push_back(cat.id);
        if (cat.location_key != room.location->key) plan.moves.push_back({cat.id, room.location->key});
        if (options.mark && cat.details.marker.empty()) plan.marks.push_back({cat.id,RoomRoleMarker(room.role)});
    };
    const int maximum_pairs = rooms.size() >= 3 && (goal == RosterGoal::Rooms ? home.size() >= 8 :
        int(home.size()) - std::max(0, slots) >= 4) ? 2 : 1;
    for (int i = 0; i < maximum_pairs; ++i) {
        auto pair = BestPair(home, reserved, eligible, spare, family, options, ledger);
        if (!pair.first && i == 0) pair = BestPair(home, reserved, eligible, 2, family, options, ledger);
        if (!pair.first) break;
        const auto room_index=BestRoom(rooms,*pair.first,pair.second,snapshot.population_comfort_valid,family);
        if(room_index==rooms.size()) break;
        auto& room = rooms[room_index];
        room.breeding = true;
        room.role = RoomRole::Breeding;
        plan.pairs.push_back({pair.first->id, pair.second->id, room.location->key,
            pair.family.distance != 0, pair.family.incomplete, pair.mutation_slots,
            PairMutationReasons(pair, options, ledger)});
        for (const auto* cat : {pair.first, pair.second}) {
            reserved.insert(cat->id);
            spare -= int(eligible.erase(cat->id));
            if (goal == RosterGoal::Rooms) assign(*cat, room);
        }
    }

    if (goal == RosterGoal::Donations) {
        SuggestDonations(plan, snapshot, home, boxed, std::move(eligible), std::move(reserved), options, ledger);
        return plan;
    }

    if (goal == RosterGoal::Rooms) {
        auto strays=rooms.end();
        for(auto it=rooms.begin();it!=rooms.end();++it)
            if(it->role==RoomRole::General && it->location->appeal>=7 &&
                (strays==rooms.end() || it->location->appeal>strays->location->appeal)) strays=it;
        if(strays!=rooms.end()) strays->role=RoomRole::Strays;
        for(const auto role:{RoomRole::Arena,RoomRole::Mutation}) for(auto& room:rooms) if(room.role==role) {
            std::vector<const Cat*> candidates;
            for (const auto* cat:home) if (!reserved.count(cat->id) && !ProtectedCat(*cat) &&
                cat->details.diseases.empty() && cat->details.bad.empty()) candidates.push_back(cat);
            auto score=[&](const Cat* cat){return room.role==RoomRole::Arena?RoleScore(*cat,PartyClass::Fighter,0):
                BreedScore(ValueForBreeding(*cat, options, ledger), options.breeding);};
            std::stable_sort(candidates.begin(),candidates.end(),[&](const Cat* a,const Cat* b){return score(a)>score(b);});
            if(room.role==RoomRole::Arena && room.residents==0) {
                const auto first=std::find_if(candidates.begin(),candidates.end(),[&](const Cat* cat) {
                    return cat->details.sex>=0 && cat->details.sex<=1 && std::any_of(candidates.begin(),candidates.end(),
                        [&](const Cat* other){return cat!=other && cat->details.sex==other->details.sex;});
                });
                if(first==candidates.end()) continue;
                std::iter_swap(candidates.begin(),first);
            }
            for(const auto* cat:candidates) {
                if(room.residents>=2) break;
                if (std::any_of(room.cats.begin(), room.cats.end(), [&](auto id) { return family.CloseMatingRisk(*cat, id); })) continue;
                if(room.role==RoomRole::Arena && !room.cats.empty()) {
                    const auto partner=std::find_if(home.begin(),home.end(),[&](const Cat* p){return p->id==room.cats.front();});
                    if(partner==home.end() || cat->details.sex>1 || cat->details.sex!=(*partner)->details.sex) continue;
                }
                assign(*cat,room);
                reserved.insert(cat->id);
            }
        }
        for (const auto* cat : home) if (!reserved.count(cat->id) && !ProtectedCat(*cat)) {
            const auto room_index=BestRoom(rooms,*cat,nullptr,snapshot.population_comfort_valid,family);
            if(room_index<rooms.size()) assign(*cat,rooms[room_index]);
        }
        for (auto& room:rooms) {
            RosterPlan::RoomAssignment assignment{room.location->key, room.role, std::move(room.cats)};
            for (auto cat = assignment.cats.begin(); cat != assignment.cats.end(); ++cat) {
                for (auto other = std::next(cat); other != assignment.cats.end(); ++other) {
                    if (!family.CloseMatingRisk(*cat, *other)) continue;
                    ++plan.close_room_pairs;
                    if (assignment.close_relatives.size() < 5) assignment.close_relatives.push_back({*cat, *other});
                }
            }
            plan.rooms.push_back(std::move(assignment));
        }
        if (plan.pairs.empty())
            plan.message = Tx("暂无合适的繁育配对。等幼猫长大，或收养无近亲关系的成年流浪猫。");
        else if (!snapshot.population_comfort_valid)
            plan.message = Tx("本次无法读取家具属性。已根据猫咪位置和房间人数规划。");
        return plan;
    }

    if (!box) {
        plan.message = Tx("出征箱尚未开放。");
        return plan;
    }
    if (slots <= 0) {
        if (slots == 0) {
            auto team=DescribeTeam(snapshot,BestParty(boxed,{},{},options),*box,options);
            plan.party=team.cats;
            plan.reasons=std::move(team.reasons);
            plan.mutation_reasons=std::move(team.mutation_reasons);
            plan.marks=std::move(team.marks);
        }
        plan.message = Tx("出征箱已经满了。");
        return plan;
    }
    const int missing = std::max({slots - int(eligible.size()), slots + 2 - int(home.size()), 0});
    if (missing) {
        if (kittens >= missing)
            plan.message = Tx("建议等一天再检查。幼猫长大后，可以凑齐队伍并保留繁育猫。");
        else if (!plan.pairs.empty())
            plan.message = Tx("建议让保留的配对繁育一两晚，再检查队伍。也可以收养成年流浪猫。");
        else
            plan.message = Tx("成年猫不足。建议等几天收养成年流浪猫，再安排出征。");
        return plan;
    }
    const auto best=BestParty(boxed,home,eligible,options);
    auto team=DescribeTeam(snapshot,best,*box,options);
    plan.party=team.cats;
    plan.reasons=std::move(team.reasons);
    plan.mutation_reasons=std::move(team.mutation_reasons);
    plan.moves=std::move(team.moves);
    plan.marks=std::move(team.marks);
    std::vector<Lineup> choices;
    for(auto id:best.cats) if(eligible.count(id)) {
        auto candidate=BestParty(boxed,home,eligible,options,id);
        if(candidate.cats[0]) choices.push_back(candidate);
    }
    std::sort(choices.begin(),choices.end(),[](const auto& a,const auto& b) {
        return a.score==b.score?a.cats<b.cats:a.score>b.score;
    });
    std::vector<std::array<std::uint64_t,kPartySize>> shown;
    for(const auto& choice:choices) {
        auto members=choice.cats;
        std::sort(members.begin(),members.end());
        if(std::find(shown.begin(),shown.end(),members)!=shown.end()) continue;
        shown.push_back(members);
        plan.alternatives.push_back(DescribeTeam(snapshot,choice,*box,options));
        if(plan.alternatives.size()==2) break;
    }
    return plan;
}

std::vector<MutationStanding> MutationStandings(const RoomSnapshot& snapshot, const Cat& cat, const RosterOptions& options) {
    const auto* box = AdventureBox(snapshot);
    std::vector<const Cat*> pool;
    for (const auto& other : snapshot.cats) {
        const bool boxed = box && other.location_key == box->key && other.active && !other.record_only;
        if (boxed || (AtHome(other) && Adult(other))) pool.push_back(&other);
    }
    const auto ledger = BuildLedger(pool, options);
    const auto value = ValueForBreeding(cat, options, ledger);
    std::vector<MutationStanding> result;
    for (const auto& slot : value.mutations) {
        if (!slot.trait) continue;
        const auto key = slot.trait->mutation_key;
        result.push_back({key, slot.trait->tier, slot.raw, slot.value, slot.better, ledger.Carriers(key, cat.id), ledger.Best(key)});
    }
    std::stable_sort(result.begin(), result.end(), [](const MutationStanding& a, const MutationStanding& b) { return a.raw > b.raw; });
    return result;
}
}
