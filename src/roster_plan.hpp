#pragma once

#include "cat_moves.hpp"
#include <unordered_set>

namespace roomcats {
enum class RosterGoal { Rooms, Adventure, Donations };
enum class RoomRole { General, Breeding, Arena, Mutation, Strays };
enum class BreedingFocus { Balanced, GeneticStats, Mutations, Count };
enum class PartyClass { Auto, Fighter, Hunter, Thief, Mage, Tank, Cleric, Necromancer,
    Psychic, Druid, Monk, Jester, Tinkerer, Butcher, Colorless, Count };

struct RosterOptions {
    std::array<PartyClass, 4> classes{};
    bool mark = false;
    BreedingFocus breeding = BreedingFocus::Balanced;
    PartyClass breeding_class = PartyClass::Auto;
};

const char* PartyClassName(PartyClass);
const char* PartyRoleName(std::size_t role);
const char* RoomRoleName(RoomRole);
const char* RoomRoleMarker(RoomRole);
const char* PartyRoleMarker(PartyClass, std::size_t role);
const char* BreedingFocusName(BreedingFocus);
const char* DonationGoalName(int npc);

// Where one mutation of a cat stands among the cats that could carry it on.
struct MutationStanding {
    std::uint64_t key = 0;
    MutationTier tier = MutationTier::Plain;
    int raw = 0;                   // Worth for the chosen class, before looking at other cats.
    int value = 0;                 // Worth after the discount for better cats that carry it too.
    int better = 0;                // Cats ahead of this one that carry the same mutation.
    int carriers = 0;              // Everyone who carries it, this cat included.
    std::uint64_t best_carrier = 0;
};

struct BreedingPair {
    std::uint64_t first = 0, second = 0;
    std::string room;
    bool distant_relatives = false, incomplete_family = false;
    int mutation_slots = 0;
    std::array<std::string, 2> mutation_reasons;
};

struct RosterPlan {
    RosterGoal goal = RosterGoal::Rooms;
    std::vector<BreedingPair> pairs;
    std::array<std::uint64_t, 4> party{}; // Frontline, physical damage, caster, support.
    std::vector<CatTransfer> moves;
    std::vector<CatMarkerChange> marks;
    struct RoomAssignment {
        std::string room;
        RoomRole role;
        std::vector<std::uint64_t> cats;
        std::vector<std::array<std::uint64_t, 2>> close_relatives;
    };
    std::vector<RoomAssignment> rooms;
    std::size_t close_room_pairs = 0;
    struct Donation {
        std::uint64_t cat = 0;
        std::string reason;
        std::vector<int> recipients; // Live accepting NPC IDs in recommendation order.
        std::vector<MutationStanding> mutations;
    };
    std::vector<Donation> donations;
    struct Team {
        std::array<std::uint64_t, 4> cats{};
        std::array<std::string, 4> reasons;
        std::array<std::string, 4> mutation_reasons;
        std::vector<CatTransfer> moves;
        std::vector<CatMarkerChange> marks;
    };
    std::vector<Team> alternatives;
    std::array<PartyClass, 4> classes{};
    std::array<std::string, 4> reasons;
    std::array<std::string, 4> mutation_reasons;
    std::string message;
};

const CatLocation* AdventureBox(const RoomSnapshot&);
// Standing of each good mutation of `cat` among the adults at home and in the adventure box.
std::vector<MutationStanding> MutationStandings(const RoomSnapshot&, const Cat& cat, const RosterOptions& options = {});
RosterPlan PlanRoster(const RoomSnapshot&, RosterGoal,
    const std::unordered_set<std::uint64_t>& box_eligible = {}, const RosterOptions& options = {});
}
