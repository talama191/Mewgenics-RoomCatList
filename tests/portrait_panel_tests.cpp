#include "ui_test_host.hpp"
#include "newborn_test_fixture.hpp"
#include "portrait_fixture.hpp"

namespace {
void Frame(int count = 1) {
    for (int i = 0; i < count; ++i) { ImGui::NewFrame(); DrawUi(); PublishMouseCapture(); ImGui::Render(); g_mouse.EndFrame(); }
}
}

// The card draws the game's own cat through the host's texture hooks, once per look, and falls back to the schematic.
int TestPortraitCard() {
    using namespace roomcats; using namespace newborn_test; using namespace portrait_test;
    ImGui::CreateContext(); ui::Apply(false);
    auto& io = ImGui::GetIO(); io.IniFilename = io.LogFilename = nullptr; io.DisplaySize = {1600, 1000}; io.DeltaTime = 1.0f / 60;
    unsigned char* pixels; int width, height; io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    RegisterDisplaySettings(); RegisterScreeningRulesSettings();
    g_snapshot = House(); g_has_house = g_open = true;
    constexpr int kCats = 20;
    for (int i = 0; i < kCats; ++i) {
        auto cat = MakeCat(i + 1, i % 5, 48, 51);
        cat.details.art = Art();
        cat.details.art.body.id = 1;
        cat.details.art.palette = i;  // A different row per cat, so every look is distinct.
        g_snapshot.cats.push_back(cat);
    }
    g_snapshot.cats[2].details.art.body.id = 77;      // No such frame: nothing to draw.
    g_snapshot.cats[3].details.art.valid = false;     // The game's part records were not recognised.

    std::array<Type, 8> types;
    FrameSpec body; Op fill; fill.loops = {Square(20)}; body.ops = {fill};
    types[0].frames = {body};
    g_portrait_upload = UploadTestPortrait; g_portrait_release = ReleaseTestPortrait;
    g_portraits.clear(); g_test_portraits.clear(); g_test_portrait_releases = 0;

    // No art file: the card draws its schematic and never asks the host for a texture.
    LoadCatArtFromMemory({});
    SelectCat(1); Frame(3);
    CHECK_NEWBORN(g_test_portraits.empty() && g_portraits.empty());

    CHECK_NEWBORN(LoadCatArtFromMemory(File(types, {{3, {1, 0, 0, 1, 0, 0}}})));
    SelectCat(1); Frame(3);
    CHECK_NEWBORN(g_test_portraits.size() == 1);
    Frame(5);
    CHECK_NEWBORN(g_test_portraits.size() == 1);      // The look is cached, not redrawn every frame.
    SelectCat(2); Frame(3);
    CHECK_NEWBORN(g_test_portraits.size() == 2);
    SelectCat(3); Frame(3); Frame(3);
    CHECK_NEWBORN(g_test_portraits.size() == 2 && g_portraits.size() == 3);   // Not drawable: remembered, no texture.
    SelectCat(4); Frame(3);
    CHECK_NEWBORN(g_test_portraits.size() == 2 && g_portraits.size() == 3);   // Invalid ids never reach the cache.
    for (int id = 5; id <= kCats; ++id) { SelectCat(id); Frame(2); }
    CHECK_NEWBORN(g_portraits.size() == 16 && g_test_portrait_releases == 2); // Cache keeps the 16 latest; two textures were freed.
    const auto uploads = g_test_portraits.size();
    SelectCat(kCats); Frame(2);
    CHECK_NEWBORN(g_test_portraits.size() == uploads);
    SelectCat(1); Frame(3);
    CHECK_NEWBORN(g_test_portraits.size() == uploads + 1);                    // Cat 1 was evicted and is drawn again.

    g_portrait_upload = nullptr;
    g_portraits.clear(); SelectCat(1); Frame(3);
    CHECK_NEWBORN(g_test_portraits.size() == uploads + 1);
    LoadCatArtFromMemory({});
    g_selected_cat = 0; g_portrait_release = nullptr;
    ImGui::DestroyContext();
    std::cout << "Portrait card passed: drawn through the host once per look, cached, evicted, schematic when unavailable.\n";
    return 0;
}
