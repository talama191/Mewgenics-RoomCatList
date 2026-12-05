#include "localization.hpp"
#include "cat_moves.hpp"
#include <algorithm>
#include <iterator>
#include <mutex>
#include <optional>
#include <unordered_set>

namespace roomcats {
namespace {
struct Request {
    std::uintptr_t scene, database, actor;
    int day;
    std::uint64_t generation, cat, actor_generation, target_generation;
    std::string source, destination, marker;
};
std::mutex g_lock;
std::optional<Request> g_request;
std::optional<MoveResult> g_result;
std::vector<Request> g_transfers;
TransferStatus g_progress;
bool g_executing = false;
CheckCatMove g_check = nullptr;
PerformCatMove g_perform = nullptr;
PerformCatMark g_mark = nullptr;
const Cat* FindCat(const RoomSnapshot& snapshot, std::uint64_t id) {
    const auto found = std::find_if(snapshot.cats.begin(), snapshot.cats.end(),
        [id](const Cat& cat) { return cat.id == id; });
    return found == snapshot.cats.end() ? nullptr : &*found;
}
const CatLocation* FindLocation(const RoomSnapshot& snapshot, const std::string& key) {
    const auto found = std::find_if(snapshot.locations.begin(), snapshot.locations.end(),
        [&](const CatLocation& location) { return location.key == key; });
    return found == snapshot.locations.end() ? nullptr : &*found;
}
Request MoveRequest(const RoomSnapshot& snapshot, const Cat& cat, const CatLocation& target) {
    return {snapshot.scene, snapshot.cat_database, cat.component, snapshot.game_day, snapshot.generation,
        cat.id, cat.generation, target.generation, cat.location_key, target.key, {}};
}

bool CanMark(const RoomSnapshot& s,const Cat& cat,const std::string& marker) {
    return s.valid && s.in_house && !s.suspended && cat.active && !cat.record_only && cat.details.valid &&
        cat.details.age >= 2 && cat.details.marker.empty() && RosterMarkerAllowed(marker) && g_mark;
}
}

bool RosterMarkerAllowed(const std::string& marker) {
    constexpr const char* icons[] = {"star2", "sword", "shield2", "str", "dex", "con", "spd", "int",
        "cha", "lck", "stimulation", "health", "evolution"};
    return std::find(std::begin(icons), std::end(icons), marker) != std::end(icons);
}

void ConfigureRosterMarkers(PerformCatMark perform) {
    std::lock_guard<std::mutex> lock(g_lock);
    g_mark=perform;
}

void ConfigureCatMoves(CheckCatMove check, PerformCatMove perform) {
    std::lock_guard<std::mutex> lock(g_lock);
    g_request.reset(); g_result.reset(); g_executing = false;
    g_transfers.clear(); g_progress = {};
    g_check = check; g_perform = perform;
}

bool CanMoveCatTo(const RoomSnapshot& snapshot, const Cat& cat, const CatLocation& destination, std::string& reason) {
    if (!snapshot.valid || !snapshot.in_house || snapshot.suspended || !cat.active || cat.record_only)
        reason = Tx("此猫不在家园，无法移动");
    else if (cat.location_key == destination.key) reason = Tx("当前位置");
    else if (g_check && g_perform) return g_check(snapshot, cat, destination, reason);
    else reason = Tx("移动功能暂不可用");
    return false;
}

std::vector<MoveChoice> CatMoveChoices(const RoomSnapshot& snapshot, std::uint64_t id) {
    std::vector<MoveChoice> choices;
    const auto* cat = FindCat(snapshot, id);
    if (!snapshot.valid || !snapshot.in_house || !cat) return choices;
    for (const auto& destination : snapshot.locations) {
        MoveChoice choice;
        choice.destination = destination;
        choice.current = cat->location_key == destination.key;
        choice.enabled = CanMoveCatTo(snapshot, *cat, destination, choice.reason);
        choices.push_back(std::move(choice));
    }
    return choices;
}

bool QueueCatMove(const RoomSnapshot& snapshot, std::uint64_t id, const std::string& destination) {
    const auto* cat = FindCat(snapshot, id);
    const auto* target = FindLocation(snapshot, destination);
    if (!snapshot.valid || !snapshot.in_house || !cat || cat->record_only || !target || cat->location_key == destination) return false;
    std::lock_guard<std::mutex> lock(g_lock);
    if (g_request || g_executing || g_progress.running || !g_check || !g_perform) return false;
    g_request = MoveRequest(snapshot, *cat, *target);
    return true;
}

bool QueueCatTransfers(const RoomSnapshot& snapshot, const std::vector<CatTransfer>& transfers, std::string& reason) {
    return QueueCatAssignments(snapshot, transfers, {}, reason);
}

bool QueueCatAssignments(const RoomSnapshot& snapshot, const std::vector<CatTransfer>& transfers,
                         const std::vector<CatMarkerChange>& markers, std::string& reason) {
    std::lock_guard<std::mutex> lock(g_lock);
    if (g_request || g_executing || g_progress.running) {
        reason = Tx("请先等待当前操作完成");
        return false;
    }
    if (transfers.empty() && markers.empty()) return false;
    std::vector<Request> requests;
    std::unordered_set<std::uint64_t> seen;
    requests.reserve(transfers.size()+markers.size());
    for (const auto& transfer : transfers) {
        const auto* cat = FindCat(snapshot, transfer.cat);
        const auto* target = FindLocation(snapshot, transfer.destination);
        if (!cat || !target || !seen.insert(transfer.cat).second) {
            reason = Tx("位置数据已经变化");
            return false;
        }
        if (!CanMoveCatTo(snapshot, *cat, *target, reason)) {
            reason = cat->name + " — " + reason;
            return false;
        }
        requests.push_back(MoveRequest(snapshot, *cat, *target));
    }
    seen.clear();
    for (const auto& mark : markers) {
        const auto* cat=FindCat(snapshot,mark.cat);
        if (!cat || !seen.insert(mark.cat).second || !CanMark(snapshot,*cat,mark.marker)) {
            reason=Tx("Could not apply the planned icons. Refresh the cat plan.");
            return false;
        }
        const auto move=std::find_if(transfers.begin(),transfers.end(),[&](const auto& m){ return m.cat==mark.cat; });
        const auto& location=move==transfers.end()?cat->location_key:move->destination;
        requests.push_back({snapshot.scene,snapshot.cat_database,cat->component,snapshot.game_day,
            snapshot.generation,cat->id,cat->generation,0,location,{},mark.marker});
    }
    g_transfers = std::move(requests);
    g_progress = {true, 0, g_transfers.size(), {}};
    return true;
}

TransferStatus GetCatTransferStatus() {
    std::lock_guard<std::mutex> lock(g_lock);
    return g_progress;
}

bool HasPendingCatMove() {
    std::lock_guard<std::mutex> lock(g_lock);
    return g_request.has_value() || g_executing || g_progress.running;
}

void ProcessCatMove(const RoomSnapshot& fresh) {
    Request request;
    bool batch = false;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        if (g_executing || (!g_request && !g_progress.running)) return;
        batch = g_progress.running;
        if (batch) request = g_transfers[g_progress.completed];
        else { request = std::move(*g_request); g_request.reset(); }
        g_executing = true;
    }
    MoveResult result{false, request.cat, roomcats::Tx("家园或猫咪的位置已经变化，请重新选择")};
    const auto* cat = FindCat(fresh, request.cat);
    const auto* destination = FindLocation(fresh, request.destination);
    try {
        const bool current=fresh.scene == request.scene && fresh.generation == request.generation &&
            fresh.game_day == request.day && fresh.cat_database == request.database &&
            cat && cat->component == request.actor && cat->generation == request.actor_generation &&
            cat->location_key == request.source;
        if (current && !request.marker.empty()) {
            if (CanMark(fresh,*cat,request.marker)) {
                result.success=g_mark(fresh,*cat,request.marker,result.message);
                if (result.success) result.message=Tx("Cat icon updated.");
            }
        } else if (current && destination && destination->generation == request.target_generation) {
            result.message.clear();
            if (CanMoveCatTo(fresh, *cat, *destination, result.message))
                result.success = g_perform(fresh, *cat, *destination, result.message);
            if (result.success) result.message = roomcats::Tx("已移至 ") + destination->label;
            else if (result.message.empty()) result.message = roomcats::Tx("移动未完成，请重新选择");
        }
    } catch (...) { result.message = roomcats::Tx("移动中断，已停止本次操作"); }
    std::lock_guard<std::mutex> lock(g_lock);
    if (batch) {
        if (result.success) ++g_progress.completed;
        g_progress.running = g_progress.running && result.success && g_progress.completed < g_progress.total;
        if (!result.success) g_progress.message = cat ? cat->name + " — " + result.message : result.message;
        if (!g_progress.running) g_transfers.clear();
    } else {
        g_result = std::move(result);
    }
    g_executing = false;
}

bool TakeCatMoveResult(MoveResult& result) {
    std::lock_guard<std::mutex> lock(g_lock);
    if (!g_result) return false;
    result = std::move(*g_result); g_result.reset();
    return true;
}

void CancelCatMove() {
    std::lock_guard<std::mutex> lock(g_lock);
    if (g_request) g_result = MoveResult{false, g_request->cat, roomcats::Tx("家园场景已经变化，移动已取消")};
    g_request.reset();
    if (g_progress.running) {
        g_progress.running = false;
        g_progress.message = Tx("家园场景已经变化，移动已取消");
        g_transfers.clear();
    }
}
}
