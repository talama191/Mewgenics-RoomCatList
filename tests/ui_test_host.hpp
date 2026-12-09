#pragma once
// Headless tests share production UI only. No Win32/SDL/native-game adapters.
#include "../src/list_ui_state.hpp"
namespace {
void Log(const std::string&) {}
// Portrait textures live in memory here; id 1 is the font atlas, so they start at 2.
std::vector<roomcats::PortraitImage> g_test_portraits;
int g_test_portrait_releases = 0;
ImTextureID UploadTestPortrait(const roomcats::PortraitImage& image) {
    g_test_portraits.push_back(image);
    return static_cast<ImTextureID>(g_test_portraits.size() + 1);
}
void ReleaseTestPortrait(ImTextureID) { ++g_test_portrait_releases; }
const roomcats::PortraitImage* TestPortrait(ImTextureID id) {
    return id >= 2 && id - 2 < g_test_portraits.size() ? &g_test_portraits[static_cast<std::size_t>(id - 2)] : nullptr;
}
void PublishMouseCapture() { g_mouse.SetPanel(g_open && g_has_house,g_panel_rect); }
}
#include "../src/list_ui.inl"

namespace {
// The cat card's child window, scrolled to its last row of buttons.
ImGuiWindow* CardWindow() {
    ImGuiWindow* card=nullptr;
    for(auto* window:GImGui->Windows) if(window->Active&&std::strstr(window->Name,"##CatCard")&&!std::strstr(window->Name,"##CardBody")) card=window;
    return card;
}
// Centre of the card's last button row, `rows_up` rows above the bottom.
ImVec2 CardButton(const ImGuiWindow* card,int rows_up=0) {
    const auto& style=ImGui::GetStyle();
    return {card->WorkRect.Min.x+30,card->DC.CursorMaxPos.y-ImGui::GetFrameHeight()*.5f-rows_up*(ImGui::GetFrameHeight()+style.ItemSpacing.y)};
}
float HouseToolsBodyY(const ImGuiWindow* panel) {
    return panel->WorkRect.Min.y+std::max(28.0f*ListFontScale(),ImGui::GetFrameHeight())+
        ImGui::GetStyle().ItemSpacing.y*2;
}
}
