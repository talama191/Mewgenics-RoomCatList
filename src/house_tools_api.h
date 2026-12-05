/* C interface between the separately loadable House Planner and House Tools UI. */
#pragma once
#include <stdint.h>

enum { HOUSE_TOOLS_UI_VERSION = 1, HP_UI_PROFILE_COUNT = 5, HP_UI_STAT_COUNT = 7 };
enum HpUiAction { HPUI_PREVIEW = 1, HPUI_DEEP, HPUI_APPLY, HPUI_UNDO, HPUI_CANCEL };
enum HpUiStat { HPUI_COMFORT, HPUI_STIMULATION, HPUI_HEALTH, HPUI_MUTATION, HPUI_APPEAL,
    HPUI_FIGHT_REWARD, HPUI_FIGHT_RISK };

typedef struct {
    uint64_t revision;
    unsigned rooms, placed, owned, stored_special, tested, total;
    int ready, busy, can_apply, can_undo, searching, deep, profile, fit_more;
    char status[256];
} HpUiState;

typedef struct {
    char name[128];
    const char* purpose;
    const char* explanation;
    unsigned pieces;
    double stats[HP_UI_STAT_COUNT];
} HpUiRoom;

typedef struct { char text[348]; } HpUiPiece;
typedef void (*HpOpenFurniture)(void);

typedef struct {
    unsigned size, version;
    void (*attach)(HpOpenFurniture open_furniture);
    int (*state)(HpUiState* out);
    const char* (*profile_text)(unsigned profile, int explanation);
    int (*room)(unsigned room, HpUiRoom* out);
    unsigned (*pieces)(unsigned room, HpUiPiece* out, unsigned capacity);
    int (*request)(enum HpUiAction action, unsigned profile, int fit_more, uint64_t revision);
} HpUiApi;

typedef const HpUiApi* (*HpGetUiApi)(void);
