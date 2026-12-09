const roomcats::Cat* RosterCat(std::uint64_t id) {
    const auto& cats = g_roster_source.cats;
    const auto found = std::find_if(cats.begin(), cats.end(),
        [id](const roomcats::Cat& cat) { return id == cat.id; });
    return found == cats.end() ? nullptr : &*found;
}

void DrawTeamClasses() {
    using namespace roomcats;
    ImGui::TextUnformatted(Tx("Team composition"));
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
    ImGui::TextWrapped("%s",Tx("Choose collars available for this run. Assign them on the game's collar screen after staging the team."));
}

void DrawBreedingFocus() {
    using namespace roomcats;
    ImGui::SetNextItemWidth(ImGui::GetFontSize()*11);
    auto& focus = g_roster_options.breeding;
    if (ui::BeginCombo(Tx("繁育目标"), BreedingFocusName(focus))) {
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
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
    const auto label = [](PartyClass cls) {
        return cls == PartyClass::Auto ? std::string(Tx("任意职业")) : ClassLabel(PartyClassName(cls));
    };
    auto& target = g_roster_options.breeding_class;
    if (ui::BeginCombo(Tx("突变适用职业"), label(target).c_str(), ImGuiComboFlags_HeightLarge)) {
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

void ScrollRosterDetails() {
    if (!g_mouse.PopupOpen() && g_pad_frame.scroll_y != 0)
        ImGui::SetScrollY(ImGui::GetScrollY() + g_pad_frame.scroll_y * 650 * ImGui::GetIO().DeltaTime);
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
    ImGui::Spacing();
}

std::string DonationRecipientLabel(int npc) {
    return std::string(roomcats::NpcLabel(npc)) + " · " + roomcats::DonationGoalName(npc);
}

constexpr char kDonationDialogTitle[] = "捐赠猫咪###ConfirmRosterDonation";

void DrawDonationDialog(const roomcats::Cat& cat, const roomcats::RosterPlan::Donation& donation, bool busy) {
    using namespace roomcats;
    const auto* title = Tx(kDonationDialogTitle);
    if (!ImGui::IsPopupOpen(title)) return;
    const auto display = ImGui::GetIO().DisplaySize;
    const float width = std::min(440.0f * ListFontScale(), display.x - 32.0f);
    ImGui::SetNextWindowSizeConstraints({width, 0}, {width, display.y - 32.0f});
    ImGui::SetNextWindowPos({display.x * .5f, display.y * .5f}, ImGuiCond_Appearing, {.5f, .5f});
    if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) return;
    ApplyListFontScale();
    ui::WindowPaper(false, false, Tx("捐赠猫咪"));
    ImGui::TextWrapped(Tx("将 %s 送给哪位 NPC？"), cat.name.c_str());
    const auto choices = CatNpcChoices(g_roster_source, cat.id);
    bool selected_available = false;
    for (int npc : donation.recipients) {
        const auto choice = std::find_if(choices.begin(), choices.end(), [npc](const NpcChoice& entry) { return entry.npc == npc; });
        const bool available = choice != choices.end() && choice->enabled;
        ImGui::PushID(npc);
        ImGui::BeginDisabled(busy || !available);
        if (ImGui::RadioButton(DonationRecipientLabel(npc).c_str(), g_donation_recipient == npc))
            g_donation_recipient = npc;
        if (choice != choices.end() && !choice->reason.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("%s", choice->reason.c_str());
        ImGui::EndDisabled();
        ImGui::PopID();
        if (g_donation_recipient == npc) selected_available = available;
    }
    if (!selected_available) ImGui::TextWrapped("%s", Tx("所选NPC当前无法接收此猫。"));
    ImGui::BeginDisabled(busy || !selected_available);
    if (ui::Button(Tx("确认捐赠"))) {
        if (QueueCatAction(g_roster_source, cat.id, CatActionKind::Donate, g_donation_recipient)) {
            g_donation_pending_cat = cat.id;
            g_roster_feedback = Tx("正在移送…");
        } else {
            g_roster_feedback = Tx("猫咪或接收者已变化，正在刷新建议。");
            g_roster_requested = RosterGoal::Donations;
        }
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ui::Button(Tx("取消"))) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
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
    ImGui::SetNextItemWidth(std::min(ImGui::GetContentRegionAvail().x*0.75f, ImGui::GetFontSize()*15));
    const auto preferred = g_donation_preferred < 0 ? std::string(Tx("自动选择NPC")) : DonationRecipientLabel(g_donation_preferred);
    if (ui::BeginCombo(Tx("优先NPC"), preferred.c_str())) {
        if (ImGui::Selectable(Tx("自动选择NPC"), g_donation_preferred < 0)) g_donation_preferred = -1;
        for (int npc = 0; npc < static_cast<int>(recipients.size()); ++npc) {
            if (recipients[npc] && ImGui::Selectable(DonationRecipientLabel(npc).c_str(), g_donation_preferred == npc))
                g_donation_preferred = npc;
        }
        ImGui::EndCombo();
    }
    ImGui::EndDisabled();
    ImGui::TextWrapped("%s", Tx("已保留繁育猫、出征猫和突变丰富的猫。"));
    if (!g_roster_feedback.empty()) ImGui::TextWrapped("%s", g_roster_feedback.c_str());
    if (!g_roster_plan) return;
    if (!g_roster_plan->message.empty()) ImGui::TextWrapped("%s", g_roster_plan->message.c_str());
    if (g_roster_plan->donations.empty()) return;
    ImGui::Separator();
    if (ImGui::BeginChild("##DonationDetails")) {
        ScrollRosterDetails();
        for (const auto& donation : g_roster_plan->donations) {
            const auto* cat = RosterCat(donation.cat);
            if (!cat) continue;
            ImGui::PushID(reinterpret_cast<void*>(static_cast<std::uintptr_t>(cat->id)));
            const auto preferred_npc = std::find(donation.recipients.begin(), donation.recipients.end(), g_donation_preferred);
            const auto recommended = preferred_npc == donation.recipients.end() ? donation.recipients.begin() : preferred_npc;
            const int first = recommended == donation.recipients.end() ? -1 : *recommended;
            const bool disabled = busy || g_roster_requested.has_value();
            const auto name = MarkerGlyph(cat->details.marker) + cat->name;
            const auto* donate_label = Tx("捐赠…");
            const auto& style = ImGui::GetStyle();
            const float donate_width = ImGui::CalcTextSize(donate_label).x + style.FramePadding.x * 2;
            const float name_width = ImGui::GetContentRegionAvail().x - (first >= 0 ? donate_width + style.ItemSpacing.x : 0);
            const auto pos = ImGui::GetCursorScreenPos();
            ImGui::BeginDisabled(disabled);
            if (ImGui::Selectable("##InspectDonationCat", false, 0, {name_width, ImGui::GetFrameHeight()}) &&
                !QueueCatAction(g_roster_source, cat->id, CatActionKind::Inspect))
                g_roster_feedback = Tx("场景或猫咪已变化，操作已取消");
            ImGui::RenderTextClipped({pos.x, pos.y + style.FramePadding.y}, {pos.x + name_width, pos.y + ImGui::GetFrameHeight()},
                                    name.c_str(), name.c_str() + name.size(), nullptr);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s\n%s", cat->name.c_str(), Tx("点击打开猫咪界面"));
            if (first >= 0) {
                ImGui::SameLine();
                if (ui::Button(donate_label)) {
                    g_donation_recipient = first;
                    ImGui::OpenPopup(Tx(kDonationDialogTitle));
                }
            }
            ImGui::EndDisabled();
            if (first >= 0) DrawDonationDialog(*cat, donation, disabled);
            ImGui::TextDisabled(Tx("遗传总计 %lld · 良性突变 %zu"), TotalStats(cat->details.genetic), cat->details.good.size());
            ImGui::TextWrapped("%s", donation.reason.c_str());
            if (first < 0) {
                ImGui::TextWrapped("%s", Tx("暂时保留，当前没有可接收的NPC。"));
            } else {
                ImGui::TextWrapped("%s  ·  %s", Tx("建议接收者"), DonationRecipientLabel(first).c_str());
                if (donation.recipients.size() > 1) {
                    std::string alternatives;
                    for (const int npc : donation.recipients) if (npc != first) {
                        if (!alternatives.empty()) alternatives += " · ";
                        alternatives += DonationRecipientLabel(npc);
                    }
                    ImGui::TextWrapped("%s  %s", Tx("同时可送至"), alternatives.c_str());
                }
            }
            ImGui::Separator();
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
}

void DrawRosterPlanner() {
    using namespace roomcats;
    if (g_roster_goal == RosterGoal::Donations) { DrawDonations(); return; }
    const auto status = GetCatTransferStatus();
    const bool busy = NewbornBatchActive() || HasPendingCatMove() || HasPendingCatAction();
    ImGui::BeginDisabled(busy);
    if(g_roster_goal==RosterGoal::Adventure) DrawTeamClasses();
    else {
        ImGui::TextWrapped("%s", Tx("猫咪会根据各房间当前的家具属性分配。"));
        DrawBreedingFocus();
    }
    if(ui::Button(Tx(g_roster_goal==RosterGoal::Rooms?"重新规划房间":"重新规划队伍"))) g_roster_requested=g_roster_goal;
    if(ImGui::GetContentRegionAvail().x>=ImGui::GetFontSize()*30) ImGui::SameLine();
    if(ui::Checkbox(Tx("为未标记的猫添加图标"),&g_roster_options.mark)) g_roster_requested=g_roster_goal;
    ImGui::EndDisabled();
    ImGui::Spacing();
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
        if (!plan.pairs.empty()) {
            ImGui::TextUnformatted(Tx("留家繁育"));
            for (const auto& pair : plan.pairs) {
                const auto* first = RosterCat(pair.first);
                const auto* second = RosterCat(pair.second);
                if (!first || !second) continue;
                if (plan.goal == RosterGoal::Rooms)
                    ImGui::BulletText("%s + %s  ·  %s", first->name.c_str(), second->name.c_str(),
                        RoomLabel(pair.room.substr(5)).c_str());
                else
                    ImGui::BulletText("%s + %s", first->name.c_str(), second->name.c_str());
                const char* family = Tx(pair.distant_relatives ? "有远亲关系" : pair.incomplete_family ?
                    "未发现共同祖先，部分家谱缺失" : "五代内未发现共同祖先");
                ImGui::Indent();
                ImGui::TextDisabled("%s", family);
                if (pair.mutation_slots) ImGui::TextDisabled(Tx("%d 个可遗传突变部位"), pair.mutation_slots);
                if (!pair.mutation_reasons.front().empty()) {
                    ImGui::TextDisabled("%s", Tx("配对优先突变"));
                    for (const auto& reason : pair.mutation_reasons)
                        if (!reason.empty()) ImGui::TextWrapped("%s", reason.c_str());
                }
                ImGui::Unindent();
            }
            ImGui::Spacing();
        }
        if (cats[0]) {
            ImGui::TextUnformatted(Tx("出征队伍与建议定位"));
            for (std::size_t i = 0; i < cats.size(); ++i)
                if (const auto* cat = RosterCat(cats[i])) {
                    const auto label=plan.classes[i]==PartyClass::Auto?std::string(PartyRoleName(i)):ClassLabel(PartyClassName(plan.classes[i]));
                    ImGui::BulletText("%s  ·  %s  ·  %s", label.c_str(),name_with_icon(*cat).c_str(),reasons[i].c_str());
                    if (!mutations[i].empty()) {
                        ImGui::Indent();
                        ImGui::TextWrapped("%s", mutations[i].c_str());
                        ImGui::Unindent();
                    }
                }
        }
        if (plan.goal==RosterGoal::Rooms) for(const auto& room:plan.rooms) {
            ImGui::Spacing();
            ImGui::Text("%s  ·  %s",RoomLabel(room.room.substr(5)).c_str(),RoomRoleName(room.role));
            for (const auto& relatives : room.close_relatives) {
                const auto* first = RosterCat(relatives[0]);
                const auto* second = RosterCat(relatives[1]);
                if (first && second) ImGui::TextColored(ui::Warning(), Tx("同住近亲：%s 与 %s"),
                                                        first->name.c_str(), second->name.c_str());
            }
            for(auto id:room.cats) if(const auto* cat=RosterCat(id)) ImGui::BulletText("%s",name_with_icon(*cat).c_str());
        }
    }
    ImGui::EndChild();
}
