#pragma once
#include "imgui.h"
#include "imgui_internal.h"
#include "game_reader.hpp"
#include "cat_sort.hpp"
#include "cat_moves.hpp"
#include "cat_actions.hpp"
#include "cat_portrait.hpp"
#include "marker_icons.hpp"
#include "mouse_router.hpp"
#include "gamepad_state.hpp"
#include "newborn_plan.hpp"
#include "newborn_batch.hpp"
#include "adult_plan.hpp"
#include "screening_choices.hpp"
#include "roster_plan.hpp"
#include "house_tools_api.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <charconv>
#include <climits>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>
#include <vector>
#include <unordered_map>

// Shared by the injected Mod and platform-free UI tests.
namespace {
void Log(const std::string& message);
bool g_open = false;
bool g_has_house = false;
bool g_font_scan_pending = true;
bool g_reset_list_scroll = false;
roomcats::MouseRouter g_mouse;
roomcats::CatSort g_sort;
std::vector<int> g_sorted_rows;
bool g_sort_dirty = true;
std::uint64_t g_move_popup_cat = 0;
bool g_move_popup_drawn = false, g_close_move_popup = false;
std::string g_move_feedback;
roomcats::GamepadFrame g_pad_frame;
roomcats::RoomSnapshot g_snapshot;
enum class HouseTab { Furniture, Cats, Rooms, Adventure, Donations, Count };
HouseTab g_house_tab=HouseTab::Cats;
const HpUiApi* g_furniture_api=nullptr;
bool g_furniture_entered=false;
struct FurnitureView {
    unsigned profile=0, room=0, listed_room=UINT_MAX;
    std::uint64_t revision=0;
    bool fit_more=true;
    std::vector<HpUiRoom> rooms;
    std::vector<HpUiPiece> pieces;
} g_furniture;
bool g_roster_open = false, g_roster_apply_requested = false, g_roster_submitted = false;
std::optional<roomcats::RosterGoal> g_roster_requested;
std::optional<roomcats::RosterPlan> g_roster_plan;
roomcats::RosterOptions g_roster_options{{},true};
roomcats::RosterGoal g_roster_goal=roomcats::RosterGoal::Rooms;
std::size_t g_roster_team=0;
int g_donation_preferred=-1;
int g_donation_recipient = -1;
std::uint64_t g_donation_pending_cat = 0;
bool g_donation_confirming = false;
// The host (the DLL's OpenGL, or a test) turns portrait pixels into a texture and frees it again.
using PortraitUpload = ImTextureID (*)(const roomcats::PortraitImage&);
using PortraitRelease = void (*)(ImTextureID);
PortraitUpload g_portrait_upload = nullptr;
PortraitRelease g_portrait_release = nullptr;
std::uint64_t g_selected_cat = 0; // The cat shown in the card pane, on whichever tab is open.
std::vector<roomcats::MutationStanding> g_card_standings;
std::uint64_t g_card_standings_cat = 0;
double g_card_standings_time = -1;
roomcats::RoomSnapshot g_roster_source;
std::string g_roster_feedback;
void CloseRoster() {
    g_roster_open = g_roster_apply_requested = g_roster_submitted = false;
    g_roster_requested.reset();
    g_roster_plan.reset();
    g_roster_goal=roomcats::RosterGoal::Rooms;
    g_roster_team=0;
    g_donation_pending_cat = 0;
    g_donation_confirming = false;
    g_selected_cat = 0;
    g_roster_source = {};
    g_roster_feedback.clear();
}

const roomcats::RosterPlan::Team* SelectedRosterTeam() {
    return g_roster_plan && g_roster_team && g_roster_team<=g_roster_plan->alternatives.size() ?
        &g_roster_plan->alternatives[g_roster_team-1] : nullptr;
}
struct ListView {
    std::array<std::uint64_t,2> ids{};
    std::array<std::string,2> names{};
    std::string child_name;
    roomcats::CatSort sort;
    ImVec2 scroll{};
    bool IsParents() const { return ids[0] || ids[1]; }
    bool screening = false;
} g_view;
std::vector<ListView> g_view_history;
std::optional<ListView> g_pending_parent_view;
bool g_pending_view_back = false, g_view_refresh_requested = false, g_restore_view_scroll = false;
ImVec2 g_list_scroll{};
std::optional<roomcats::NewbornPlan> g_screening_plan;
roomcats::ScreeningChoices g_screening_choices;
roomcats::ScreeningRules g_screening_rules, g_rules_draft;
bool g_rules_popup_drawn=false, g_rules_save_requested=false;
bool g_language_popup_drawn=false;
bool g_language_save_requested=false;
constexpr int kMinFontPercent=75, kMaxFontPercent=150, kFontPercentStep=5;
int g_font_percent = 100;
roomcats::CatGroup g_group = roomcats::CatGroup::None;
bool g_display_popup_drawn=false, g_display_save_requested=false;
bool g_resize_for_font=false;
struct CatTableRow { int cat=-1; std::string label; int count=0; };
std::vector<CatTableRow> g_table_rows;
struct NpcPreview { double time=-1; std::vector<roomcats::NpcChoice> choices; };
std::unordered_map<std::uint64_t,NpcPreview> g_npc_previews;
float ListFontScale() { return g_font_percent / 100.0f; }
void RegisterDisplaySettings();
void ApplyListFontScale() {
    ImGui::SetWindowFontScale(ListFontScale()/ImGui::GetCurrentWindow()->FontWindowScaleParents);
}
std::string g_rules_load_text, g_rules_error;
void RegisterScreeningRulesSettings();
void RegisterLanguageSettings();
bool g_prepare_screening = false, g_confirm_screening = false;
roomcats::ScreeningKind g_prepare_screening_kind = roomcats::ScreeningKind::Newborn;
bool g_screening_submitted = false;
std::uint64_t CurrentRuleFingerprint(roomcats::ScreeningKind kind) {
    return kind==roomcats::ScreeningKind::Adult ? roomcats::RuleFingerprint(g_screening_rules.adult) : roomcats::RuleFingerprint(g_screening_rules.newborn);
}
roomcats::RoomSnapshot ScreeningSnapshot(const roomcats::RoomSnapshot& meta);
bool InScreeningReview() {
    return g_view.screening || std::any_of(g_view_history.begin(),g_view_history.end(),[](const ListView& v) { return v.screening; });
}
bool RequestListBack();
void ResetListViews();
struct TraitHover {
    std::uint64_t cat = 0;
    int group = 0;
    double last_hover = 0;
    ImVec2 source_min{}, source_max{};
    roomcats::MouseRect bounds{};
    bool reset_scroll = false;
} g_trait_hover;
roomcats::MouseRect g_panel_rect{};
}
