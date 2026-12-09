const roomcats::Cat* RosterCat(std::uint64_t id) { return FindCat(g_roster_source, id); }

// A combo with its label in front, so a row reads "Breeding focus  Balanced".
bool LabeledCombo(const char* label, const char* preview, float width, ImGuiComboFlags flags = 0) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(width);
    return roomcats::ui::BeginCombo((std::string("##") + label).c_str(), preview, flags);
}

void DrawTeamClasses() {
    using namespace roomcats;
    DrawSectionTitle(Tx("Team composition"));
    for (std::size_t i=0;i<g_roster_options.classes.size();++i) {
        if(i%2) ImGui::SameLine();
        ImGui::PushID(static_cast<int>(i));
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x/(i%2?1.f:2.1f));
        auto& selected=g_roster_options.classes[i];
        const auto label=std::to_string(i+1)+". "+ClassLabel(PartyClassName(selected));
        if(ui::BeginCombo("##TeamClass",label.c_str(),ImGuiComboFlags_HeightLarge)) {
            for(unsigned c=0;c<static_cast<unsigned>(PartyClass::Count);++c) {
                const auto cls=static_cast<PartyClass>(c);
                if(ImGui::Selectable(ClassLabel(PartyClassName(cls)).c_str(),cls==selected)) {
                    selected=cls;
                    g_roster_requested=RosterGoal::Adventure;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::PopID();
    }
    ImGui::TextDisabled("%s",Tx("Collars to use this run. Assign them on the game's collar screen."));
}

void DrawBreedingFocus() {
    using namespace roomcats;
    auto& focus = g_roster_options.breeding;
    if (LabeledCombo(Tx("繁育目标"), BreedingFocusName(focus), ImGui::GetFontSize()*11)) {
        for (unsigned i = 0; i < static_cast<unsigned>(BreedingFocus::Count); ++i) {
            const auto choice = static_cast<BreedingFocus>(i);
            if (ImGui::Selectable(BreedingFocusName(choice), focus == choice)) {
                focus = choice;
                g_roster_requested = g_roster_goal;
            }
        }
        ImGui::EndCombo();
    }
    if (ImGui::GetContentRegionAvail().x >= ImGui::GetFontSize() * 40) ImGui::SameLine();
    const auto label = [](PartyClass cls) {
        return cls == PartyClass::Auto ? std::string(Tx("任意职业")) : ClassLabel(PartyClassName(cls));
    };
    auto& target = g_roster_options.breeding_class;
    if (LabeledCombo(Tx("突变适用职业"), label(target).c_str(), ImGui::GetFontSize() * 10, ImGuiComboFlags_HeightLarge)) {
        for (unsigned c = 0; c < static_cast<unsigned>(PartyClass::Count); ++c) {
            const auto cls = static_cast<PartyClass>(c);
            if (ImGui::Selectable(label(cls).c_str(), cls == target)) {
                target = cls;
                g_roster_requested = g_roster_goal;
            }
        }
        ImGui::EndCombo();
    }
}

void DrawRosterIconLegend(roomcats::RosterGoal goal) {
    using namespace roomcats;
    if (!ImGui::CollapsingHeader(Tx("图标含义"))) return;
    const auto entry = [](const char* marker, const char* label) {
        ImGui::BulletText("%s %s", MarkerGlyph(marker).c_str(), label);
    };
    if (goal == RosterGoal::Rooms) {
        for (const auto role : {RoomRole::Breeding, RoomRole::Arena, RoomRole::Mutation, RoomRole::Strays, RoomRole::General})
            entry(RoomRoleMarker(role), RoomRoleName(role));
        entry("appeal", Tx("手动保护留家"));
    } else {
        for (std::size_t role = 0; role < 4; ++role) entry(PartyRoleMarker(PartyClass::Auto, role), PartyRoleName(role));
        entry(PartyRoleMarker(PartyClass::Thief, 0), Tx("快速近战"));
        entry(PartyRoleMarker(PartyClass::Jester, 0), Tx("通用战术"));
    }
}

std::string DonationRecipientLabel(int npc) {
    return std::string(roomcats::NpcLabel(npc)) + " · " + roomcats::DonationGoalName(npc);
}

// A plan can list one cat several times (in a pair, in its room, in the party), and every visible item needs
// its own ID. The nth listing of a cat in a frame gets the nth ID, so hovering or clicking any of them works.
int CatLinkOccurrence(std::uint64_t cat) {
    static const ImGuiContext* context = nullptr;
    static int frame = -1;
    static std::vector<std::pair<std::uint64_t, int>> seen;
    if (context != ImGui::GetCurrentContext() || frame != ImGui::GetFrameCount()) {
        context = ImGui::GetCurrentContext();
        frame = ImGui::GetFrameCount();
        seen.clear();
    }
    for (auto& entry : seen) if (entry.first == cat) return entry.second++;
    seen.push_back({cat, 1});
    return 0;
}

// A cat's name that previews it in the card pane when clicked.
void DrawCatLink(const roomcats::Cat& cat, const std::string& label) {
    ImGui::PushID(reinterpret_cast<void*>(static_cast<std::uintptr_t>(cat.id)));
    ImGui::PushID(CatLinkOccurrence(cat.id));
    const auto pos = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    if (ImGui::Selectable("##Cat", g_selected_cat == cat.id)) SelectCat(cat.id);
    ImGui::PopID();
    ImGui::PopID();
    const auto tier = BestTier(cat);
    float right = pos.x + width;
    if (tier >= MutationTier::Useful) {
        const char* text = TierName(tier);
        right -= ImGui::CalcTextSize(text).x + ImGui::GetStyle().FramePadding.x;
        ImGui::GetWindowDrawList()->AddText({right, pos.y}, ImGui::GetColorU32(TierColor(tier)), text);
    }
    ImGui::RenderTextClipped(pos, {right - 8, pos.y + ImGui::GetTextLineHeight() + 2}, label.c_str(), nullptr, nullptr);
}

// One suggestion: name, the tier of its best mutation, and why it can go.
bool DrawDonationRow(const roomcats::Cat& cat, const roomcats::RosterPlan::Donation& donation, float width) {
    using namespace roomcats;
    const auto& style = ImGui::GetStyle();
    const float line = ImGui::GetTextLineHeight();
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    ImGui::PushID(reinterpret_cast<void*>(static_cast<std::uintptr_t>(cat.id)));
    const bool pressed = ImGui::Selectable("##Donation", g_selected_cat == cat.id, 0, {width, line * 2 + style.FramePadding.y});
    ImGui::PopID();
    auto* draw = ImGui::GetWindowDrawList();
    const auto name = MarkerGlyph(cat.details.marker) + cat.name;
    float right = pos.x + width - style.FramePadding.x;
    if (!donation.mutations.empty()) {
        const auto& best = donation.mutations.front();
        const char* tier = TierName(best.tier);
        right -= ImGui::CalcTextSize(tier).x;
        draw->AddText({right, pos.y}, ImGui::GetColorU32(TierColor(best.tier)), tier);
    }
    ImGui::RenderTextClipped({pos.x + style.FramePadding.x, pos.y}, {right - 6, pos.y + line}, name.c_str(), nullptr, nullptr);
    const ImVec4 muted = donation.recipients.empty() ? ui::Warning() : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
    ImGui::PushStyleColor(ImGuiCol_Text, muted);
    ImGui::RenderTextClipped({pos.x + style.FramePadding.x, pos.y + line}, {pos.x + width - style.FramePadding.x, pos.y + line * 2},
        donation.reason.c_str(), nullptr, nullptr);
    ImGui::PopStyleColor();
    return pressed;
}

// Recipient choice and the two-step send, under the preview of the selected cat.
void DrawDonationActions(const roomcats::Cat& cat, const roomcats::RosterPlan::Donation& donation, bool busy) {
    using namespace roomcats;
    ImGui::BeginDisabled(busy);
    ImGui::PushTextWrapPos(0);
    ImGui::TextDisabled("%s", donation.reason.c_str());
    ImGui::PopTextWrapPos();
    if (donation.recipients.empty()) {
        ImGui::TextWrapped("%s", Tx("暂时保留，当前没有可接收的NPC。"));
    } else {
        if (std::find(donation.recipients.begin(), donation.recipients.end(), g_donation_recipient) == donation.recipients.end()) {
            const auto preferred = std::find(donation.recipients.begin(), donation.recipients.end(), g_donation_preferred);
            g_donation_recipient = preferred == donation.recipients.end() ? donation.recipients.front() : *preferred;
        }
        const auto choices = CatNpcChoices(g_roster_source, cat.id);
        bool available = false;
        ImGui::TextDisabled("%s", Tx("送给"));
        for (const int npc : donation.recipients) {
            const auto choice = std::find_if(choices.begin(), choices.end(), [npc](const NpcChoice& entry) { return entry.npc == npc; });
            const bool enabled = choice != choices.end() && choice->enabled;
            auto label = DonationRecipientLabel(npc);
            if (npc == donation.recipients.front()) label += std::string("  ") + Tx("(推荐)");
            ImGui::PushID(npc);
            ImGui::BeginDisabled(!enabled);
            if (ImGui::RadioButton(label.c_str(), g_donation_recipient == npc)) { g_donation_recipient = npc; g_donation_confirming = false; }
            if (choice != choices.end() && !choice->reason.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("%s", choice->reason.c_str());
            ImGui::EndDisabled();
            ImGui::PopID();
            if (g_donation_recipient == npc) available = enabled;
        }
        if (!available) ImGui::TextColored(ui::Warning(), "%s", Tx("所选NPC当前无法接收此猫。"));
        char label[192];
        std::snprintf(label, sizeof label, g_donation_confirming ? Tx("确认送给 %s") : Tx("送给 %s"), NpcLabel(g_donation_recipient));
        if (g_donation_confirming)
            ImGui::TextColored(ui::Warning(), Tx("%s 将被永久送走，无法撤销。"), cat.name.c_str());
        ImGui::BeginDisabled(!available);
        if (ui::Button(label)) {
            if (!g_donation_confirming) {
                g_donation_confirming = true;
            } else if (QueueCatAction(g_roster_source, cat.id, CatActionKind::Donate, g_donation_recipient)) {
                g_donation_pending_cat = cat.id;
                g_donation_confirming = false;
                g_roster_feedback = Tx("正在移送…");
            } else {
                g_donation_confirming = false;
                g_roster_feedback = Tx("猫咪或接收者已变化，正在刷新建议。");
                g_roster_requested = RosterGoal::Donations;
            }
        }
        ImGui::EndDisabled();
        if (g_donation_confirming) {
            ImGui::SameLine();
            if (ui::Button(Tx("取消"))) g_donation_confirming = false;
        }
    }
    if (ui::Button(Tx("在游戏中打开")) && !QueueCatAction(g_roster_source, cat.id, CatActionKind::Inspect))
        g_roster_feedback = Tx("场景或猫咪已变化，操作已取消");
    ImGui::EndDisabled();
}

void DrawDonations() {
    using namespace roomcats;
    const bool busy = NewbornBatchActive() || HasPendingCatMove() || HasPendingCatAction();
    ImGui::BeginDisabled(busy);
    if (ui::Button(Tx("刷新捐赠建议"))) g_roster_requested = RosterGoal::Donations;
    std::array<bool, 7> recipients{};
    if (g_roster_plan) for (const auto& donation : g_roster_plan->donations)
        for (int npc : donation.recipients) recipients[npc] = true;
    if (ImGui::GetContentRegionAvail().x >= ImGui::GetFontSize()*29) ImGui::SameLine();
    const auto preferred = g_donation_preferred < 0 ? std::string(Tx("自动选择NPC")) : DonationRecipientLabel(g_donation_preferred);
    if (LabeledCombo(Tx("优先NPC"), preferred.c_str(), std::min(ImGui::GetContentRegionAvail().x*0.5f, ImGui::GetFontSize()*15))) {
        if (ImGui::Selectable(Tx("自动选择NPC"), g_donation_preferred < 0)) g_donation_preferred = -1;
        for (int npc = 0; npc < static_cast<int>(recipients.size()); ++npc) {
            if (recipients[npc] && ImGui::Selectable(DonationRecipientLabel(npc).c_str(), g_donation_preferred == npc))
                g_donation_preferred = npc;
        }
        ImGui::EndCombo();
    }
    ImGui::EndDisabled();
    ImGui::TextDisabled("%s", Tx("已保留繁育猫、出征猫和突变丰富的猫。"));
    if (!g_roster_feedback.empty()) ImGui::TextWrapped("%s", g_roster_feedback.c_str());
    if (!g_roster_plan) return;
    if (!g_roster_plan->message.empty()) ImGui::TextWrapped("%s", g_roster_plan->message.c_str());
    const auto& donations = g_roster_plan->donations;
    if (donations.empty()) return;
    // Preview a cat that is on the list; the first one until the player picks another.
    if (std::none_of(donations.begin(), donations.end(), [](const auto& d) { return d.cat == g_selected_cat && RosterCat(d.cat); })) {
        const auto first = std::find_if(donations.begin(), donations.end(), [](const auto& d) { return RosterCat(d.cat) != nullptr; });
        if (first == donations.end()) return;
        SelectCat(first->cat);
    }
    const auto selected = std::find_if(donations.begin(), donations.end(), [](const auto& d) { return d.cat == g_selected_cat; });
    ImGui::Separator();
    const auto avail = ImGui::GetContentRegionAvail();
    const float scale = ListFontScale();
    const bool side_by_side = avail.x >= 760 * scale;
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    const float pane = std::clamp(avail.x * .38f, kCardPaneMin * scale, kCardPaneMax * scale);
    const ImVec2 list_size = side_by_side ? ImVec2{avail.x - pane - gap, 0} : ImVec2{0, std::max(avail.y * .38f, ImGui::GetTextLineHeight() * 6)};
    if (ImGui::BeginChild("##DonationDetails", list_size)) {
        ScrollRosterDetails();
        const float row_width = ImGui::GetContentRegionAvail().x;
        for (const auto& donation : donations)
            if (const auto* cat = RosterCat(donation.cat))
                if (DrawDonationRow(*cat, donation, row_width)) SelectCat(cat->id);
    }
    ImGui::EndChild();
    if (side_by_side) ImGui::SameLine(0, gap);
    if (BeginCardChild({side_by_side ? pane : 0, 0})) {
        if (const auto* cat = RosterCat(g_selected_cat); cat && selected != donations.end())
            DrawCatCard(*cat, [&] { DrawDonationActions(*cat, *selected, busy || g_roster_requested.has_value()); });
    }
    ImGui::EndChild();
}

void DrawPairs(const roomcats::RosterPlan& plan) {
    using namespace roomcats;
    DrawSectionTitle(Tx("留家繁育"));
    for (const auto& pair : plan.pairs) {
        const auto* first = RosterCat(pair.first);
        const auto* second = RosterCat(pair.second);
        if (!first || !second) continue;
        DrawCatLink(*first, first->name);
        DrawCatLink(*second, second->name + (plan.goal == RosterGoal::Rooms ? "  ·  " + RoomLabel(pair.room.substr(5)) : std::string()));
        ImGui::Indent();
        // A clean family tree is the normal case; only a closer relation or a gap in the tree is worth a line.
        if (pair.distant_relatives || pair.incomplete_family)
            ImGui::TextDisabled("%s", Tx(pair.distant_relatives ? "有远亲关系" : "未发现共同祖先，部分家谱缺失"));
        if (pair.mutation_slots) ImGui::TextDisabled(Tx("%d 个可遗传突变部位"), pair.mutation_slots);
        for (const auto& reason : pair.mutation_reasons)
            if (!reason.empty()) ImGui::TextWrapped("%s", reason.c_str());
        ImGui::Unindent();
        ImGui::Spacing();
    }
}

void DrawRosterPlanner() {
    using namespace roomcats;
    if (g_roster_goal == RosterGoal::Donations) { DrawDonations(); return; }
    const auto status = GetCatTransferStatus();
    const bool busy = NewbornBatchActive() || HasPendingCatMove() || HasPendingCatAction();
    ImGui::BeginDisabled(busy);
    if(g_roster_goal==RosterGoal::Adventure) DrawTeamClasses();
    else DrawBreedingFocus();
    if(ui::Button(Tx(g_roster_goal==RosterGoal::Rooms?"重新规划房间":"重新规划队伍"))) g_roster_requested=g_roster_goal;
    if(ImGui::GetContentRegionAvail().x>=ImGui::GetFontSize()*30) ImGui::SameLine();
    if(ui::Checkbox(Tx("为未标记的猫添加图标"),&g_roster_options.mark)) g_roster_requested=g_roster_goal;
    ImGui::EndDisabled();
    if (!g_roster_feedback.empty()) ImGui::TextWrapped("%s", g_roster_feedback.c_str());
    if (!g_roster_plan) return;
    const auto& plan = *g_roster_plan;
    if(!plan.alternatives.empty()) {
        ImGui::BeginDisabled(busy||g_roster_submitted);
        for(std::size_t i=0;i<=plan.alternatives.size();++i) {
            if(i) ImGui::SameLine();
            const auto label=i?std::string(Tx("Option"))+" "+std::to_string(i+1):std::string(Tx("Best fit"));
            if(ImGui::RadioButton(label.c_str(),g_roster_team==i)) g_roster_team=i;
        }
        ImGui::EndDisabled();
    }
    const auto* team=SelectedRosterTeam();
    const auto& moves=team?team->moves:plan.moves;
    const auto& marks=team?team->marks:plan.marks;
    const auto& cats=team?team->cats:plan.party;
    const auto& reasons=team?team->reasons:plan.reasons;
    const auto& mutations=team?team->mutation_reasons:plan.mutation_reasons;
    auto name_with_icon=[&](const Cat& cat) {
        const auto mark=std::find_if(marks.begin(),marks.end(),[&](const auto& next){return next.cat==cat.id;});
        return MarkerGlyph(mark==marks.end()?cat.details.marker:mark->marker)+cat.name;
    };
    if (!plan.message.empty()) ImGui::TextWrapped("%s", plan.message.c_str());
    if (plan.close_room_pairs)
        ImGui::TextColored(ui::Warning(), Tx("仍有 %zu 对近亲同住，见下方房间名单。"), plan.close_room_pairs);
    if (g_roster_submitted) {
        ImGui::Text(Tx("Applied %zu of %zu changes"), status.completed, status.total);
        if (!status.message.empty()) ImGui::TextWrapped("%s", status.message.c_str());
    } else if (moves.empty() && marks.empty() && plan.message.empty()) {
        ImGui::TextDisabled("%s", Tx("猫咪已在合适的位置。"));
    } else if ((!moves.empty() || !marks.empty()) && g_roster_feedback.empty()) {
        ImGui::BeginDisabled(busy||g_roster_requested.has_value());
        const char* label = moves.empty() ? Tx("应用图标") :
            plan.goal == RosterGoal::Rooms ? Tx("应用房间安排") : Tx("将队伍放进出征箱");
        if (ui::Button(label))
            g_roster_apply_requested = true;
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextDisabled(Tx("%zu moves · %zu icons"), moves.size(), marks.size());
    }

    ImGui::Separator();
    if (ImGui::BeginChild("##RosterDetails")) {
        ScrollRosterDetails();
        DrawRosterIconLegend(plan.goal);
        if (!plan.pairs.empty()) DrawPairs(plan);
        if (cats[0]) {
            DrawSectionTitle(Tx("出征队伍与建议定位"));
            for (std::size_t i = 0; i < cats.size(); ++i)
                if (const auto* cat = RosterCat(cats[i])) {
                    const auto label=plan.classes[i]==PartyClass::Auto?std::string(PartyRoleName(i)):ClassLabel(PartyClassName(plan.classes[i]));
                    DrawCatLink(*cat, label + "  ·  " + name_with_icon(*cat) + "  ·  " + reasons[i]);
                    if (!mutations[i].empty()) {
                        ImGui::Indent();
                        ImGui::TextWrapped("%s", mutations[i].c_str());
                        ImGui::Unindent();
                    }
                }
        }
        if (plan.goal==RosterGoal::Rooms) for(const auto& room:plan.rooms) {
            DrawSectionTitle((RoomLabel(room.room.substr(5))+"  ·  "+RoomRoleName(room.role)).c_str());
            for (const auto& relatives : room.close_relatives) {
                const auto* first = RosterCat(relatives[0]);
                const auto* second = RosterCat(relatives[1]);
                if (first && second) ImGui::TextColored(ui::Warning(), Tx("同住近亲：%s 与 %s"),
                                                        first->name.c_str(), second->name.c_str());
            }
            for(auto id:room.cats) if(const auto* cat=RosterCat(id)) DrawCatLink(*cat,name_with_icon(*cat));
        }
    }
    ImGui::EndChild();
}

void DrawRosterTab() {
    if (g_roster_goal == roomcats::RosterGoal::Donations) { DrawRosterPlanner(); return; }
    DrawWithCardPane("##RosterMain", [] { DrawRosterPlanner(); }, [](const roomcats::Cat& cat) {
        OpenInGameButton(g_roster_source, cat);
    });
}
