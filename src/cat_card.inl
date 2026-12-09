// In-tool cat preview: a schematic figure, stats and mutations ranked by tier.
// The figure is drawn from the cat's data, not from the game's sprite.
using roomcats::MutationTier;

ImVec4 TierColor(MutationTier tier) {
    const bool paper = roomcats::ui::Active();
    switch (tier) {
    case MutationTier::Elite: return paper ? ImVec4{.47f,.13f,.60f,1} : ImVec4{.82f,.60f,1,1};
    case MutationTier::Strong: return paper ? ImVec4{.09f,.42f,.14f,1} : ImVec4{.56f,.92f,.56f,1};
    case MutationTier::Useful: return paper ? ImVec4{.10f,.30f,.62f,1} : ImVec4{.58f,.78f,1,1};
    case MutationTier::Bad: return paper ? ImVec4{.62f,.10f,.08f,1} : ImVec4{1,.52f,.46f,1};
    default: return paper ? ImVec4{.34f,.32f,.28f,1} : ImVec4{.72f,.72f,.68f,1};
    }
}

const char* TierName(MutationTier tier) {
    switch (tier) {
    case MutationTier::Elite: return roomcats::Tx("顶级");
    case MutationTier::Strong: return roomcats::Tx("强力");
    case MutationTier::Useful: return roomcats::Tx("实用");
    case MutationTier::Bad: return roomcats::Tx("劣质");
    default: return roomcats::Tx("普通");
    }
}

void DrawSectionTitle(const char* text) {
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Text, roomcats::ui::TraitTitle());
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
    ImGui::Separator();
}

void ScrollRosterDetails() {
    if (!g_mouse.PopupOpen() && g_pad_frame.scroll_y != 0)
        ImGui::SetScrollY(ImGui::GetScrollY() + g_pad_frame.scroll_y * 650 * ImGui::GetIO().DeltaTime);
}

ImU32 Alpha(const ImVec4& color, float alpha) {
    return ImGui::GetColorU32({color.x, color.y, color.z, alpha});
}

void DrawTierChip(MutationTier tier) {
    const char* text = TierName(tier);
    const auto size = ImGui::CalcTextSize(text);
    const float pad = 6.0f * ListFontScale();
    const ImVec2 min = ImGui::GetCursorScreenPos(), max{min.x + size.x + pad * 2, min.y + size.y + 2};
    ImGui::Dummy({max.x - min.x, max.y - min.y});
    const auto color = TierColor(tier);
    auto* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(min, max, Alpha(color, .16f), 3);
    draw->AddRect(min, max, Alpha(color, .85f), 3, 0, 1.2f);
    draw->AddText({min.x + pad, min.y + 1}, ImGui::GetColorU32(color), text);
}

// The best tier among a cat's good mutations, Plain when it has none.
MutationTier BestTier(const roomcats::Cat& cat) {
    auto best = MutationTier::Plain;
    for (const auto& trait : cat.details.good) best = std::max(best, trait.tier);
    return best;
}

const roomcats::Cat* FindCat(const roomcats::RoomSnapshot& snapshot, std::uint64_t id) {
    const auto found = std::find_if(snapshot.cats.begin(), snapshot.cats.end(),
        [id](const roomcats::Cat& cat) { return cat.id == id; });
    return found == snapshot.cats.end() ? nullptr : &*found;
}

// The snapshot the current tab is showing: the planner's frozen copy on roster tabs.
const roomcats::RoomSnapshot& ShownSnapshot() { return g_roster_open ? g_roster_source : g_snapshot; }

const roomcats::Cat* SelectedCat() { return g_selected_cat ? FindCat(ShownSnapshot(), g_selected_cat) : nullptr; }

void SelectCat(std::uint64_t id) {
    if (g_selected_cat != id) g_donation_confirming = false;
    g_selected_cat = id;
    g_card_standings_cat = 0;
}

// Where a mutation marker sits on the drawn figure. Left and right parts get their own spot.
ImVec2 SchematicAnchor(unsigned slot) {
    switch (slot) {
    case 0: return {.50f, .60f};
    case 1: return {.50f, .26f};
    case 2: return {.88f, .58f};
    case 3: return {.34f, .90f};
    case 11: return {.28f, .90f};
    case 12: return {.40f, .90f};
    case 4: return {.66f, .90f};
    case 13: return {.60f, .90f};
    case 14: return {.72f, .90f};
    case 6: return {.50f, .24f};
    case 15: return {.40f, .24f};
    case 16: return {.60f, .24f};
    case 7: return {.50f, .17f};
    case 17: return {.40f, .17f};
    case 18: return {.60f, .17f};
    case 8: return {.50f, .07f};
    case 19: return {.32f, .09f};
    case 20: return {.68f, .09f};
    case 9: return {.50f, .35f};
    default: return {.14f, .56f}; // Fur, and anything the game adds later.
    }
}

// The same spots on the game's own cat, measured from its rig (tools/build_cat_art.py bakes the rig).
ImVec2 PortraitAnchor(unsigned slot) {
    switch (slot) {
    case 0: return {.48f, .57f};
    case 1: return {.59f, .45f};
    case 2: return {.32f, .38f};
    case 3: return {.37f, .69f};
    case 11: return {.285f, .70f};
    case 12: return {.447f, .67f};
    case 4: return {.57f, .75f};
    case 13: return {.489f, .77f};
    case 14: return {.643f, .73f};
    case 6: return {.59f, .484f};
    case 15: return {.458f, .484f};
    case 16: return {.73f, .484f};
    case 7: return {.59f, .43f};
    case 17: return {.458f, .43f};
    case 18: return {.73f, .43f};
    case 8: return {.60f, .30f};
    case 19: return {.43f, .33f};
    case 20: return {.76f, .33f};
    case 9: return {.59f, .52f};
    default: return {.52f, .60f}; // Fur, and anything the game adds later.
    }
}

constexpr int kPortraitPixels = 256;
constexpr std::size_t kPortraitCache = 16;
struct PortraitSlot { std::uint64_t signature = 0; ImTextureID texture = 0; std::uint64_t used = 0; };
std::vector<PortraitSlot> g_portraits;
std::uint64_t g_portrait_clock = 0;
int g_portraits_logged = 0;

// One texture per distinct look, drawn the first time it is shown and kept for the most recent cats.
// A look that cannot be drawn is remembered too, so it is not retried every frame.
ImTextureID PortraitFor(const roomcats::CatArt& art) {
    if (!art.valid || !g_portrait_upload || !roomcats::CatArtLoaded()) return 0;
    const auto signature = art.Signature();
    for (auto& slot : g_portraits)
        if (slot.signature == signature) { slot.used = ++g_portrait_clock; return slot.texture; }
    ImTextureID texture = 0;
    roomcats::PortraitImage image;
    const bool drawn = roomcats::RenderCatPortrait(art, kPortraitPixels, image);
    if (drawn) texture = g_portrait_upload(image);
    if (g_portraits_logged < 6) {
        ++g_portraits_logged;
        char line[320];
        std::snprintf(line, sizeof line, "Cat portrait %s: fur %d palette %d body %d/%d head %d/%d tail %d/%d mouth %d legs %d %d arms %d %d eyes %d %d ears %d %d; "
            "words 0x78..0x88 %08X %08X %08X %08X %08X", drawn ? "drawn" : "not drawn", art.texture, art.palette, art.body.id, art.body.texture,
            art.head.id, art.head.texture, art.tail.id, art.tail.texture, art.mouth.id, art.leg[0].id, art.leg[1].id, art.arm[0].id, art.arm[1].id,
            art.eye[0].id, art.eye[1].id, art.ear[0].id, art.ear[1].id, art.header[0], art.header[1], art.header[2], art.header[3], art.header[4]);
        Log(line);
    }
    if (g_portraits.size() >= kPortraitCache) {
        const auto oldest = std::min_element(g_portraits.begin(), g_portraits.end(),
            [](const PortraitSlot& a, const PortraitSlot& b) { return a.used < b.used; });
        if (oldest->texture && g_portrait_release) g_portrait_release(oldest->texture);
        g_portraits.erase(oldest);
    }
    g_portraits.push_back({signature, texture, ++g_portrait_clock});
    return texture;
}

// The fallback figure, drawn from shapes when the game's art is not available.
void DrawSchematicCat(ImVec2 min, ImVec2 size) {
    auto* draw = ImGui::GetWindowDrawList();
    const bool paper = roomcats::ui::Active();
    const ImU32 ink = ImGui::GetColorU32(paper ? roomcats::ui::Ink() : ImVec4{.82f,.80f,.74f,1});
    const ImU32 fur = ImGui::GetColorU32(paper ? ImVec4{.93f,.90f,.80f,1} : ImVec4{.30f,.28f,.25f,1});
    const auto at = [&](float x, float y) { return ImVec2{min.x + x * size.x, min.y + y * size.y}; };
    const float line = std::max(1.5f, 1.6f * ListFontScale());
    // Tail, legs, body, ears, head. Paint order keeps outlines clean.
    draw->AddBezierCubic(at(.76f,.66f), at(.98f,.72f), at(.98f,.42f), at(.90f,.40f), ink, line * 3.4f);
    draw->AddBezierCubic(at(.76f,.66f), at(.98f,.72f), at(.98f,.42f), at(.90f,.40f), fur, line * 1.6f);
    for (const float x : {.30f, .44f, .56f, .70f}) {
        draw->AddRectFilled(at(x - .035f, .74f), at(x + .035f, .94f), fur, 3);
        draw->AddRect(at(x - .035f, .74f), at(x + .035f, .94f), ink, 3, 0, line);
    }
    draw->AddEllipseFilled(at(.50f,.66f), {size.x * .30f, size.y * .17f}, fur);
    draw->AddEllipse(at(.50f,.66f), {size.x * .30f, size.y * .17f}, ink, 0, 32, line);
    draw->AddTriangleFilled(at(.28f,.20f), at(.31f,.01f), at(.45f,.12f), fur);
    draw->AddTriangleFilled(at(.72f,.20f), at(.69f,.01f), at(.55f,.12f), fur);
    draw->AddTriangle(at(.28f,.20f), at(.31f,.01f), at(.45f,.12f), ink, line);
    draw->AddTriangle(at(.72f,.20f), at(.69f,.01f), at(.55f,.12f), ink, line);
    draw->AddEllipseFilled(at(.50f,.28f), {size.x * .23f, size.y * .17f}, fur);
    draw->AddEllipse(at(.50f,.28f), {size.x * .23f, size.y * .17f}, ink, 0, 32, line);
    for (const float x : {.41f, .59f}) draw->AddCircleFilled(at(x,.26f), size.x * .018f, ink);
    draw->AddTriangleFilled(at(.48f,.32f), at(.52f,.32f), at(.50f,.345f), ink);
    draw->AddLine(at(.50f,.345f), at(.50f,.37f), ink, line * .8f);
    draw->AddBezierQuadratic(at(.45f,.385f), at(.48f,.405f), at(.50f,.37f), ink, line * .8f);
    draw->AddBezierQuadratic(at(.55f,.385f), at(.52f,.405f), at(.50f,.37f), ink, line * .8f);
}

// The cat as the game draws it, or the schematic when its art is missing, with a marker on every part that carries a good mutation.
void DrawCatFigure(const roomcats::Cat& cat, ImVec2 size) {
    const ImVec2 min = ImGui::GetCursorScreenPos();
    ImGui::Dummy(size);
    auto* draw = ImGui::GetWindowDrawList();
    const bool paper = roomcats::ui::Active();
    const ImU32 ink = ImGui::GetColorU32(paper ? roomcats::ui::Ink() : ImVec4{.82f,.80f,.74f,1});
    const float line = std::max(1.5f, 1.6f * ListFontScale());
    const auto portrait = PortraitFor(cat.details.art);
    ImVec2 origin = min, extent = size;
    if (portrait) {
        // The game's black outlines need a light plate to read on the dark theme.
        const float side = std::min(size.x, size.y);
        origin = {min.x + (size.x - side) / 2, min.y + (size.y - side) / 2};
        extent = {side, side};
        draw->AddRectFilled(origin, {origin.x + side, origin.y + side},
            ImGui::GetColorU32(paper ? ImVec4{.97f,.95f,.88f,1} : ImVec4{.86f,.83f,.75f,1}), 8);
        draw->AddImage(portrait, origin, {origin.x + side, origin.y + side});
    } else {
        DrawSchematicCat(min, size);
    }
    draw->AddText({min.x + .04f * size.x, min.y + .02f * size.y}, ImGui::GetColorU32(ImGuiCol_TextDisabled),
        roomcats::ClassGlyph(cat.details.collar).c_str());

    struct Marker { const roomcats::Trait* trait; ImVec2 center; };
    std::vector<Marker> markers;
    for (const auto& trait : cat.details.good) {
        if (trait.mutation_slot >= roomcats::kNoMutationSlot) continue;
        const auto anchor = portrait ? PortraitAnchor(trait.mutation_slot) : SchematicAnchor(trait.mutation_slot);
        markers.push_back({&trait, {origin.x + anchor.x * extent.x, origin.y + anchor.y * extent.y}});
    }
    const float radius = std::max(5.0f, 5.5f * ListFontScale());
    const Marker* hovered = nullptr;
    for (const auto& marker : markers) {
        const auto color = TierColor(marker.trait->tier);
        const bool hover = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(
            {marker.center.x - radius - 3, marker.center.y - radius - 3}, {marker.center.x + radius + 3, marker.center.y + radius + 3});
        if (hover) hovered = &marker;
        draw->AddCircleFilled(marker.center, radius + (hover ? 2.0f : 0.0f), ImGui::GetColorU32(color));
        draw->AddCircle(marker.center, radius + 1.5f, paper ? ImGui::GetColorU32(ImVec4{1,1,.95f,1}) : ink, 0, line);
    }
    if (hovered) {
        ImGui::BeginTooltip();
        DrawTierChip(hovered->trait->tier);
        ImGui::SameLine();
        ImGui::TextUnformatted(roomcats::TraitName(*hovered->trait).c_str());
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 22);
        ImGui::TextUnformatted(roomcats::TraitEffect(*hovered->trait).c_str());
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

void DrawStatRows(const roomcats::CatDetails& details, float width) {
    constexpr const char* names[] = {"力量", "敏捷", "体质", "智力", "速度", "魅力", "幸运"};
    const float line = ImGui::GetTextLineHeight();
    float label = 0;
    for (const char* name : names) label = std::max(label, ImGui::CalcTextSize(roomcats::Tx(name)).x);
    label += 8;
    const float number = ImGui::CalcTextSize("00 (00)").x + 4;
    const float bar_width = std::clamp(width - label - number, 20.0f, 190.0f * ListFontScale());
    auto* draw = ImGui::GetWindowDrawList();
    for (int stat = 0; stat < 7; ++stat) {
        const auto pos = ImGui::GetCursorScreenPos();
        ImGui::Dummy({width, line + 2});
        const float real = static_cast<float>(details.real[stat]), genetic = static_cast<float>(details.genetic[stat]);
        const ImVec2 bar_min{pos.x + label, pos.y + line * .3f}, bar_max{pos.x + label + bar_width, pos.y + line * .8f};
        const float scale = bar_width / 14.0f;
        draw->AddRectFilled(bar_min, bar_max, ImGui::GetColorU32(ImGuiCol_FrameBg), 2);
        draw->AddRectFilled(bar_min, {bar_min.x + std::clamp(real, 0.0f, 14.0f) * scale, bar_max.y},
            ImGui::GetColorU32(StatValueColor(real, 7)), 2);
        const float tick = bar_min.x + std::clamp(genetic, 0.0f, 14.0f) * scale;
        draw->AddLine({tick, bar_min.y - 2}, {tick, bar_max.y + 2}, ImGui::GetColorU32(ImGuiCol_Text), 2);
        draw->AddText(pos, ImGui::GetColorU32(ImGuiCol_TextDisabled), roomcats::Tx(names[stat]));
        const auto text = std::to_string(details.real[stat]) + " (" + std::to_string(details.genetic[stat]) + ")";
        draw->AddText({pos.x + label + bar_width + 6, pos.y}, ImGui::GetColorU32(ImGuiCol_Text), text.c_str());
    }
}

const roomcats::MutationStanding* StandingFor(std::uint64_t key) {
    const auto found = std::find_if(g_card_standings.begin(), g_card_standings.end(),
        [key](const roomcats::MutationStanding& standing) { return standing.key == key; });
    return found == g_card_standings.end() ? nullptr : &*found;
}

// A single room, a parents view or a review table shows only some of the house, so "better cats carry it" would mislead there.
bool StandingsAreReliable() { return g_roster_open || (!g_snapshot.room && !g_view.IsParents() && !g_view.screening); }

void RefreshCardStandings(const roomcats::Cat& cat) {
    if (g_card_standings_cat == cat.id && ImGui::GetTime() - g_card_standings_time < 1.0) return;
    g_card_standings = StandingsAreReliable() ? roomcats::MutationStandings(ShownSnapshot(), cat, g_roster_options)
                                              : std::vector<roomcats::MutationStanding>{};
    g_card_standings_cat = cat.id;
    g_card_standings_time = ImGui::GetTime();
}

std::string StandingNote(const roomcats::MutationStanding& standing, const std::string& best_name) {
    if (standing.carriers <= 1) return roomcats::Tx("只有这只猫有");
    char text[160];
    if (!standing.better) std::snprintf(text, sizeof text, roomcats::Tx("最佳携带者（共 %d 只携带）"), standing.carriers);
    else std::snprintf(text, sizeof text, roomcats::Tx("已有 %d 只更好的猫携带（最佳：%s）"), standing.better, best_name.c_str());
    return text;
}

void DrawMutationList(const roomcats::Cat& cat) {
    using namespace roomcats;
    std::vector<const Trait*> good;
    for (const auto& trait : cat.details.good) good.push_back(&trait);
    std::stable_sort(good.begin(), good.end(), [](const Trait* a, const Trait* b) { return TraitPower(*a) > TraitPower(*b); });
    ImGui::TextDisabled("%s", Tx("突变"));
    if (good.empty()) ImGui::TextDisabled("%s", Tx("无"));
    for (const auto* trait : good) {
        ImGui::PushID(trait);
        DrawTierChip(trait->tier);
        ImGui::SameLine();
        ImGui::TextUnformatted(TraitName(*trait).c_str());
        const auto* standing = StandingFor(trait->mutation_key);
        if (trait->tier >= MutationTier::Useful) {   // "Worth 0" on a plain mutation says nothing.
            ImGui::SameLine();
            ImGui::TextDisabled(Tx("价值 %d"), standing ? standing->raw : TraitPower(*trait));
        }
        ImGui::Indent(8);
        ImGui::PushTextWrapPos(0);
        ImGui::TextUnformatted(TraitEffect(*trait).c_str());
        if (standing && standing->raw > 0) {
            const auto* best = FindCat(ShownSnapshot(), standing->best_carrier);
            auto note = StandingNote(*standing, best ? best->name : std::string("?"));
            if (standing->value < standing->raw) note += std::string(" · ") + Tx("计为") + " " + std::to_string(standing->value);
            ImGui::PushStyleColor(ImGuiCol_Text, standing->better ? ui::Warning() : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TextUnformatted(note.c_str());
            ImGui::PopStyleColor();
        }
        ImGui::PopTextWrapPos();
        ImGui::Unindent(8);
        ImGui::PopID();
    }
    for (const auto* group : {&cat.details.bad, &cat.details.diseases}) {
        for (const auto& trait : *group) {
            DrawTierChip(MutationTier::Bad);
            ImGui::SameLine();
            ImGui::TextUnformatted(TraitName(trait).c_str());
            ImGui::Indent(8);
            ImGui::PushTextWrapPos(0);
            ImGui::TextDisabled("%s", TraitEffect(trait).c_str());
            ImGui::PopTextWrapPos();
            ImGui::Unindent(8);
        }
    }
}

float g_card_footer_height = 0; // Last frame's height of the pinned action area under the card body.

void DrawCatCardBody(const roomcats::Cat& cat) {
    using namespace roomcats;
    const float scale = ListFontScale();
    ImGui::PushTextWrapPos(0);
    const auto name = MarkerGlyph(cat.details.marker) + cat.name;
    ImGui::TextUnformatted(name.c_str());
    ImGui::PopTextWrapPos();
    if (!cat.details.valid) { ImGui::TextDisabled("%s", Tx("详情暂不可用。")); return; }
    ImGui::TextDisabled("%s · %s · %s %d", ClassLabel(cat.details.collar).c_str(), FormatSexOrientation(cat.details).c_str(),
        Tx("年龄"), cat.details.age);
    if (!cat.location_label.empty()) ImGui::TextDisabled("%s", cat.location_label.c_str());
    RefreshCardStandings(cat);
    const float avail = ImGui::GetContentRegionAvail().x;
    const bool wide = avail >= 330 * scale;
    const float figure = wide ? std::min(avail * .42f, 170 * scale) : std::min(avail, 190 * scale);
    ImGui::BeginGroup();
    DrawCatFigure(cat, {figure, figure * .92f});
    ImGui::EndGroup();
    if (wide) ImGui::SameLine();
    ImGui::BeginGroup();
    DrawStatRows(cat.details, wide ? avail - figure - ImGui::GetStyle().ItemSpacing.x : avail);
    ImGui::PushTextWrapPos(0);
    ImGui::TextDisabled("%s", Tx("条为真实，竖线为遗传。"));
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    ImGui::Spacing();
    if (cat.parents.valid && (cat.parents.ids[0] || cat.parents.ids[1]))
        ImGui::TextDisabled("%s %s × %s", Tx("父母"), cat.parents.names[0].empty() ? Tx("未知") : cat.parents.names[0].c_str(),
            cat.parents.names[1].empty() ? Tx("未知") : cat.parents.names[1].c_str());
    ImGui::Separator();
    DrawMutationList(cat);
    ImGui::Spacing();
}

// Draws the card for `cat` in the current child region: the facts scroll, `actions` stays pinned underneath.
template<class Actions>
void DrawCatCard(const roomcats::Cat& cat, Actions&& actions) {
    ImGui::BeginChild("##CardBody", {0, g_card_footer_height > 0 ? -g_card_footer_height : 0});
    ScrollRosterDetails();
    DrawCatCardBody(cat);
    ImGui::EndChild();
    const float top = ImGui::GetCursorPosY();
    ImGui::Separator();
    actions();
    g_card_footer_height = ImGui::GetCursorPosY() - top + ImGui::GetStyle().ItemSpacing.y;
}

constexpr float kCardPaneMin = 330.0f, kCardPaneMax = 520.0f, kNarrowWindow = 880.0f;

// The game's own cat panel, for what the card cannot show.
bool OpenInGameButton(const roomcats::RoomSnapshot& snapshot, const roomcats::Cat& cat) {
    const bool busy = cat.record_only || roomcats::NewbornBatchActive() || roomcats::HasPendingCatMove() || roomcats::HasPendingCatAction();
    ImGui::BeginDisabled(busy);
    const bool clicked = roomcats::ui::Button(roomcats::Tx("在游戏中打开"));
    ImGui::EndDisabled();
    if (cat.record_only && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("%s", roomcats::Tx("此猫不在家园，无法打开家园详情。"));
    return clicked && roomcats::QueueCatAction(snapshot, cat.id, roomcats::CatActionKind::Inspect);
}

void DrawCatTabActions(const roomcats::Cat& cat) {
    OpenInGameButton(g_snapshot, cat);
    ImGui::SameLine();
    if (roomcats::ui::Button(roomcats::Tx("关闭预览"))) g_selected_cat = 0;
}

// The card's own child window: padded paper, scrolled by the gamepad. The caller ends it with EndChild.
bool BeginCardChild(ImVec2 size) {
    const float scale = ListFontScale();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {12 * scale, 10 * scale});
    const bool open = ImGui::BeginChild("##CatCard", size, ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PopStyleVar();
    if (!open) return false;
    auto* window = ImGui::GetCurrentWindow();
    const ImVec2 end{window->Pos.x + window->Size.x, window->Pos.y + window->Size.y};
    if (roomcats::ui::Active()) roomcats::ui::DrawSkin(window->DrawList, roomcats::ui::Tooltip, window->Pos, end);
    else window->DrawList->AddRectFilled(window->Pos, end, ImGui::GetColorU32(ImGuiCol_FrameBg));
    return true;
}

// Shows the main region and, beside it, the card of the selected cat. A narrow window shows the card alone.
template<class Main, class Actions>
void DrawWithCardPane(const char* main_id, Main&& main, Actions&& actions) {
    const auto* cat = SelectedCat();
    if (!cat) { main(); return; }
    const float scale = ListFontScale();
    const auto avail = ImGui::GetContentRegionAvail();
    const bool narrow = avail.x < kNarrowWindow * scale;
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    const float pane = narrow ? avail.x : std::clamp(avail.x * .32f, kCardPaneMin * scale, kCardPaneMax * scale);
    if (!narrow) {
        if (ImGui::BeginChild(main_id, {avail.x - pane - gap, 0})) main();
        ImGui::EndChild();
        ImGui::SameLine(0, gap);
    }
    if (BeginCardChild({pane, 0})) {
        if (narrow && roomcats::ui::Button(roomcats::Tx("返回名单##CardBack"))) g_selected_cat = 0;
        DrawCatCard(*cat, [&] { actions(*cat); });
    }
    ImGui::EndChild();
}
