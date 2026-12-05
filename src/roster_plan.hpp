#pragma once

#include "cat_moves.hpp"
#include <unordered_set>

namespace roomcats {
enum class RosterGoal { Rooms, Adventure };
enum class RoomRole { General, Breeding, Arena, Mutation, Strays };
enum class PartyClass { Auto, Fighter, Hunter, Thief, Mage, Tank, Cleric, Necromancer,
    Psychic, Druid, Monk, Jester, Tinkerer, Butcher, Colorless, Count };

struct RosterOptions {
    std::array<PartyClass, 4> classes{};
    bool mark = false;
};

const char* PartyClassName(PartyClass);
const char* RoomRoleName(RoomRole);

struct BreedingPair {
    std::uint64_t first = 0, second = 0;
    std::string room;
};

struct RosterPlan {
    RosterGoal goal = RosterGoal::Rooms;
    std::vector<BreedingPair> pairs;
    std::array<std::uint64_t, 4> party{}; // Frontline, physical damage, caster, support.
    std::vector<CatTransfer> moves;
    std::vector<CatMarkerChange> marks;
    struct RoomAssignment { std::string room; RoomRole role; std::vector<std::uint64_t> cats; };
    std::vector<RoomAssignment> rooms;
    struct Team {
        std::array<std::uint64_t, 4> cats{};
        std::array<std::string, 4> reasons;
        std::vector<CatTransfer> moves;
        std::vector<CatMarkerChange> marks;
    };
    std::vector<Team> alternatives;
    std::array<PartyClass, 4> classes{};
    std::array<std::string, 4> reasons;
    std::string message;
};

const CatLocation* AdventureBox(const RoomSnapshot&);
RosterPlan PlanRoster(const RoomSnapshot&, RosterGoal,
    const std::unordered_set<std::uint64_t>& box_eligible = {}, const RosterOptions& options = {});
}
