#include "../src/roster_plan.hpp"
#include "../src/cat_actions.hpp"
#include <algorithm>
#include <cassert>
#include <iostream>

using namespace roomcats;

namespace {
RoomSnapshot House() {
    RoomSnapshot house;
    house.in_house = house.valid = house.population_comfort_valid = true;
    house.scene = 31;
    house.game_day = 19;
    house.locations = {
        {"room:Floor1_Large", "Main", 11, 1, LocationKind::Room, 3, 0},
        {"room:Attic", "Attic", 12, 1, LocationKind::Room, 12, 9},
        {"room:Floor2_Small", "Spare", 13, 1, LocationKind::Room, 5, 1},
        {"box:14", "Box", 14, 1, LocationKind::Box},
    };
    return house;
}

Cat MakeCat(std::uint64_t id, int sex, int genes) {
    Cat cat;
    cat.id = id;
    cat.name = "Cat " + std::to_string(id);
    cat.component = id + 100;
    cat.location = 11;
    cat.location_key = "room:Floor1_Large";
    cat.details.valid = true;
    cat.details.age = 4;
    cat.details.sex = sex;
    cat.details.sexuality = 0.5;
    cat.details.genetic.fill(genes);
    cat.details.real.fill(4);
    return cat;
}

bool PartyContains(const RosterPlan& plan, std::uint64_t cat) {
    return std::find(plan.party.begin(), plan.party.end(), cat) != plan.party.end();
}

Trait Mutation(unsigned slot, unsigned id, int stat = -1) {
    Trait trait;
    trait.name = trait.name_en = "Test mutation";
    trait.effect = trait.effect_en = "Test effect";
    trait.mutation_slot = slot;
    trait.mutation_key = (std::uint64_t(id) << 32) | slot;
    if (stat >= 0) trait.stat_delta[stat] = 1;
    return trait;
}

void TestArchivedRelatives() {
    auto house = House();
    house.cats = {MakeCat(1, 0, 7), MakeCat(2, 1, 7), MakeCat(3, 1, 5)};
    house.pedigree = {{1, {10, 11}}, {2, {20, 21}}, {10, {100, 101}}, {20, {100, 102}}, {3, {0, 0}}};
    const auto plan = PlanRoster(house, RosterGoal::Rooms);
    assert(plan.pairs.size() == 1 && plan.pairs[0].second == 3);
    assert(!plan.pairs[0].distant_relatives && plan.pairs[0].incomplete_family);
    assert(plan.close_room_pairs == 0);
    house.locations.resize(1);
    const auto constrained = PlanRoster(house, RosterGoal::Rooms);
    assert(constrained.close_room_pairs == 1);
    assert((constrained.rooms[0].close_relatives == std::vector<std::array<std::uint64_t, 2>>{{1, 2}}));

    house.cats.pop_back();
    assert(PlanRoster(house, RosterGoal::Rooms).pairs.empty());
    house.pedigree[20][0] = 200;
    house.pedigree[100] = {1000, 1001};
    house.pedigree[200] = {1000, 2001};
    const auto farther = PlanRoster(house, RosterGoal::Rooms);
    assert(farther.pairs.size() == 1 && farther.pairs[0].distant_relatives);
    house.cats.push_back(MakeCat(3, 1, 4));
    assert(PlanRoster(house, RosterGoal::Rooms).pairs[0].second == 3);
}

void TestMutationPriorities() {
    auto house = House();
    house.cats = {MakeCat(1, 0, 4), MakeCat(2, 1, 7), MakeCat(3, 1, 5)};
    for (unsigned i = 0; i < 5; ++i) house.cats[2].details.good.push_back(Mutation(i, 300+i, int(i)));
    assert(PlanRoster(house, RosterGoal::Rooms).pairs[0].second == 3);
    RosterOptions stats;
    stats.breeding = BreedingFocus::GeneticStats;
    assert(PlanRoster(house, RosterGoal::Rooms, {}, stats).pairs[0].second == 2);
    house.cats.erase(house.cats.begin() + 1);
    house.cats[0].details.good = {Mutation(0, 333, 0), Mutation(8, 341, 6)};
    assert(PlanRoster(house, RosterGoal::Rooms).pairs[0].mutation_slots == 6); // One version per slot.

    house = House();
    std::unordered_set<std::uint64_t> eligible;
    for (std::uint64_t id = 1; id <= 6; ++id) {
        house.cats.push_back(MakeCat(id, 2, 4));
        eligible.insert(id);
    }
    auto spell = Mutation(0, 303);
    spell.mechanics[Mana] = 5;
    auto defense = Mutation(1, 323);
    defense.mechanics[Survival] = 5;
    house.cats[0].details.good = {spell};
    house.cats[1].details.good = {defense};
    RosterOptions team{{PartyClass::Mage, PartyClass::Tank, PartyClass::Hunter, PartyClass::Thief}, true};
    const auto fits = PlanRoster(house, RosterGoal::Adventure, eligible, team);
    assert(fits.party[0] == 1 && fits.party[1] == 2);
    assert(!fits.mutation_reasons[0].empty() && !fits.mutation_reasons[1].empty());
    std::swap(team.classes[0], team.classes[1]);
    const auto flipped = PlanRoster(house, RosterGoal::Adventure, eligible, team);
    assert(flipped.party[0] == 2 && flipped.party[1] == 1);
    assert(std::string(PartyRoleMarker(PartyClass::Auto, 0)) != PartyRoleMarker(PartyClass::Auto, 2));
    assert(std::string(RoomRoleMarker(RoomRole::Arena)) != PartyRoleMarker(PartyClass::Fighter, 0));
}

void TestBreedingEffectRanking() {
    auto house = House();
    house.cats = {MakeCat(1, 0, 6), MakeCat(2, 1, 6), MakeCat(3, 1, 6)};
    Trait extra_turn;
    bool bad = false;
    assert(LookupMutation((std::uint64_t{759} << 32) | 1, extra_turn, bad) && !bad);
    house.cats[1].details.good = {Mutation(0, 300, 2), Mutation(2, 301, 3), Mutation(3, 302, 1)};
    house.cats[2].details.good = {extra_turn};
    const auto ranked = PlanRoster(house, RosterGoal::Rooms);
    assert(ranked.pairs[0].second == 3 && ranked.pairs[0].mutation_slots == 1);
    assert(ranked.pairs[0].mutation_reasons[0].find("extra turn") != std::string::npos);

    house.cats[0].details.good = {extra_turn};
    house.cats[1].details.good = {Mutation(1, 300, 2), Mutation(2, 301, 3)};
    house.cats[2].details.good.clear();
    assert(PlanRoster(house, RosterGoal::Rooms).pairs[0].second == 3);
    house.cats[1].details.good[0] = extra_turn;
    const auto shared = PlanRoster(house, RosterGoal::Rooms);
    assert(shared.pairs[0].second == 2 && shared.pairs[0].mutation_slots == 2);

    house.cats[0].details.good.clear();
    auto mana = Mutation(0, 481);
    mana.mechanics[Mana] = 5;
    auto dodge = Mutation(1, 482);
    dodge.mechanics[Survival] = 5;
    house.cats[1].details.good = {mana};
    house.cats[2].details.good = {dodge};
    RosterOptions options;
    options.breeding_class = PartyClass::Mage;
    assert(PlanRoster(house, RosterGoal::Rooms, {}, options).pairs[0].second == 2);
    options.breeding_class = PartyClass::Tank;
    assert(PlanRoster(house, RosterGoal::Rooms, {}, options).pairs[0].second == 3);
}

std::vector<NpcChoice> DonationChoices(const RoomSnapshot&, const Cat& cat) {
    return {{2, "Tink", cat.id != 10}, {3, "Frank", cat.id != 10}, {5, "Tracy", cat.id == 8},
            {7, "Steven", true}, {8, "Discard", true}};
}

void TestDonationSuggestions() {
    auto house = House();
    std::unordered_set<std::uint64_t> eligible;
    for (std::uint64_t id = 1; id <= 13; ++id) {
        house.cats.push_back(MakeCat(id, id == 1 ? 0 : id == 2 ? 1 : 2, id <= 2 ? 7 : 4));
        if (id >= 3 && id <= 6) house.cats.back().details.real.fill(10);
        eligible.insert(id);
    }
    auto rare = Mutation(9, 330);
    rare.mechanics[Attack] = 7;
    house.cats[6].details.good = {rare};
    house.cats[7].details.bad = {Mutation(1, 700)};
    house.cats[10].details.marker = "appeal";
    house.cats[11].details.age = 1;
    house.cats[12].details.real.fill(2);
    house.cats[12].details.diseases = {Mutation(kNoMutationSlot, 10)};
    for (unsigned slot = 0; slot < 6; ++slot) house.cats[12].details.good.push_back(Mutation(slot, 400+slot, 5));
    ConfigureCatActions(DonationChoices, nullptr);
    const auto plan = PlanRoster(house, RosterGoal::Donations, eligible);
    assert(plan.moves.empty() && plan.marks.empty() && !HasPendingCatAction());
    assert(plan.donations.size() == 3 && plan.donations.front().cat == 8);
    assert((plan.donations.front().recipients == std::vector<int>{5, 3, 2}));
    assert(plan.donations.front().reason.find("birth defect") != std::string::npos);
    const auto waiting = std::find_if(plan.donations.begin(), plan.donations.end(), [](const auto& d) { return d.cat == 10; });
    assert(waiting != plan.donations.end() && waiting->recipients.empty());
    assert(std::none_of(plan.donations.begin(), plan.donations.end(), [](const auto& d) { return d.cat == 13; }));
    house.cats.resize(6);
    assert(PlanRoster(house, RosterGoal::Donations, eligible).donations.empty());
    ConfigureCatActions(nullptr, nullptr);
}

void TestRedundantMutations() {
    auto house = House();
    std::unordered_set<std::uint64_t> eligible;
    for (std::uint64_t id = 1; id <= 12; ++id) {
        house.cats.push_back(MakeCat(id, id == 1 ? 0 : id == 2 ? 1 : 2, id <= 2 ? 7 : 4));
        if (id >= 3 && id <= 6) house.cats.back().details.real.fill(10);
        eligible.insert(id);
    }
    auto strong = Mutation(9, 330);
    strong.mechanics[Attack] = 7;
    strong.tier = MutationTier::Strong;
    auto other = Mutation(8, 331);
    other.mechanics[Attack] = 7;
    house.cats[6].details.good = {strong};
    house.cats[6].details.genetic.fill(5); // Cat 7 is the better carrier.
    house.cats[7].details.good = {strong};
    house.cats[8].details.good = {other};  // Cat 9 is the only carrier of its mutation.
    ConfigureCatActions(DonationChoices, nullptr);
    const auto plan = PlanRoster(house, RosterGoal::Donations, eligible);
    const auto find = [&](std::uint64_t id) {
        return std::find_if(plan.donations.begin(), plan.donations.end(), [&](const auto& d) { return d.cat == id; });
    };
    const auto copy = find(8);
    assert(copy != plan.donations.end());
    assert(copy->reason.find("Better cats already carry") != std::string::npos);
    assert(copy->mutations.size() == 1);
    const auto& standing = copy->mutations[0];
    assert(standing.better == 1 && standing.carriers == 2 && standing.best_carrier == 7);
    assert(standing.raw == 14 && standing.value < standing.raw && standing.tier == MutationTier::Strong);
    assert(find(7) == plan.donations.end() && find(9) == plan.donations.end());

    const auto best = MutationStandings(house, house.cats[6]);
    assert(best.size() == 1 && best[0].better == 0 && best[0].value == best[0].raw);
    assert(MutationStandings(house, house.cats[7])[0].better == 1);
    ConfigureCatActions(nullptr, nullptr);
}

void TestBonusAndSpecialEffects() {
    Trait trait = Mutation(0, 500, 2);
    trait.bonus = 9;
    trait.special = 4;
    // A class-less cat sees stats, aspects and bonus: 3 for one Constitution point plus the bonus.
    assert(TraitPower(trait) == 12);
    auto house = House();
    std::unordered_set<std::uint64_t> eligible;
    for (std::uint64_t id = 1; id <= 6; ++id) {
        house.cats.push_back(MakeCat(id, 2, 4));
        eligible.insert(id);
    }
    // Real stats are equal, so only the special effect decides who joins the party.
    Trait trick = Mutation(0, 501);
    trick.special = 20;
    house.cats[5].details.good = {trick};
    RosterOptions team{{PartyClass::Fighter, PartyClass::Hunter, PartyClass::Mage, PartyClass::Cleric}, false};
    house.cats.push_back(MakeCat(7, 2, 4));
    eligible.insert(7);
    const auto plan = PlanRoster(house, RosterGoal::Adventure, eligible, team);
    assert(PartyContains(plan, 6));
}

std::vector<std::uint64_t> moved;
bool Check(const RoomSnapshot&, const Cat&, const CatLocation&, std::string&) { return true; }
bool Transfer(const RoomSnapshot&, const Cat& cat, const CatLocation&, std::string&) {
    moved.push_back(cat.id);
    return true;
}
bool Mark(const RoomSnapshot&, const Cat& cat, const std::string&, std::string&) {
    moved.push_back(cat.id);
    return true;
}
}

int main() {
    TestArchivedRelatives();
    TestMutationPriorities();
    TestBreedingEffectRanking();
    TestDonationSuggestions();
    TestRedundantMutations();
    TestBonusAndSpecialEffects();
    auto house = House();
    house.cats = {MakeCat(1, 0, 7), MakeCat(2, 1, 7), MakeCat(3, 1, 6),
                  MakeCat(4, 0, 5), MakeCat(5, 0, 4), MakeCat(6, 1, 4),
                  MakeCat(7, 1, 4), MakeCat(8, 2, 7)};
    house.cats[0].parents.ids = {91, 93};
    house.cats[1].parents.ids = {91, 94};
    house.cats[7].details.marker = "appeal";
    house.cats[3].details.real[2] = 10;
    house.cats[4].details.real[1] = 10;
    house.cats[5].details.real[3] = 10;
    house.cats[6].details.real[5] = 10;
    const auto rooms = PlanRoster(house, RosterGoal::Rooms);
    assert(rooms.pairs.size() == 2);
    assert(rooms.pairs[0].first == 1 && rooms.pairs[0].second == 3 && rooms.pairs[0].room == "room:Attic");
    assert(rooms.pairs[0].room != rooms.pairs[1].room);
    assert(std::none_of(rooms.moves.begin(), rooms.moves.end(), [](const auto& move) { return move.cat == 8; }));

    const std::unordered_set<std::uint64_t> eligible{2, 4, 5, 6, 7, 8};
    const auto party = PlanRoster(house, RosterGoal::Adventure, eligible);
    assert((party.party == std::array<std::uint64_t, 4>{4, 5, 6, 7}));
    assert(party.moves.size() == 4 && !PartyContains(party, 1) && !PartyContains(party, 3));
    assert(party.pairs.size() == 1 && party.pairs[0].first == 1 && party.pairs[0].second == 3);
    house.cats[3].location_key = "box:14";
    house.cats[3].location = 14;
    const auto partial = PlanRoster(house, RosterGoal::Adventure, eligible);
    assert(PartyContains(partial, 4) && partial.moves.size() == 3);

    house.cats[6].details.age = 1;
    const auto waiting = PlanRoster(house, RosterGoal::Adventure, {5, 6});
    assert(waiting.moves.empty() && waiting.message.find("one in-game day") != std::string::npos);
    const auto breeding = PlanRoster(house, RosterGoal::Adventure, {5});
    assert(breeding.moves.empty() && breeding.message.find("reserved pair") != std::string::npos);

    house=House();
    std::unordered_set<std::uint64_t> adults;
    for(std::uint64_t id=101;id<=108;++id) {
        house.cats.push_back(MakeCat(id,2,4));
        adults.insert(id);
    }
    house.cats[0].details.real[0]=20;
    house.cats[1].details.real[1]=20;
    house.cats[2].details.real[4]=20;
    house.cats[3].details.real[3]=20;
    const RosterOptions classes{{PartyClass::Fighter,PartyClass::Hunter,PartyClass::Thief,PartyClass::Mage},true};
    const auto fitted=PlanRoster(house,RosterGoal::Adventure,adults,classes);
    assert((fitted.party==std::array<std::uint64_t,4>{101,102,103,104}));
    assert(fitted.marks.size()==4 && fitted.marks[2].marker=="spd" && fitted.reasons[3].find("INT 20")!=std::string::npos);
    assert(fitted.alternatives.size()==2 && fitted.alternatives[0].cats!=fitted.party &&
        fitted.alternatives[0].cats!=fitted.alternatives[1].cats);
    auto different=classes;
    std::swap(different.classes[0],different.classes[3]);
    assert((PlanRoster(house,RosterGoal::Adventure,adults,different).party==std::array<std::uint64_t,4>{104,102,103,101}));

    house.locations[2].comfort_base=-8;
    house.locations.push_back({"room:Floor2_Large", "Mutation", 15, 1, LocationKind::Room, 11, 4, 14});
    house.cats[0].details.sex=house.cats[1].details.sex=0;
    house.cats[7].details.marker="appeal";
    const auto uses=PlanRoster(house,RosterGoal::Rooms,{},classes);
    const auto arena=std::find_if(uses.rooms.begin(),uses.rooms.end(),[](const auto& r){return r.role==RoomRole::Arena;});
    const auto mutation=std::find_if(uses.rooms.begin(),uses.rooms.end(),[](const auto& r){return r.role==RoomRole::Mutation;});
    assert(arena!=uses.rooms.end() && arena->cats.size()==2 && mutation!=uses.rooms.end() && mutation->cats.size()==2);
    assert(std::none_of(uses.marks.begin(),uses.marks.end(),[](const auto& mark){return mark.cat==108;}));

    ConfigureCatMoves(Check, Transfer);
    house = House();
    house.cats = {MakeCat(1, 0, 6), MakeCat(2, 1, 6)};
    std::string reason;
    assert(!QueueCatTransfers(house, {{1, "room:Attic"}, {1, "box:14"}}, reason));
    assert(QueueCatTransfers(house, {{1, "room:Attic"}, {2, "box:14"}}, reason));
    assert(moved.empty() && !QueueCatMove(house, 1, "box:14"));
    ProcessCatMove(house);
    assert(moved == std::vector<std::uint64_t>{1} && GetCatTransferStatus().completed == 1);
    ++house.game_day;
    ProcessCatMove(house);
    assert(moved.size() == 1 && !GetCatTransferStatus().running && !GetCatTransferStatus().message.empty());
    assert(QueueCatTransfers(house, {{2, "box:14"}}, reason));
    ProcessCatMove(house);
    assert(moved.size() == 2 && GetCatTransferStatus().completed == 1 && !HasPendingCatMove());
    ConfigureRosterMarkers(Mark);
    assert(QueueCatAssignments(house,{{1,"room:Attic"}},{{1,"stimulation"}},reason));
    ProcessCatMove(house);
    house.cats[0].location_key="room:Attic";
    ProcessCatMove(house);
    assert(moved.size()==4 && GetCatTransferStatus().completed==2);
    house.cats[0].details.marker="appeal";
    assert(!QueueCatAssignments(house,{},{{1,"sword"}},reason));
    std::cout << "Roster planning passed: archived-family outcrosses and room separation, genetic and class-specific mutation scoring, recipient suggestions, protected cats, role icons and stale transfer cancellation.\n";
}
