void DrawFurnitureActions(const HpUiState& state) {
    using namespace roomcats;
    const bool cats_busy=NewbornBatchActive()||HasPendingCatMove()||HasPendingCatAction();
    auto action=[&](const char* label,HpUiAction command,bool enabled) {
        ImGui::BeginDisabled(!enabled);
        if(ui::Button(label)) g_furniture_api->request(command,g_furniture.profile,g_furniture.fit_more,state.revision);
        ImGui::EndDisabled();
    };
    if(state.searching) {
        char label[96];
        snprintf(label,sizeof(label),"%s  %u / %u",state.deep?Tx("深入搜索"):Tx("正在预览"),state.tested,state.total);
        const float fraction=state.total?static_cast<float>(state.tested)/state.total:0.f;
        action(Tx("取消搜索"),HPUI_CANCEL,true);
        ImGui::SameLine();
        ImGui::ProgressBar(fraction,{-1,ImGui::GetFrameHeight()},label);
        return;
    }
    const float right=ImGui::GetCursorScreenPos().x+ImGui::GetContentRegionAvail().x;
    action(Tx("预览家具"),HPUI_PREVIEW,!state.busy);
    ImGui::SameLine();
    action(Tx("深入搜索"),HPUI_DEEP,!state.busy);
    const auto apply=Tx("应用家具布局"), undo=Tx("撤销家具布局");
    const auto& style=ImGui::GetStyle();
    const float commit_width=ImGui::CalcTextSize(apply).x+ImGui::CalcTextSize(undo).x+4*style.FramePadding.x+2*style.ItemSpacing.x;
    if(right-ImGui::GetItemRectMax().x>=commit_width) ImGui::SameLine();
    action(apply,HPUI_APPLY,state.can_apply&&!cats_busy);
    ImGui::SameLine();
    action(undo,HPUI_UNDO,state.can_undo&&!cats_busy);
}

void DrawFurnitureDetails(const HpUiRoom& room,bool pad_scroll) {
    using namespace roomcats;
    ImGui::TextWrapped("%s  ·  %s",room.name,Tx(room.purpose));
    ImGui::TextWrapped("%s",room.explanation);
    ImGui::Spacing();
    ImGui::TextWrapped("%s %g   ·   %s %g   ·   %s %g",Tx("舒适度"),room.stats[HPUI_COMFORT],
        Tx("刺激"),room.stats[HPUI_STIMULATION],Tx("健康"),room.stats[HPUI_HEALTH]);
    ImGui::TextWrapped("%s %g   ·   %s %g",Tx("吸引力"),room.stats[HPUI_APPEAL],Tx("突变"),room.stats[HPUI_MUTATION]);
    if(room.stats[HPUI_FIGHT_REWARD]||room.stats[HPUI_FIGHT_RISK]||std::strcmp(room.purpose,"Arena")==0)
        ImGui::TextWrapped("%s %g   ·   %s %g",Tx("打斗奖励"),room.stats[HPUI_FIGHT_REWARD],Tx("打斗风险"),room.stats[HPUI_FIGHT_RISK]);
    ImGui::Separator();
    ImGui::Text(Tx("家具清单 · %u 件"),room.pieces);
    if(pad_scroll&&g_pad_frame.scroll_y!=0)
        ImGui::SetScrollY(ImGui::GetScrollY()+g_pad_frame.scroll_y*650*ImGui::GetIO().DeltaTime);
    if(g_furniture.listed_room!=g_furniture.room) {
        g_furniture.pieces.resize(room.pieces);
        const auto count=g_furniture_api->pieces(g_furniture.room,g_furniture.pieces.data(),room.pieces);
        g_furniture.pieces.resize(count);
        g_furniture.listed_room=g_furniture.room;
        g_font_scan_pending=true;
        ImGui::SetScrollY(0);
    }
    for(const auto& piece:g_furniture.pieces) ImGui::TextWrapped("%s",piece.text);
}

void DrawFurniture() {
    using namespace roomcats;
    HpUiState state{};
    if(!g_furniture_api||!g_furniture_api->state(&state)) {
        ImGui::TextWrapped("%s",Tx("家具规划在家园可用。"));
        return;
    }
    if(!g_furniture_entered) {
        g_furniture_entered=true;
        if(state.ready||state.busy) {
            g_furniture.profile=static_cast<unsigned>(state.profile);
            g_furniture.fit_more=state.fit_more!=0;
        } else g_furniture_api->request(HPUI_PREVIEW,g_furniture.profile,g_furniture.fit_more,state.revision);
    }
    ImGui::BeginDisabled(state.busy);
    ImGui::SetNextItemWidth(std::min(ImGui::GetContentRegionAvail().x,ImGui::GetFontSize()*14));
    const auto profile_name=g_furniture_api->profile_text(g_furniture.profile,0);
    if(ui::BeginCombo("##FurnitureGoal",Tx(profile_name))) {
        for(unsigned i=0;i<HP_UI_PROFILE_COUNT;i++) {
            if(ImGui::Selectable(Tx(g_furniture_api->profile_text(i,0)),i==g_furniture.profile)) {
                g_furniture.profile=i;
                g_furniture_api->request(HPUI_PREVIEW,i,g_furniture.fit_more,state.revision);
            }
        }
        ImGui::EndCombo();
    }
    if(ImGui::GetContentRegionAvail().x>=ImGui::GetFontSize()*24) ImGui::SameLine();
    if(ui::Checkbox(Tx("多摆家具"),&g_furniture.fit_more))
        g_furniture_api->request(HPUI_PREVIEW,g_furniture.profile,g_furniture.fit_more,state.revision);
    ImGui::EndDisabled();
    ImGui::TextWrapped("%s",g_furniture_api->profile_text(g_furniture.profile,1));
    DrawFurnitureActions(state);
    if(!state.searching&&state.status[0]) ImGui::TextWrapped("%s",state.status);
    if(state.ready&&state.stored_special) ImGui::TextWrapped(Tx("另有 %u 件特殊家具保留在储藏中。"),state.stored_special);
    if(!state.ready||!state.rooms)return;

    if(g_furniture.revision!=state.revision) {
        g_furniture.revision=state.revision;
        g_furniture.listed_room=UINT_MAX;
        g_furniture.room=std::min(g_furniture.room,state.rooms-1);
        g_furniture.rooms.resize(state.rooms);
        for(unsigned i=0;i<state.rooms;i++)if(!g_furniture_api->room(i,&g_furniture.rooms[i]))return;
    }
    if(g_furniture.room>=g_furniture.rooms.size())return;
    ImGui::Separator();
    const float width=ImGui::GetContentRegionAvail().x;
    bool scroll_details=true;
    if(width>ImGui::GetFontSize()*37) {
        if(ImGui::BeginChild("##FurnitureRooms",{width*.33f,0},ImGuiChildFlags_Borders)) {
            if(ImGui::IsWindowHovered()&&g_pad_frame.scroll_y!=0) {
                ImGui::SetScrollY(ImGui::GetScrollY()+g_pad_frame.scroll_y*650*ImGui::GetIO().DeltaTime);
                scroll_details=false;
            }
            for(unsigned i=0;i<g_furniture.rooms.size();i++) {
                const auto& room=g_furniture.rooms[i];
                const auto label=std::string(room.name)+"\n"+Tx(room.purpose)+"##Room"+std::to_string(i);
                if(ImGui::Selectable(label.c_str(),i==g_furniture.room,0,{0,ImGui::GetTextLineHeightWithSpacing()*2})) g_furniture.room=i;
            }
        }
        ImGui::EndChild();
        ImGui::SameLine();
    } else {
        const auto room_name=[](const HpUiRoom& room){return std::string(room.name)+"  ·  "+Tx(room.purpose);};
        ImGui::SetNextItemWidth(-1);
        if(ui::BeginCombo("##FurnitureRoom",room_name(g_furniture.rooms[g_furniture.room]).c_str())) {
            for(unsigned i=0;i<g_furniture.rooms.size();i++)
                if(ImGui::Selectable(room_name(g_furniture.rooms[i]).c_str(),i==g_furniture.room))g_furniture.room=i;
            ImGui::EndCombo();
        }
    }
    if(ImGui::BeginChild("##FurnitureDetails",{0,0},ImGuiChildFlags_Borders))
        DrawFurnitureDetails(g_furniture.rooms[g_furniture.room],scroll_details);
    ImGui::EndChild();
}
