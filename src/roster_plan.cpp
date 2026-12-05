#include "roster_plan.hpp"
#include "adult_plan.hpp"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <unordered_map>

namespace roomcats {
namespace {
constexpr int kAdultAge = 2;
constexpr std::size_t kPartySize = 4;
using CatIds = std::unordered_set<std::uint64_t>;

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

bool CanBreed(const Cat& cat) {
    const auto& d = cat.details;
    return !ProtectedCat(cat) && d.sex >= 0 && d.sex <= 1 && d.sexuality >= 0 &&
        d.sexuality <= 0.9;
}

bool Related(const Cat& a, const Cat& b, const std::unordered_map<std::uint64_t, const Cat*>& adults) {
    auto ancestors = [&](const Cat& cat) {
        std::array<std::uint64_t, 7> ids{cat.id, cat.parents.ids[0], cat.parents.ids[1]};
        for (std::size_t i = 1; i <= 2; ++i) {
            const auto parent = adults.find(ids[i]);
            if (parent == adults.end()) continue;
            ids[i * 2 + 1] = parent->second->parents.ids[0];
            ids[i * 2 + 2] = parent->second->parents.ids[1];
        }
        return ids;
    };
    const auto first = ancestors(a), second = ancestors(b);
    return std::any_of(first.begin(), first.end(), [&](auto id) {
        return id && std::find(second.begin(), second.end(), id) != second.end();
    });
}

double BreedScore(const Cat& cat) {
    const auto& d = cat.details;
    double score = TotalStats(d.genetic) + 3.0 * QualityMutations(d) + (HasCatClass(d) ? 2 : 0);
    score -= 3.0 * d.diseases.size() + 2.0 * d.bad.size();
    if (d.inbreeding > 0) score -= 12 * d.inbreeding;
    return score;
}

std::array<const Cat*, 2> BestPair(const std::vector<const Cat*>& home, const CatIds& reserved,
                                  const CatIds& box_eligible, int can_spare) {
    std::array<std::vector<const Cat*>, 2> candidates;
    std::unordered_map<std::uint64_t, const Cat*> adults;
    for (const auto* cat : home) {
        adults.emplace(cat->id, cat);
        if (CanBreed(*cat) && !reserved.count(cat->id)) candidates[cat->details.sex].push_back(cat);
    }
    for (auto& group : candidates) {
        auto split = std::partition(group.begin(), group.end(),
            [&](const Cat* cat) { return !box_eligible.count(cat->id); });
        // Retain enough unrelated candidates for large houses while bounding the search.
        const auto keep_best = [](auto begin, auto end) {
            const auto top = begin + std::min<std::ptrdiff_t>(end - begin, 64);
            std::partial_sort(begin, top, end, [](const Cat* a, const Cat* b) {
                const auto left = BreedScore(*a), right = BreedScore(*b);
                return left == right ? a->id < b->id : left > right;
            });
            return top;
        };
        group.erase(keep_best(split, group.end()), group.end());
        group.erase(keep_best(group.begin(), split), split);
    }
    std::array<const Cat*, 2> pair{};
    double best = -std::numeric_limits<double>::infinity();
    for (const auto* a : candidates[0]) for (const auto* b : candidates[1]) {
        const int cost = int(box_eligible.count(a->id) + box_eligible.count(b->id));
        if (cost > can_spare || Related(*a, *b, adults)) continue;
        double score = BreedScore(*a) + BreedScore(*b) + (a->location_key == b->location_key ? 1.0 : 0.0);
        for (std::size_t i = 0; i < a->details.genetic.size(); ++i)
            score += std::max(a->details.genetic[i], b->details.genetic[i]);
        if (!pair[0] || score > best ||
            (score == best && std::pair{a->id, b->id} < std::pair{pair[0]->id, pair[1]->id})) {
            best = score; pair = {a, b};
        }
    }
    return pair;
}

std::size_t BestRoom(const std::vector<Room>& rooms, const Cat& a, const Cat* b, bool read_comfort) {
    std::size_t best = rooms.size();
    double top = -std::numeric_limits<double>::infinity();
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
        if (score > top) { top = score; best = i; }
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
    int score = 4 * QualityMutations(cat.details) - 7 * int(cat.details.diseases.size()) -
        4 * int(cat.details.bad.size());
    for (std::size_t i = 0; i < cat.details.real.size(); ++i) score += weights[i] * cat.details.real[i];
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
        for(std::size_t role=0;role<kPartySize;++role) scores[role]=RoleScore(cat,options.classes[role],role);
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

const char* RoomMarker(RoomRole role) {
    switch(role) {
    case RoomRole::Breeding: return "stimulation";
    case RoomRole::Arena: return "sword";
    case RoomRole::Mutation: return "evolution";
    case RoomRole::Strays: return "star2";
    default: return "shield2";
    }
}

RosterPlan::Team DescribeTeam(const RoomSnapshot& snapshot,const Lineup& lineup,const CatLocation& box,
                              const RosterOptions& options) {
    RosterPlan::Team team;
    team.cats=lineup.cats;
    constexpr const char* stats[]{"STR", "DEX", "CON", "INT", "SPD", "CHA", "LCK"};
    constexpr const char* icons[]{"shield2", "sword", "dex", "spd", "int", "con", "health", "cha",
        "int", "stimulation", "spd", "lck", "dex", "str", "star2"};
    for(std::size_t role=0;role<team.cats.size();++role) {
        const auto cat=std::find_if(snapshot.cats.begin(),snapshot.cats.end(),[&](const Cat& candidate) {
            return candidate.id==team.cats[role];
        });
        if (cat==snapshot.cats.end()) continue;
        const auto cls=static_cast<unsigned>(options.classes[role]);
        const auto* weights=Weights(options.classes[role],role);
        std::array<int,7> order{0,1,2,3,4,5,6};
        std::stable_sort(order.begin(),order.end(),[&](int a,int b){return weights[a]>weights[b];});
        team.reasons[role]=std::string(stats[order[0]])+" "+std::to_string(cat->details.real[order[0]])+
            " · "+stats[order[1]]+" "+std::to_string(cat->details.real[order[1]]);
        if(cat->location_key!=box.key) team.moves.push_back({cat->id,box.key});
        if(options.mark&&Adult(*cat)&&cat->details.marker.empty()&&cls<std::size(icons))
            team.marks.push_back({cat->id,icons[cls]});
    }
    return team;
}
}

const char* PartyClassName(PartyClass cls) {
    const auto index=static_cast<unsigned>(cls);
    return index<std::size(kClasses)?kClasses[index]:kClasses[0];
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

    CatIds reserved;
    const int slots = int(kPartySize) - int(boxed.size());
    int spare = goal == RosterGoal::Rooms ? int(kPartySize) : std::max(0, int(eligible.size()) - slots);
    auto assign = [&](const Cat& cat, Room& room) {
        ++room.residents;
        room.comfort += cat.comfort_effect;
        room.cats.push_back(cat.id);
        if (cat.location_key != room.location->key) plan.moves.push_back({cat.id, room.location->key});
        if (options.mark && cat.details.marker.empty()) plan.marks.push_back({cat.id,RoomMarker(room.role)});
    };
    const int maximum_pairs = rooms.size() >= 3 && (goal == RosterGoal::Rooms ? home.size() >= 8 :
        int(home.size()) - std::max(0, slots) >= 4) ? 2 : 1;
    for (int i = 0; i < maximum_pairs; ++i) {
        auto pair = BestPair(home, reserved, eligible, spare);
        if (!pair[0] && i == 0) pair = BestPair(home, reserved, eligible, 2);
        if (!pair[0]) break;
        const auto room_index=BestRoom(rooms,*pair[0],pair[1],snapshot.population_comfort_valid);
        if(room_index==rooms.size()) break;
        auto& room = rooms[room_index];
        room.breeding = true;
        room.role = RoomRole::Breeding;
        plan.pairs.push_back({pair[0]->id, pair[1]->id, room.location->key});
        for (const auto* cat : pair) {
            reserved.insert(cat->id);
            spare -= int(eligible.erase(cat->id));
            if (goal == RosterGoal::Rooms) assign(*cat, room);
        }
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
            auto score=[&](const Cat* cat){return room.role==RoomRole::Arena?RoleScore(*cat,PartyClass::Fighter,0):BreedScore(*cat);};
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
                if(room.role==RoomRole::Arena && !room.cats.empty()) {
                    const auto partner=std::find_if(home.begin(),home.end(),[&](const Cat* p){return p->id==room.cats.front();});
                    if(partner==home.end() || cat->details.sex>1 || cat->details.sex!=(*partner)->details.sex) continue;
                }
                assign(*cat,room);
                reserved.insert(cat->id);
            }
        }
        for (const auto* cat : home) if (!reserved.count(cat->id) && !ProtectedCat(*cat)) {
            const auto room_index=BestRoom(rooms,*cat,nullptr,snapshot.population_comfort_valid);
            if(room_index<rooms.size()) assign(*cat,rooms[room_index]);
        }
        for (auto& room:rooms) plan.rooms.push_back({room.location->key,room.role,std::move(room.cats)});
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
}
