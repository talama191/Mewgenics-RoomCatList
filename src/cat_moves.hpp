#pragma once
#include "game_reader.hpp"

namespace roomcats {
struct MoveChoice {
    CatLocation destination;
    bool enabled = false;
    bool current = false;
    std::string reason;
};
struct MoveResult {
    bool success = false;
    std::uint64_t cat = 0;
    std::string message;
};
struct CatTransfer {
    std::uint64_t cat = 0;
    std::string destination;
};
struct CatMarkerChange {
    std::uint64_t cat = 0;
    std::string marker;
};
struct TransferStatus {
    bool running = false;
    std::size_t completed = 0, total = 0;
    std::string message;
};
using CheckCatMove = bool (*)(const RoomSnapshot&, const Cat&, const CatLocation&, std::string& reason);
using PerformCatMove = bool (*)(const RoomSnapshot&, const Cat&, const CatLocation&, std::string& reason);
using PerformCatMark = bool (*)(const RoomSnapshot&, const Cat&, const std::string&, std::string& reason);
void ConfigureCatMoves(CheckCatMove check, PerformCatMove perform);
void ConfigureRosterMarkers(PerformCatMark perform);
bool RosterMarkerAllowed(const std::string& marker);
std::vector<MoveChoice> CatMoveChoices(const RoomSnapshot& snapshot, std::uint64_t cat);
bool CanMoveCatTo(const RoomSnapshot&, const Cat&, const CatLocation&, std::string& reason);
bool QueueCatMove(const RoomSnapshot& snapshot, std::uint64_t cat, const std::string& destination);
bool QueueCatTransfers(const RoomSnapshot&, const std::vector<CatTransfer>&, std::string& reason);
bool QueueCatAssignments(const RoomSnapshot&, const std::vector<CatTransfer>&,
                         const std::vector<CatMarkerChange>&, std::string& reason);
TransferStatus GetCatTransferStatus();
bool HasPendingCatMove();
void ProcessCatMove(const RoomSnapshot& fresh);
bool TakeCatMoveResult(MoveResult& result);
void CancelCatMove();
}
