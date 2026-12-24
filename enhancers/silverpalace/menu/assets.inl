// SPDX-License-Identifier: MIT
void AssetGroup(const skin::Skin& theme, int group, std::string* copied) {
    using namespace rats::overlay::detail;
    const float em = ImGui::GetFontSize();
    const float available = ImGui::GetContentRegionAvail().x, col = available*.48f;
    const auto copy = [&](const char* name) {
        ImGui::SetClipboardText(name);
        *copied = name;
    };
    const auto identifier = [&](const char* name, float height, const char* api = "RatsDrawV1") {
        if (ImGui::Selectable(name,*copied == name,ImGuiSelectableFlags_NoAutoClosePopups,{col,height})) copy(name);
        ImGui::SetItemTooltip("Copy %s  /  %s",name,api);
        ImGui::SameLine();
    };
    const auto painting = [&](const char* name, float width, float height) {
        const auto p = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton(name,{width,height+1.6f*em},ImGuiButtonFlags_EnableNav)) copy(name);
        if (!ImGui::IsItemVisible()) return;
        Paint(name,p,{width,height});
        const bool highlight = ImGui::IsItemHovered() || *copied == name;
        const auto color = theme_ui::Color(highlight ? theme_ui::ivory : theme_ui::silver);
        theme_ui::Caption(name,{p.x,p.y+height+.75f*em},width,em,color);
        if (highlight) ImGui::GetWindowDrawList()->AddRect(p,ImGui::GetItemRectMax(),color);
        ImGui::SetItemTooltip("Copy %s  /  RatsPaintV1",name);
    };
    const auto assets = skin::ThemeAssets(theme);
    const auto preview = [&](const char* name) {
        identifier(name,3.4f*em,"RatsTextureV1");
        const float width = std::max(1.f,ImGui::GetContentRegionAvail().x);
        const auto p = ImGui::GetCursorScreenPos();
        ImGui::Dummy({width,3.4f*em});
        if (!ImGui::IsItemVisible()) return;
        const auto sprite = ResolveTexture(assets,&theme,name);
        if (!sprite || sprite.aspect <= 0) {
            ImGui::GetWindowDrawList()->AddText({p.x,p.y+em},ImGui::GetColorU32(ImGuiCol_TextDisabled),"Waiting for artwork");
            return;
        }
        const float h = std::min(3.f*em, width/sprite.aspect);
        const float w = h*sprite.aspect;
        const float x = p.x+width*.5f, y = p.y+1.7f*em;
        ImGui::GetWindowDrawList()->AddImage(ImTextureRef(sprite.texture), {x-w*.5f,y-h*.5f}, {x+w*.5f,y+h*.5f},
            {sprite.u0,sprite.v0}, {sprite.u1,sprite.v1});
    };
    if (group == 0) {
        skin::SeparatorText("Moonlit Sky");
        painting(theme_ui::sky_id,available,8*em);
        skin::SeparatorText("Game textures");
        for (const auto& source : scenery::sources) preview(source.name);
    } else if (group == 1) {
        skin::SeparatorText("Banners");
        for (const auto& item : artwork::headers)
            preview(item.id);
        skin::SeparatorText("Portraits");
        for (const auto& item : artwork::headers)
            if (item.portrait.x) preview((std::string("portrait_")+item.id).c_str());
    } else if (group == 2) {
        ImGui::TextWrapped("Appearance uses Moonlit Sky. Other categories use these crops.");
        for (const auto& item : theme_ui::illustrations::categories)
            if (item.art.scene != scenery::Sky) preview(item.id);
    } else if (group == 3) {
        // The shared API also reserves optional slots for other themes.
        // Only advertise live texture handles here. Drawn versions are
        // available independently through the controls and icons page.
        ImGui::TextWrapped("Buttons, tabs and other drawn elements are under Controls and icons.");
        for (const auto& entry : textures)
            if (assets.*entry.sprite) preview(entry.name);
        for (const auto& item : {artwork::dial,artwork::star,artwork::glow}) preview(item.id);
        preview("font_atlas");
    } else {
        skin::SeparatorText("Drawn icons");
        const float gap = ImGui::GetStyle().ItemSpacing.x;
        const int columns = std::clamp(int((available+gap)/(9*em+gap)),1,3);
        const float width = std::max(1.f,std::floor((available+gap)/columns)-gap);
        int i = 0;
        for (const auto& icon : theme_ui::icons) {
            if (i++%columns) ImGui::SameLine();
            painting(icon.id,width,4.4f*em);
        }
        painting(theme_ui::rail_id,available,2.4f*em);
        skin::SeparatorText("Interactive controls");
        static int selected = 2;
        static constexpr const char* options[]{"Low","Medium","High"};
        identifier("dropdown",ImGui::GetFrameHeight(),"RatsComboV1");
        Combo("##preview_combo",-1.f,&selected,options,int(std::size(options)));
        static float level = .65f, off = 0.f, on = 1.f, toggle = 1.f, number = 4096.f;
        for (const auto& entry : drawings) {
            ImGui::PushID(entry.name);
            identifier(entry.name,ImGui::GetFrameHeight());
            auto* value = entry.field == Field::Number ? &number : entry.slot == skin::Track ? &level : entry.slot == skin::Checked ? &on :
                          entry.slot == skin::Count ? &toggle : &off;
            entry.Draw(entry.example,std::max(1.f,ImGui::GetContentRegionAvail().x),value,0.f,1.f);
            ImGui::PopID();
        }
    }
}

void AssetBrowser(const skin::Skin& theme) {
    static std::string copied;
    if (skin::Button("Asset browser")) {
        copied.clear();
        ImGui::OpenPopup("##theme_assets");
    }
    ImGui::PushStyleColor(ImGuiCol_PopupBg,theme.panel);
    const bool open = ImGui::BeginPopup("##theme_assets");
    ImGui::PopStyleColor();
    if (!open) return;
    const float em = ImGui::GetFontSize();
    const auto display = ImGui::GetIO().DisplaySize;
    ImGui::TextColored(theme.accent,"Asset browser");
    if (!copied.empty()) ImGui::Text("Copied %s", copied.c_str());
    else ImGui::TextDisabled("Click a name to copy its identifier");
    static int group = 0;
    constexpr const char* groups[]{"Backgrounds and layers","Banners and portraits","Category artwork","Interface textures","Controls and icons"};
    ImGui::SetNextItemWidth(std::min(36.f*em,display.x*.85f));
    if (skin::BeginCombo("##asset_group",groups[group])) {
        for (int i = 0; i < IM_ARRAYSIZE(groups); ++i)
            if (skin::ComboOption(groups[i],group == i)) group = i;
        ImGui::EndCombo();
    }
    ImGui::PushID(group);
    if (ImGui::BeginChild("##sprites", {std::min(36.f*em,display.x*.85f),std::min(29.f*em,display.y*.65f)})) {
        AssetGroup(theme,group,&copied);
    }
    ImGui::EndChild();
    ImGui::PopID();
    ImGui::EndPopup();
}
