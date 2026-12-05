#include "../src/roster_plan.hpp"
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
    std::cout << "Roster planning passed: breeding, custom classes, distinct alternatives, room purposes, icons, and stale transfer cancellation.\n";
}
