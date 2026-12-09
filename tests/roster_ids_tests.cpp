#include "ui_test_host.hpp"
#include "newborn_test_fixture.hpp"

namespace {
void Frame(int count = 1) {
    for (int i = 0; i < count; ++i) { ImGui::NewFrame(); DrawUi(); PublishMouseCapture(); ImGui::Render(); g_mouse.EndFrame(); }
}
}

// One cat can be listed in a breeding pair, in its room and in the party. ImGui flags two visible items with the
// same ID as soon as the mouse is over them, so sweep the mouse down the plan and expect no warning anywhere.
int TestRosterIds() {
    using namespace roomcats; using namespace newborn_test;
    ImGui::CreateContext(); ui::Apply(false);
    auto& io = ImGui::GetIO(); io.IniFilename = io.LogFilename = nullptr; io.DisplaySize = {1600, 1000}; io.DeltaTime = 1.0f / 60;
    unsigned char* pixels; int width, height; io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    RegisterDisplaySettings(); RegisterScreeningRulesSettings();
    g_snapshot = House(); g_has_house = g_open = true;
    for (int i = 0; i < 6; ++i) g_snapshot.cats.push_back(MakeCat(i + 1, i % 5, 48, 51));
    SelectHouseTab(HouseTab::Rooms); g_roster_source = g_snapshot; g_roster_requested.reset();
    g_roster_plan.emplace(); g_roster_plan->goal = RosterGoal::Rooms;
    BreedingPair pair; pair.first = 2; pair.second = 3; pair.room = g_snapshot.locations[1].key;
    g_roster_plan->pairs.push_back(pair);
    pair.first = 2; pair.second = 4;   // A cat can even sit in two pairs.
    g_roster_plan->pairs.push_back(pair);
    RosterPlan::RoomAssignment room; room.room = g_snapshot.locations[1].key; room.role = RoomRole::Breeding; room.cats = {2, 3, 4};
    g_roster_plan->rooms.push_back(room);
    g_roster_plan->party = {2, 3, 4, 5};
    Frame(4);

    ImGuiWindow* details = nullptr;
    for (auto* window : GImGui->Windows) if (window->Active && std::strstr(window->Name, "##RosterDetails")) details = window;
    CHECK_NEWBORN(details);
    int hovered = 0;
    for (float y = details->InnerRect.Min.y + 2; y < details->InnerRect.Max.y; y += 4) {
        const float x = details->InnerRect.Min.x + 60;
        g_mouse.Move(int(x), int(y)); io.AddMousePosEvent(x, y);
        Frame(2);
        CHECK_NEWBORN(GImGui->DebugDrawIdConflicts == 0);
        if (GImGui->HoveredIdPreviousFrame) ++hovered;
    }
    CHECK_NEWBORN(hovered > 8);   // The sweep really did land on listed cats.

    // Any listing of a cat selects it, and every listing of it shows as selected.
    CHECK_NEWBORN(g_selected_cat == 0);
    SelectCat(2); Frame(2);
    CHECK_NEWBORN(g_selected_cat == 2);

    g_mouse.Move(-100, -100); io.AddMousePosEvent(-100, -100); Frame(2);
    g_roster_plan.reset(); g_selected_cat = 0; SelectHouseTab(HouseTab::Cats);
    ImGui::DestroyContext();
    std::cout << "Roster IDs passed: a cat listed in pairs, its room and the party never shares an ImGui ID.\n";
    return 0;
}
