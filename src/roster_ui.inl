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

void DrawRosterPlanner() {
    using namespace roomcats;
    const auto status = GetCatTransferStatus();
    const bool busy = NewbornBatchActive() || HasPendingCatMove() || HasPendingCatAction();
    ImGui::BeginDisabled(busy);
    if(g_roster_goal==RosterGoal::Adventure) DrawTeamClasses();
    else ImGui::TextWrapped("%s", Tx("猫咪会根据各房间当前的家具属性分配。"));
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
    auto name_with_icon=[&](const Cat& cat) {
        const auto mark=std::find_if(marks.begin(),marks.end(),[&](const auto& next){return next.cat==cat.id;});
        return MarkerGlyph(mark==marks.end()?cat.details.marker:mark->marker)+cat.name;
    };
    if (!plan.message.empty()) ImGui::TextWrapped("%s", plan.message.c_str());
    if (g_roster_submitted) {
        ImGui::Text(Tx("Applied %zu of %zu changes"), status.completed, status.total);
        if (!status.message.empty()) ImGui::TextWrapped("%s", status.message.c_str());
    } else if (moves.empty() && marks.empty() && plan.message.empty()) {
        ImGui::TextDisabled("%s", Tx("猫咪已在合适的位置。"));
    } else if ((!moves.empty() || !marks.empty()) && g_roster_feedback.empty()) {
        ImGui::BeginDisabled(busy||g_roster_requested.has_value());
        if (ui::Button(plan.goal == RosterGoal::Rooms ? Tx("应用房间安排") : Tx("将队伍放进出征箱")))
            g_roster_apply_requested = true;
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextDisabled(Tx("%zu moves · %zu icons"), moves.size(), marks.size());
    }

    ImGui::Separator();
    if (ImGui::BeginChild("##RosterDetails")) {
        if (g_pad_frame.scroll_y != 0)
            ImGui::SetScrollY(ImGui::GetScrollY() + g_pad_frame.scroll_y * 650 * ImGui::GetIO().DeltaTime);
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
            }
            ImGui::Spacing();
        }
        if (cats[0]) {
            constexpr const char* roles[]{"前排", "物理输出", "法术输出", "辅助"};
            ImGui::TextUnformatted(Tx("出征队伍与建议定位"));
            for (std::size_t i = 0; i < cats.size(); ++i)
                if (const auto* cat = RosterCat(cats[i])) {
                    const auto label=plan.classes[i]==PartyClass::Auto?std::string(Tx(roles[i])):ClassLabel(PartyClassName(plan.classes[i]));
                    ImGui::BulletText("%s  ·  %s  ·  %s", label.c_str(),name_with_icon(*cat).c_str(),reasons[i].c_str());
                }
        }
        if (plan.goal==RosterGoal::Rooms) for(const auto& room:plan.rooms) {
            ImGui::Spacing();
            ImGui::Text("%s  ·  %s",RoomLabel(room.room.substr(5)).c_str(),RoomRoleName(room.role));
            for(auto id:room.cats) if(const auto* cat=RosterCat(id)) ImGui::BulletText("%s",name_with_icon(*cat).c_str());
        }
    }
    ImGui::EndChild();
}
