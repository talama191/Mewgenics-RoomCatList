#include "ui_test_host.hpp"
#include "newborn_test_fixture.hpp"

namespace {
void Frame(int count = 1) {
    for (int i = 0; i < count; ++i) { ImGui::NewFrame(); DrawUi(); PublishMouseCapture(); ImGui::Render(); g_mouse.EndFrame(); }
}

// Mouse over every part of the panel in turn. ImGui reports two visible items with one ID only while one of
// them is hovered, so a plain draw never shows the problem.
bool NoIdConflicts(const char* what) {
    auto* panel = ImGui::FindWindowByName("猫咪列表###RoomCatsPanel");
    if (!panel) { std::cerr << what << ": no panel\n"; return false; }
    auto& io = ImGui::GetIO();
    int hovered = 0;
    for (const float fraction : {.12f, .35f, .6f, .9f}) {
        for (float y = panel->Pos.y + 4; y < panel->Pos.y + panel->Size.y; y += 8) {
            const float x = panel->Pos.x + panel->Size.x * fraction;
            g_mouse.Move(int(x), int(y)); io.AddMousePosEvent(x, y);
            Frame(2);
            if (GImGui->DebugDrawIdConflicts) { std::cerr << what << ": ID conflict with the mouse at " << x << "," << y << "\n"; return false; }
            hovered += GImGui->HoveredIdPreviousFrame != 0;
        }
    }
    g_mouse.Move(-100, -100); io.AddMousePosEvent(-100, -100); Frame(2);
    if (hovered < 8) { std::cerr << what << ": the sweep hardly touched a widget (" << hovered << ")\n"; return false; }
    return true;
}
}

// Every screen, swept with the mouse. A cat can be listed in a breeding pair, its room and the party, so the plans
// are built with cats that appear several times.
int TestRosterIds() {
    using namespace roomcats; using namespace newborn_test;
    ImGui::CreateContext(); ui::Apply(false);
    auto& io = ImGui::GetIO(); io.IniFilename = io.LogFilename = nullptr; io.DisplaySize = {1600, 1000}; io.DeltaTime = 1.0f / 60;
    unsigned char* pixels; int width, height; io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    RegisterDisplaySettings(); RegisterScreeningRulesSettings();
    g_snapshot = House(); g_has_house = g_open = true;
    const char* classes[] = {"Fighter", "Mage", "Hunter", "Thief", "Cleric"};
    for (int i = 0; i < 12; ++i) {
        auto cat = MakeCat(i + 1, i % 5, 48 + i % 4, 51 + i, 3 + i);
        cat.details.collar = classes[i % 5];
        cat.details.good = {{"身体突变", "力量 +1", {}, true, "Body Mutation", "Strength +1"}};
        cat.details.good[0].mutation_slot = 0; cat.details.good[0].mutation_key = std::uint64_t(300) << 32;
        cat.details.good[0].tier = MutationTier::Strong;
        g_snapshot.cats.push_back(cat);
    }
    for (int i = 0; i < 6; ++i) {   // Weak newborns, so the screening review has rows.
        auto cat = MakeCat(100 + i, 1 + i % 3, 30 + i, 40, 1);
        g_snapshot.cats.push_back(cat);
    }

    // Cat list: plain, then grouped, with the card open on a cat.
    SelectHouseTab(HouseTab::Cats);
    Frame(3); SelectCat(3); Frame(3);
    CHECK_NEWBORN(NoIdConflicts("cat list"));
    SetCatGroup(CatGroup::Location); Frame(3);
    CHECK_NEWBORN(NoIdConflicts("cat list by location"));
    SetCatGroup(CatGroup::Class); Frame(3);
    CHECK_NEWBORN(NoIdConflicts("cat list by class"));
    SetCatGroup(CatGroup::None); Frame(3);

    // Rooms plan: cat 2 sits in two pairs, a room and the party.
    SelectHouseTab(HouseTab::Rooms); g_roster_source = g_snapshot; g_roster_requested.reset();
    g_roster_plan.emplace(); g_roster_plan->goal = RosterGoal::Rooms;
    BreedingPair pair; pair.first = 2; pair.second = 3; pair.room = g_snapshot.locations[1].key; pair.mutation_slots = 1;
    pair.mutation_reasons = {"Body mutation: strong carrier.", ""};
    g_roster_plan->pairs.push_back(pair);
    pair.first = 2; pair.second = 4;
    g_roster_plan->pairs.push_back(pair);
    RosterPlan::RoomAssignment room; room.room = g_snapshot.locations[1].key; room.role = RoomRole::Breeding; room.cats = {2, 3, 4};
    g_roster_plan->rooms.push_back(room);
    g_roster_plan->party = {2, 3, 4, 5};
    Frame(4); SelectCat(2); Frame(3);
    CHECK_NEWBORN(NoIdConflicts("rooms plan"));

    // Adventure plan.
    SelectHouseTab(HouseTab::Adventure); g_roster_source = g_snapshot; g_roster_requested.reset();
    g_roster_plan.emplace(); g_roster_plan->goal = RosterGoal::Adventure; g_roster_plan->party = {2, 3, 4, 5};
    g_roster_plan->reasons = {"Front line.", "Fast melee.", "Spell damage.", "Healer."};
    g_roster_plan->mutation_reasons = {"Body mutation: strong carrier.", "", "", ""};
    g_roster_plan->pairs.push_back(pair);
    Frame(4); SelectCat(3); Frame(3);
    CHECK_NEWBORN(NoIdConflicts("adventure plan"));

    // Donations, with the recipient list under the card.
    SelectHouseTab(HouseTab::Donations); g_roster_source = g_snapshot; g_roster_requested.reset(); g_donation_preferred = -1;
    g_roster_plan.emplace();
    for (int i = 0; i < 6; ++i) {
        RosterPlan::Donation donation; donation.cat = std::uint64_t(i + 2); donation.recipients = {0, 2, 4}; donation.reason = "Surplus cat with no standout mutation.";
        g_roster_plan->donations.push_back(donation);
    }
    Frame(4); SelectCat(3); Frame(3);
    CHECK_NEWBORN(NoIdConflicts("donations"));

    // Newborn screening review.
    SelectHouseTab(HouseTab::Cats); g_roster_plan.reset(); Frame(2);
    g_screening_plan = PlanNewbornCats(g_snapshot, 101, g_screening_rules.newborn);
    g_screening_choices.Prepare(*g_screening_plan);
    { ListView view; view.screening = true; g_pending_parent_view = view; ApplyQueuedListView(); }
    ApplyRoomSnapshot(ScreeningSnapshot(g_snapshot), false, 0);
    CHECK_NEWBORN(!g_snapshot.cats.empty());
    Frame(4);
    CHECK_NEWBORN(NoIdConflicts("screening review"));

    g_screening_plan.reset(); g_selected_cat = 0; SelectHouseTab(HouseTab::Cats);
    ImGui::DestroyContext();
    std::cout << "ID conflicts passed: mouse sweeps over the cat list (plain and grouped), rooms, adventure, donations and screening review.\n";
    return 0;
}
