// SPDX-License-Identifier: MIT
// Values of -1 inherit independently. Zero is a real choice in both galleries.
constexpr const char* menu_names[]{"Home","UI","Camera","Dialogue","Sound","CVars"};
constexpr const char* artwork_keys[]{"Appearance.Header","Appearance.Background"};
struct Artwork {
    int header = -1, background = -1;
    Artwork Resolve(Artwork parent) const {
        return {header < 0 ? parent.header : header, background < 0 ? parent.background : background};
    }
};

struct Assignment {
    std::string suffix;
    Artwork value;

    void Load(std::string key) {
        suffix = std::move(key);
        value = {};
        rats::config::Get(kConfigSection,(artwork_keys[0]+suffix).c_str(),value.header);
        if (value.header == artwork::retired_trio) value.header = artwork::default_header;
        else if (value.header > artwork::retired_trio) --value.header;
        rats::config::Get(kConfigSection,(artwork_keys[1]+suffix).c_str(),value.background);
        if (value.header < 0 || value.header >= int(std::size(artwork::headers)))
            value.header = suffix.empty() ? artwork::default_header : -1;
        if (value.background != 0 && scenery::LandscapeIndex(value.background) < 0)
            value.background = suffix.empty() ? 0 : -1;
    }
    void Set(bool banner, int choice) {
        int& current = banner ? value.header : value.background;
        if (current == choice) return;
        current = choice;
        const auto key = artwork_keys[banner ? 0 : 1]+suffix;
        if (choice < 0) rats::config::Set(kConfigSection,key.c_str(),static_cast<const char*>(nullptr));
        else rats::config::Set(kConfigSection,key.c_str(),banner && choice >= artwork::retired_trio ? choice+1 : choice);
    }
};

Assignment defaults, enhancer;
std::array<Assignment,std::size(menu_names)> menus;
struct HostTab {
    std::string name;
    Assignment art;
};
std::vector<HostTab> tabs;

// Keep the original hashed header keys for ReShade and addon tabs.
std::string TabSuffix(std::string_view name) {
    uint64_t hash = 14695981039346656037ull;
    for (unsigned char c : name) hash = (hash ^ c) * 1099511628211ull;
    return "." + std::to_string(hash);
}

void LoadArtwork() {
    defaults.Load("");
    enhancer.Load(TabSuffix(rats::addon::name));
    for (size_t i = 0; i < menus.size(); ++i) menus[i].Load(std::string(".Menu.")+menu_names[i]);
    for (auto& tab : tabs) tab.art.Load(TabSuffix(tab.name));
}

Artwork PageArtwork(std::string_view name, int page) {
    if (name == rats::addon::name) {
        const auto base = enhancer.value.Resolve(defaults.value);
        return page >= 0 && size_t(page) < menus.size() ? menus[page].value.Resolve(base) : base;
    }
    for (const auto& tab : tabs)
        if (tab.name == name) return tab.art.value.Resolve(defaults.value);
    auto& tab = tabs.emplace_back(HostTab{std::string(name),{}});
    tab.art.Load(TabSuffix(name));
    return tab.art.value.Resolve(defaults.value);
}

enum class ResetScope { Selected, Enhancer, ReShade, All };

void ResetArtwork(ResetScope scope, const Assignment& selected) {
    for (const auto* key : artwork_keys) {
        const auto clear = [](const std::string& id) {
            rats::config::Set(kConfigSection,id.c_str(),static_cast<const char*>(nullptr));
        };
        if (scope == ResetScope::Selected) {
            clear(key+selected.suffix);
            continue;
        }
        if (scope == ResetScope::All) clear(key);
        if (scope != ResetScope::ReShade) {
            clear(key+enhancer.suffix);
            for (const auto& menu : menus) clear(key+menu.suffix);
        }
        if (scope == ResetScope::Enhancer) continue;
        // Tabs may not have been opened this session. Only numeric suffixes
        // are tab hashes, and the Enhancer's legacy hash belongs to All menus.
        for (const auto& id : rats::config::EnhancerKeys(kConfigSection,std::string(key)+".")) {
            const auto suffix = std::string_view(id).substr(std::strlen(key));
            if (suffix != enhancer.suffix && suffix.size() > 1 && suffix.find_first_not_of("0123456789",1) == suffix.npos)
                clear(id);
        }
    }
    LoadArtwork();
}

// The first two destinations are the global and Enhancer defaults.
// Store the selection by index because discovering a host tab can move tabs.
constexpr int first_tab = 2+int(menus.size());
struct Destination {
    const char* name;
    Assignment* art;
    rats::ui::skin::Glyph icon;
    const char* group;
};

Destination DestinationAt(int index) {
    using G = rats::ui::skin::Glyph;
    constexpr G icons[]{G::Compass,G::Eye,G::Camera,G::Dialogue,G::Sound,G::Sliders};
    static_assert(std::size(icons) == menus.size());
    if (!index) return {"Global defaults",&defaults,G::None,""};
    if (index == 1) return {"All menus",&enhancer,G::None,"Enhancer"};
    if (index < first_tab) return {menu_names[index-2],&menus[index-2],icons[index-2],"Enhancer"};
    auto& tab = tabs[index-first_tab];
    return {tab.name.c_str(),&tab.art,G::Display,"ReShade"};
}

void DrawArtworkReset(const Destination& current) {
    namespace skin = rats::ui::skin;
    const float em = ImGui::GetFontSize(), w = ImGui::GetContentRegionAvail().x;
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    const bool paired = w >= 24*em;
    const float width = paired ? 10*em : w;
    skin::SeparatorText("Artwork by menu",paired ? w-width-gap : w);
    if (paired) ImGui::SameLine();
    static ResetScope scope = ResetScope::Selected;
    constexpr auto id = "Reset artwork";
    if (skin::Button("Reset artwork...",{width,0})) {
        scope = ResetScope::Selected;
        ImGui::OpenPopup(id);
    }
    if (!ImGui::IsPopupOpen(id)) return;
    const auto screen = ImGui::GetIO().DisplaySize;
    const float height = 6*ImGui::GetFrameHeightWithSpacing()+2*ImGui::GetStyle().WindowPadding.y+em*4.4f;
    ImGui::SetNextWindowSize({std::min(em*25,screen.x*.9f),height});
    ImGui::SetNextWindowSizeConstraints({0,0},{screen.x*.9f,screen.y*.85f});
    bool open = true;
    if (!skin::BeginPopupModal(id,&open,ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings)) return;
    const char* options[]{"Current selection","All Enhancer menus","All ReShade tabs","All artwork"};
    for (int i = 0; i < IM_ARRAYSIZE(options); ++i) {
        if (skin::Button(options[i],{-1,0},int(scope) == i ? skin::SelectedTab : skin::Tab))
            scope = static_cast<ResetScope>(i);
    }
    ImGui::Separator();
    constexpr auto default_banner = artwork::headers[artwork::default_header].name;
    switch (scope) {
    case ResetScope::Selected:
        if (current.art == &defaults)
            theme_ui::Status((std::string("Restore ")+default_banner+" and Moonlit Sky as defaults. Keep custom artwork.").c_str());
        else if (current.art == &enhancer)
            theme_ui::Status("Use global defaults for the Enhancer. Keep custom artwork on individual menus.");
        else
            theme_ui::Status((std::string("Reset the banner and background for ")+current.group+" / "+current.name+".").c_str());
        break;
    case ResetScope::Enhancer:
        theme_ui::Status("Clear custom artwork from all six Enhancer menus and use the global defaults.");
        break;
    case ResetScope::ReShade:
        theme_ui::Status("Use global defaults for ReShade and other addon tabs, including unopened tabs.");
        break;
    case ResetScope::All:
        theme_ui::Status((std::string("Restore ")+default_banner+" and Moonlit Sky everywhere. Clear all menu and tab overrides.").c_str());
        break;
    }
    const auto remaining = ImGui::GetContentRegionAvail();
    if (remaining.y > ImGui::GetFrameHeight())
        ImGui::SetCursorPosY(ImGui::GetCursorPosY()+remaining.y-ImGui::GetFrameHeight());
    const float half = std::floor((remaining.x-gap)*.5f);
    if (skin::Button("Cancel",{half,0})) ImGui::CloseCurrentPopup();
    ImGui::SameLine();
    if (skin::Button("Reset",{half,0})) {
        ResetArtwork(scope,*current.art);
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void DrawDestinations(int* selected, bool compact) {
    namespace skin = rats::ui::skin;
    using namespace theme_ui;
    const float em = ImGui::GetFontSize();
    if (compact) {
        const auto item = DestinationAt(*selected);
        const auto label = *selected ? std::string(item.group)+"  /  "+item.name : std::string(item.name);
        ImGui::SetNextItemWidth(-1);
        if (!skin::BeginCombo("##destination",label.c_str(),ImGuiComboFlags_HeightLarge)) return;
    }
    const auto row = [&](int index) {
        const auto item = DestinationAt(index);
        const float width = ImGui::GetContentRegionAvail().x;
        const auto p = ImGui::GetCursorScreenPos();
        ImGui::PushID(index);
        if (ImGui::InvisibleButton("##destination_row",{width,1.8f*em},ImGuiButtonFlags_EnableNav)) {
            *selected = index;
            if (compact) ImGui::CloseCurrentPopup();
        }
        ImGui::PopID();
        const bool active = index == *selected;
        if (compact && active) ImGui::SetItemDefaultFocus();
        if (!ImGui::IsItemVisible()) return;
        const auto q = ImGui::GetItemRectMax();
        const bool hover = ImGui::IsItemHovered() || ImGui::IsItemFocused();
        const auto tint = active || hover ? ivory : silver;
        const float y = (p.y+q.y)*.5f;
        auto* list = ImGui::GetWindowDrawList();
        list->AddRectFilled(p,q,Color(hover ? lapis : ink,.82f));
        if (active) {
            Gilding(p,q,.32f);
            const auto warm = Color(brass,.32f);
            list->AddRectFilledMultiColor(p,q,warm,0,0,warm);
            list->AddLine({p.x+1,p.y},{p.x+1,q.y},Color(ivory),2.f);
        }
        const float x = p.x+em;
        if (index == 0) Seal(x,y,.58f*em,1.f,false);
        else if (index == 1) Star(x,y,em*.44f,Color(tint));
        else Crest(item.icon,x,y,em*.48f,tint);
        Caption(item.name,{x+em,y},width-3.4f*em,em*1.04f,Color(tint),false);
        const auto art = item.art->value;
        const bool custom = index && (art.header >= 0 || art.background >= 0);
        if (custom) skin::Diamond(list,q.x-em*.66f,y,em*.23f,Color(ivory));
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
            if (index) ImGui::SetTooltip("%s\nBanner  %s\nBackground  %s",item.name,
                art.header < 0 ? "Inherited" : "Custom",art.background < 0 ? "Inherited" : "Custom");
            else ImGui::SetTooltip("Used wherever no custom artwork is set.");
        }
    };
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{ImGui::GetStyle().ItemSpacing.x,1});
    row(0);
    skin::SeparatorText("Enhancer");
    for (int i = 1; i < first_tab; ++i) row(i);
    skin::SeparatorText("ReShade");
    if (tabs.empty()) theme_ui::Status("Open a tab to add it here.");
    constexpr int visible_tabs = 7;
    const bool scroll = !compact && tabs.size() > visible_tabs;
    if (!scroll || ImGui::BeginChild("##artwork_tabs",{0,visible_tabs*(em*1.8f+1)}))
        for (int i = 0; i < int(tabs.size()); ++i) row(first_tab+i);
    if (scroll) ImGui::EndChild();
    ImGui::PopStyleVar();
    if (compact) ImGui::EndCombo();
}

void DrawAssignments() {
    namespace skin = rats::ui::skin;
    static int selected_menu = 0;
    static bool banner = true;
    const float em = ImGui::GetFontSize();
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    DrawArtworkReset(DestinationAt(selected_menu));
    const bool wide = ImGui::GetContentRegionAvail().x >= 46*em;
    if (wide) {
        if (!ImGui::BeginTable("##artwork_editor",2,ImGuiTableFlags_NoPadOuterX | ImGuiTableFlags_NoSavedSettings)) return;
        ImGui::TableSetupColumn("Menus",ImGuiTableColumnFlags_WidthFixed,12*em);
        ImGui::TableSetupColumn("Artwork",ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableNextColumn();
    }
    DrawDestinations(&selected_menu,!wide);
    if (wide) ImGui::TableNextColumn();
    const auto item = DestinationAt(selected_menu);
    auto* target = item.art;
    const bool individual = selected_menu >= 2 && selected_menu < first_tab;
    const auto parent = individual ? enhancer.value.Resolve(defaults.value) : defaults.value;
    const float w = ImGui::GetContentRegionAvail().x;
    const auto effective = target->value.Resolve(parent);
    const int landscape = scenery::LandscapeIndex(effective.background);
    const bool paired = w >= 28*em;
    const float width = paired ? std::floor((w-gap)*.5f) : w;
    const float h = em*3.65f;
    for (bool header : {true,false}) {
        if (!header && paired) ImGui::SameLine();
        const auto p = ImGui::GetCursorScreenPos();
        const ImVec2 q{p.x+width,p.y+h};
        const char* title = header ? "Banner" : "Background";
        const bool inherited = (header ? target->value.header : target->value.background) < 0;
        const char* name = header ? artwork::headers[effective.header].name :
            landscape < 0 ? "Moonlit Sky" : scenery::landscapes[landscape];
        if (ImGui::InvisibleButton(header ? "##banner" : "##backdrop",{width,h},ImGuiButtonFlags_EnableNav)) banner = header;
        if (!ImGui::IsItemVisible()) continue;
        auto* list = ImGui::GetWindowDrawList();
        const bool selected = banner == header;
        const auto plate = selected ? theme_ui::lapis : theme_ui::ink;
        const auto edge = theme_ui::Color(selected ? theme_ui::ivory : theme_ui::silver,
                                          selected || ImGui::IsItemHovered() ? 1.f : .4f);
        list->PushClipRect(p,q,true);
        list->AddRectFilled(p,q,theme_ui::Color(plate));
        const ImVec2 start{p.x+width*.4f,p.y};
        if (!header && landscape < 0) {
            list->PushClipRect(start,q,true);
            theme_ui::NightSky(start,q,true);
            list->PopClipRect();
        } else {
            const auto image = header ? artwork::Region(skin::current->panorama.texture,artwork::Catalog(*skin::current)[effective.header].crop)
                : theme_ui::Layer(static_cast<scenery::Layer>(scenery::City+landscape));
            if (image) skin::Cover(image,start,q,theme_ui::Color({1,1,1,1},.9f));
        }
        theme_ui::FadeToArt(start,{p.x+width*.77f,q.y},plate);
        const auto tint = theme_ui::Color(theme_ui::ivory);
        const std::string label = std::string(title)+(inherited ? "  /  Inherited" : selected_menu ? "  /  Custom" : "");
        theme_ui::Caption(label.c_str(),{p.x+.66f*em,p.y+em},width-em,em,tint,false);
        theme_ui::Caption(name,{p.x+.66f*em,p.y+em*2.52f},width-em,em*1.14f,theme_ui::Color({1,1,1,1}),false);
        list->AddRect(p,q,edge,0,0,selected ? 2.f : 1.f);
        if (selected) theme_ui::Star(q.x-.75f*em,p.y+.75f*em,.44f*em,tint);
        list->PopClipRect();
        ImGui::SetItemTooltip("Choose %s artwork",header ? "banner" : "background");
    }
    ImGui::PushID(target->suffix.c_str());
    int choice = banner ? target->value.header : target->value.background;
    const int fallback = selected_menu ? -1 : banner ? artwork::default_header : 0;
    const char* reset = !selected_menu ? "Restore default" : individual ? "Use Enhancer default" : "Use global default";
    const float button = std::max(em*9.f,ImGui::CalcTextSize(reset).x+em);
    const bool inline_reset = w >= button+em*14+gap;
    skin::SeparatorText(banner ? "Banner artwork" : "Background artwork",inline_reset ? w-button-gap : w);
    if (inline_reset) ImGui::SameLine();
    ImGui::BeginDisabled(choice == fallback);
    if (skin::Button(reset,{inline_reset ? button : w,0})) choice = fallback;
    ImGui::EndDisabled();
    if (!banner) {
        choice = theme_ui::BackgroundGallery(choice);
        // Preview the pair here so editing a different tab never requires
        // navigating away to see the two images together.
        if (wide) {
            const auto p = ImGui::GetCursorScreenPos();
            ImGui::Dummy({w,std::min(w*.44f,em*17)});
            if (ImGui::IsItemVisible()) {
                const auto q = ImGui::GetItemRectMax();
                const auto size = theme_ui::HeaderSize(w,em*.58f);
                const ImVec2 top{p.x,p.y+size.y};
                const auto header = artwork::Region(skin::current->panorama.texture,artwork::Catalog(*skin::current)[effective.header].crop);
                theme_ui::DrawHeader(header,p,size,em*.58f,nullptr,item.name);
                auto* list = ImGui::GetWindowDrawList();
                list->PushClipRect(top,q,true);
                const int scene = scenery::LandscapeIndex(choice < 0 ? parent.background : choice);
                if (scene < 0) theme_ui::NightSky(top,q,true);
                else if (const auto art = theme_ui::Layer(static_cast<scenery::Layer>(scenery::City+scene)))
                    skin::Cover(art,top,q);
                else theme_ui::Caption("Waiting for artwork",{p.x,(top.y+q.y)*.5f},w,em,theme_ui::Color(theme_ui::silver));
                list->PopClipRect();
                list->AddRect(p,q,theme_ui::Color(theme_ui::brass,.58f));
            }
        }
    } else if (skin::current->panorama && w >= 11*em) choice = theme_ui::HeaderGallery(choice);
    else {
        ImGui::SetNextItemWidth(-1);
        if (skin::BeginCombo("##banner_choice",artwork::headers[effective.header].name)) {
            for (int i = 0; i < int(std::size(artwork::headers)); ++i)
                if (skin::ComboOption(artwork::headers[i].name,i == choice)) choice = i;
            ImGui::EndCombo();
        }
    }
    target->Set(banner,choice);
    ImGui::PopID();
    if (wide) ImGui::EndTable();
}
