// SPDX-License-Identifier: MIT
const char* kCVarSharePrefix="WuWa-CVars";
const char* kCVarShareName="WuWa";
#include "cvar_fixture.hpp"
void DrawCVarPresets(std::string*){}
#include <rats/cvars/editor.inl>

int main() {
    {
        CVarCategoryTree tree;
        tree.Add("Photo / Lighting / Indoor / Shadows / Distance",{1,2});
        tree.Add("Other",{3});
        tree.Add("Photo / Lighting / Outdoor",{4});
        tree.Add("Photo / Lighting",{5});
        tree.Add("Photo / Lighting / Indoor / Shadows / Quality",{6});
        const auto& lighting=tree.nodes.at(tree.paths.at("Photo / Lighting"));
        assert(lighting.depth==2 && lighting.direct==std::vector<size_t>{5});
        assert((lighting.visible==std::vector<size_t>{1,2,4,5,6}));
        std::vector<std::string> seen;
        tree.Visit([&](const auto& node){seen.push_back(node.title);return node.title!="Indoor";});
        assert((seen==std::vector<std::string>{"Photo","Lighting","Indoor","Outdoor","Other"}));
        assert(CVarCategoryContains("Photo / Lighting","Photo / Lighting / Indoor / Shadows"));
        assert(!CVarCategoryContains("Photo / Light","Photo / Lighting"));
    }
    std::vector<CVarDraft> drafts;
    std::string error;
    assert(ParseCVarBatch("r.Color.OutputSaturation=0.25, r.Color.OutputContrast 1.2\ns.Example=1,2,3",&drafts,&error));
    assert(drafts.size()==3 && drafts[0].value==.25 && drafts[1].value==1.2);
    assert(drafts[2].text && drafts[2].literal=="1,2,3");
    assert(ParseCVarBatch("s.Example=\" 1,2,3 \"\nr.ReadOnly",&drafts,&error));
    assert(drafts[0].literal==" 1,2,3 " && !drafts[1].has_value && !drafts[1].enabled);
    assert(!ParseCVarBatch("r.Test=1\nR.Test=2",&drafts,&error));
    assert(!ParseCVarBatch("r.Test=\"unfinished",&drafts,&error));
    assert(!ParseCVarBatch("r.Test=nan",&drafts,&error));
    const auto first=AddCVar("r.Color.OutputSaturation");
    const auto second=AddCVar("r.Color.OutputContrast");
    const auto third=AddCVar("s.Example");
    auto& a=console_graphics_settings[first];
    a.saved=true;a.value=.25;a.value_valid=true;a.enabled=true;a.widget=GraphicsWidget::Slider;
    a.label="Saturation";a.category="Color";a.minimum=0;a.maximum=2;
    a.combined=true;a.group_value=.25;
    graphics_controls[first].hotkey=0x142;
    auto& b=console_graphics_settings[second];
    b.saved=true;b.value=1;b.value_valid=true;b.linked_to=first;b.linked_scale=2;b.linked_offset=.5;
    b.category="Color";
    auto& c=console_graphics_settings[third];
    c.saved=true;c.kind=console::Kind::String;c.text=std::make_unique<CVarText>();c.text->value=" 1,2,3 ";
    c.category="Text";
    cvar_control_order={"s.Example","r.Color.OutputSaturation"};cvar_category_order={"Text","Color"};
    cvar_control_reverse=true;cvar_category_sort=1;
    std::vector<SharedCVar> rows;
    SharedCVarLayout layout;
    const auto legacy=ExportCVarSetup();
    assert(legacy.starts_with("WuWa-CVars/2 "));
    assert(ParseCVarSetup(legacy.c_str(),&rows,&error,&layout));
    assert(rows.size()==3 && rows[0].hotkey==0x142 && rows[1].linked_to==0 && rows[1].linked_scale==2);
    assert(rows[2].is_text && rows[2].text==" 1,2,3 " && layout.controls[0]=="s.Example");
    assert(layout.control_reverse && layout.category_sort==1);
    assert(ReviewCVarImport(&rows,false,false).CanApply(false));
    {
        std::vector<SharedCVar> partial;
        auto review=ReviewCVarImport(&partial,false,false,{b.name});
        assert((review.keep==std::vector<size_t>{first,second}));
        assert((review.remove==std::vector<size_t>{third}));
        assert(ReviewCVarImport(&partial,true,true,{b.name}).remove.empty());
        assert(ReviewCVarImport(&partial,false,false).remove.size()==3);
        partial.push_back(rows[2]);
        partial[0].hotkey=0x142;
        assert(!ReviewCVarImport(&partial,false,false,{b.name}).CanApply(false));
        partial[0]=rows[0];
        partial[0].label="New group";
        assert(!ReviewCVarImport(&partial,false,false,{b.name}).CanApply(true));
    }
    rows[0].hotkey=0x141;
    auto review=ReviewCVarImport(&rows,false,false);
    assert(review.error.empty() && !review.CanApply(false) && review.CanApply(true));
    assert((review.shared_hotkeys.at(0x141)==std::vector<std::string>{"Hide UI","FPS limit",a.name}));
    assert(ReviewCVarImport(&rows,true,false).shared_hotkeys.empty()); // Append keeps the current key.
    rows[0].hotkey=0x142;
    rows[2].hotkey=0x142;
    review=ReviewCVarImport(&rows,false,false);
    assert(!review.CanApply(false) && review.CanApply(true) && review.shared_hotkeys.at(0x142).size()==2);
    // Replacing an old assignment with a different owner creates no sharing.
    rows[0].hotkey=0;
    assert(ReviewCVarImport(&rows,false,false).CanApply(false));
    CVarReviewDialog dialog;
    dialog.pending={rows[2]};dialog.pending.front().name="s.Other";
    dialog.Refresh();
    assert(!dialog.review.CanApply(false) && dialog.review.shared_hotkeys.at(0x142).size()==2);
    dialog.allow_sharing=true;
    dialog.pending.front().hotkey=0x141;
    dialog.Refresh();
    assert(!dialog.allow_sharing && !dialog.review.CanApply(false));
    const int target=kGraphicsHotkeyBase+static_cast<int>(third);
    // A warning-only binding can share a key across features without replacing any owner.
    hotkey_capture.warn_only=true;
    hotkey_capture.Begin(target,1);
    OfferHotkey(0x141);
    assert(!hotkey_capture.Active() && !hotkey_capture.pending && hotkey_capture.warning_id==target);
    assert(graphics_controls[third].hotkey==0x141 && hotkey_capture.owners.size()==2);
    assert(!dialog.allow_sharing && dialog.CanApply());
    dialog.review.error="Invalid setup";
    assert(!dialog.CanApply());
    dialog.review.error.clear();
    hotkey_capture.Begin(target,2);
    OfferHotkey(0x142);
    assert(hotkey_capture.owners.size()==1 && hotkey_capture.warning_id==target);
    assert(graphics_controls[first].hotkey==0x142 && graphics_controls[third].hotkey==0x142);
    hotkey_capture.Begin(target,3);
    OfferHotkey(0);
    assert(!graphics_controls[third].hotkey && graphics_controls[first].hotkey==0x142);
    assert(hotkey_capture.owners.empty() && hotkey_capture.warning_id!=target && hotkey_capture.warn_only);
    hotkey_capture.warn_only=false;
    assert(!dialog.CanApply());
    hotkey_capture.Begin(target,1);
    OfferHotkey(0x43);
    assert(!hotkey_capture.Active() && graphics_controls[third].hotkey==0x43);
    hotkey_capture.Begin(target,2);
    OfferHotkey(0x141);
    assert(hotkey_capture.pending==0x141 && hotkey_capture.owners.size()==2);
    OfferHotkey(0x44); // Extra keys during confirmation cannot overwrite the proposal.
    // Exercise the real popup with Escape and a click on Share hotkey.
    ImGui::CreateContext();
    auto& io=ImGui::GetIO();
    io.IniFilename=nullptr;
    io.DisplaySize={1024,600};
    unsigned char* pixels;
    int width,height;
    io.Fonts->GetTexDataAsRGBA32(&pixels,&width,&height);
    ImVec2 share_button;
    const auto frame=[&](bool open=false){
        ImGui::NewFrame();
        ImGui::Begin("Hotkeys");
        if(open)ImGui::OpenPopup("shortcut");
        if(ImGui::BeginPopup("shortcut")){
            DrawShareHotkey(&hotkey_capture,HotkeyLabel(hotkey_capture.pending).c_str(),SetControlHotkey);
            const auto corner=ImGui::GetItemRectMin();
            share_button={corner.x+5.f,corner.y+5.f};
            ImGui::EndPopup();
        }else hotkey_capture.Cancel();
        ImGui::End();
        ImGui::Render();
    };
    io.AddMousePosEvent(120,100);
    frame(true);
    frame();
    assert(hotkey_capture.Active());
    io.AddKeyEvent(ImGuiKey_Escape,true);
    frame();
    assert(!hotkey_capture.Active());
    io.AddKeyEvent(ImGuiKey_Escape,false);
    frame();
    hotkey_capture.Confirm(SetControlHotkey);
    assert(graphics_controls[third].hotkey==0x43);
    hotkey_capture.Begin(target,3);
    OfferHotkey(0x142);
    assert(hotkey_capture.owners.size()==1 && hotkey_capture.owners[0].find(a.name)!=std::string::npos);
    assert(graphics_controls[third].hotkey==0x43);
    frame(true);
    frame();
    io.AddMousePosEvent(share_button.x,share_button.y);
    frame();
    io.AddMouseButtonEvent(0,true);
    frame();
    io.AddMouseButtonEvent(0,false);
    frame();
    assert(!hotkey_capture.Active());
    ImGui::DestroyContext();
    assert(graphics_controls[first].hotkey==0x142 && graphics_controls[third].hotkey==0x142);
    hotkey_capture.Begin(target,4);
    OfferHotkey(0x142);
    assert(!hotkey_capture.Active()); // Re-selecting the same key is a no-op.
    struct Input {
        bool ctrl=true, pressed=true, windows=false;
        unsigned queries=0;
        bool is_key_down(unsigned key) {++queries;return (key==VK_CONTROL && ctrl) || (key==VK_RWIN && windows);}
        bool is_key_pressed(unsigned key) const {return key=='B' && pressed;}
    } input;
    hotkeys::Shortcuts shortcuts;
    for(const auto& control:graphics_controls)shortcuts.Add(control.hotkey);
    const auto revision=cvar_setup_revision;
    ToggleGraphicsHotkeys(shortcuts.Pressed(&input));
    input.pressed=false;
    input.queries=0;
    ToggleGraphicsHotkeys(shortcuts.Pressed(&input));
    assert(!input.queries);
    assert(cvar_setup_revision==revision+1);
    assert(graphics_controls[first].enabled && graphics_controls[second].enabled && graphics_controls[third].enabled);
    input.pressed=true;
    input.windows=true;
    assert(shortcuts.Pressed(&input).none());
    input.windows=false;
    input.ctrl=false;
    ToggleGraphicsHotkeys(shortcuts.Pressed(&input)); // B alone must not trigger Ctrl+B.
    assert(cvar_setup_revision==revision+1);
    input.ctrl=true;
    ToggleGraphicsHotkeys(shortcuts.Pressed(&input));
    assert(cvar_setup_revision==revision+2);
    assert(!graphics_controls[first].enabled && !graphics_controls[second].enabled && !graphics_controls[third].enabled);
    const auto shared=ExportCVarSetup();
    assert(ParseCVarSetup(shared.c_str(),&rows,&error));
    assert(rows[0].hotkey==0x142 && rows[2].hotkey==0x142);
    assert(ReviewCVarImport(&rows,false,false).CanApply(false)); // Already approved and unchanged.
    hotkey_capture.Begin(target,5);
    OfferHotkey(0);
    assert(!graphics_controls[third].hotkey && graphics_controls[first].hotkey==0x142);
    hotkeys::Capture controller;
    uint32_t mask=0x21;
    const auto assign=[&](int id,uint32_t value){assert(id==102);mask=value;};
    controller.Begin(102,6);
    controller.Offer(0x8020,{{100,0x8020,"Settings"},{101,0x8020,"Bulletins"}},assign);
    assert(controller.owners.size()==2 && mask==0x21);
    controller.Confirm(assign);
    assert(mask==0x8020);
    hotkey_capture.Begin(-1,7); // WuWa's whole-UI action has a negative ID.
    OfferHotkey(0x142);
    assert(hotkey_capture.Active() && hotkey_capture.pending==0x142);
    hotkey_capture.Begin(102,8);
    hotkey_capture.Offer(VK_XBUTTON1,{{1,VK_XBUTTON1,"Map"}},[](int,uint32_t){assert(false);});
    assert(hotkey_capture.Active() && hotkey_capture.pending==VK_XBUTTON1);
    hotkey_capture.Cancel();
    a.custom_description="custom \"description\"";a.show_game_description=true;a.group_description="linked group";
    kCVarSharePrefix="SilverPalace-CVars";kCVarShareName="Silver Palace";
    const auto current=ExportCVarSetup();
    assert(current.starts_with("SilverPalace-CVars/3 "));
    assert(ParseCVarSetup(current.c_str(),&rows,&error,&layout));
    assert(rows[0].custom_description==a.custom_description && rows[0].show_game_description && rows[0].group_description=="linked group");
    assert(!ParseCVarSetup(legacy.c_str(),&rows,&error));
    assert(!ParseCVarSetup((current+" trailing").c_str(),&rows,&error));
    assert(!ParseCVarSetup(current.substr(0,current.size()-8).c_str(),&rows,&error));
    SaveCVars();
    console_graphics_settings.clear();
    graphics_controls.clear();
    LoadCVars();
    assert(ExportCVarSetup()==current);
    // A built-in FPS control uses a native slot, never a custom slot.
    static_assert(kMaxCustomCVars==4096);
    const auto reset=[](bool reserve){
        console_graphics_settings.clear();
        graphics_controls.clear();
        if(reserve)console_graphics_settings[AddCVar("t.MaxFPS")].widget=GraphicsWidget::Unlock;
    };
    reset(true);
    cvar_control_reverse=false;
    cvar_control_order.clear();cvar_category_order.clear();
    std::string batch;
    for(size_t n=0;n<kMaxCustomCVars;++n){
        const auto name="r.Test"+std::to_string(n);
        batch+=name+"=1\n";
        const auto id=AddCVar(name);
        assert(id==n+1);
        auto& entry=console_graphics_settings[id];
        entry.saved=entry.value_valid=true;
        entry.widget=GraphicsWidget::Dropdown;
        entry.options={{"Off",0},{"On",1}};
    }
    assert(CustomCVarCount()==4096 && AddCVar("r.Overflow")==SIZE_MAX);
    assert(ParseCVarBatch(batch,&drafts,&error) && drafts.size()==4096);
    assert(!ParseCVarBatch(batch+"r.Overflow=1",&drafts,&error));
    // Reuse a fully released row without moving live indices or losing an owned restore.
    graphics_controls[2].hotkey=0x143;
    console_graphics_settings[1].owned=true;
    RemoveImportedControl(1);
    assert(AddCVar("r.Test0")==SIZE_MAX);
    const auto replacement=AddCVar("r.Waiting");
    assert(replacement==4097 && console_graphics_settings[1].owned);
    console_graphics_settings[replacement].saved=true;
    console_graphics_settings[1].owned=false;
    assert(AddCVar("r.Test0")==SIZE_MAX);
    RemoveImportedControl(3);
    const auto reused=AddCVar("r.Reused");
    assert(reused==3 && !graphics_controls[reused].hotkey && graphics_controls[2].hotkey==0x143);
    console_graphics_settings[reused].saved=true;
    console_graphics_settings[4095].combined=true;
    console_graphics_settings[4096].linked_to=4095;
    SaveCVars();
    console_graphics_settings[4095].group_value=1;
    ApplyLinkedCVars(4095);
    SaveCVars(4095);
    const auto full=ExportCVarSetup();
    assert(ParseCVarSetup(full.c_str(),&rows,&error,&layout) && rows.size()==4096);
    assert(ReviewCVarImport(&rows,false,false).CanApply(false));
    std::vector<SharedCVar> extra{rows.front()};
    extra.front().name="r.Overflow";
    assert(!ReviewCVarImport(&extra,true,false).CanApply(true));
    assert(!ParseCVarSetup("SilverPalace-CVars/2 4097 ",&extra,&error));
    reset(false);
    LoadCVars();
    assert(CustomCVarCount()==4096 && ExportCVarSetup()==full);
    assert(console_graphics_settings[4094].linked_to==4093 && console_graphics_settings[4094].value==1);
    assert(graphics_controls[0].hotkey==0x143);
    reset(true);
    auto import=ReviewCVarImport(&rows,true,false);
    assert(import.CanApply(false) && import.added==4096);
    ImportCVarSetup(&rows,import);
    SaveCVars();
    assert(console_graphics_settings[4095].linked_to==4094 && graphics_controls[1].hotkey==0x143);

    // Drive the real editor through a clipped, mixed-height list and an empty filter.
    for(auto& row:console_graphics_settings){row.original_valid=true;row.refresh=false;}
    console_graphics_settings[25].failed=true;
    console_graphics_settings[25].status=std::string(320,'x');
    ImGui::CreateContext();
    auto& display=ImGui::GetIO();
    display.IniFilename=nullptr;
    display.DisplaySize={1280,720};
    display.Fonts->GetTexDataAsRGBA32(&pixels,&width,&height);
    display.Fonts->SetTexID(1);
    rats::ui::skin::Skin theme{};
    theme.letters=2;
    for(auto& face:theme.faces)face.advance.fill(18);
    const auto draw=[&](const char* search,float scroll,float w=960.f,CVarView view=CVarView::All,int shadows=-1,int hdr=-1) {
        ImGui::NewFrame();
        ImGui::SetNextWindowSize({w,620});
        ImGui::SetNextWindowScroll({0,scroll});
        ImGui::Begin("Saved controls");
        const rats::ui::skin::Scope scope(&theme);
        if(hdr>=0) {
            ImGui::PushID("cvar_parent");
            ImGui::GetStateStorage()->SetInt(ImGui::GetID("HDR"),hdr);
            ImGui::PopID();
        }
        if(shadows>=0) {
            ImGui::PushID("Example / Shadows");
            ImGui::GetStateStorage()->SetInt(ImGui::GetID("##subsection"),shadows);
            ImGui::PopID();
        }
        const float start=ImGui::GetCursorPosX();
        DrawCVarEditor(search,view);
        assert(std::abs(ImGui::GetCursorPosX()-start)<1.f);
        const float total=ImGui::GetCursorPosY();
        if(scroll>0)assert(ImGui::GetScrollY()>=std::min(scroll,ImGui::GetScrollMaxY())-1.f);
        ImGui::End();
        ImGui::Render();
        assert(ImGui::GetDrawData()->TotalVtxCount<50000);
        return total;
    };
    draw("",0);
    const auto extent=draw("",0);
    assert(extent>4096*15);
    assert(console_graphics_settings[1].poll && !console_graphics_settings[4000].poll);
    // ImGui snaps fractional label positions differently above the viewport.
    assert(std::abs(draw("",extent)-extent)<=1.f);
    assert(std::abs(draw("",extent*.5f)-extent)<=1.f);
    assert(draw("r.Waiting",0)<620);
    const auto empty_height=draw("no matches",0);
    assert(empty_height<draw("r.Waiting",0));
    assert(draw("",0,380)>extent);
    const auto saved=draw("",0,960,CVarView::Saved);
    assert(saved>4096*15 && saved<extent);
    assert(draw("",0,960,CVarView::Commands)<620);
    assert(draw("",0,960,CVarView::Presets)<620);
    console_graphics_settings[7].category="HDR";
    console_graphics_settings[1].category="Example / Shadows";
    console_graphics_settings[3].category="Example / Water";
    console_graphics_settings[5].category="Example";
    console_graphics_settings[9].category="Example / Shadows / Quality / Near / Detail";
    ++cvar_setup_revision;
    const auto nested=draw("Example / ",0);
    assert(nested>empty_height && nested<620);
    assert(draw("Example / Shadows",0)<nested);
    assert(draw("Example / Shadows / Quality",0)<draw("Example / Shadows",0));
    // Search reveals matches temporarily. Clearing it restores the section
    // state, and the next category must not inherit the previous indent.
    const auto open=draw("",0,960,CVarView::All,1);
    const auto collapsed=draw("",0,960,CVarView::All,0);
    assert(open>collapsed);
    assert(draw("Example / ",0)==nested);
    assert(draw("",0)==collapsed);
    assert(draw("",0,960,CVarView::All,1)==open);
    const auto without_hdr=draw("",0,960,CVarView::All,1,0);
    assert(without_hdr<open);
    assert(draw("HDR",0)>empty_height);
    assert(draw("",0)==without_hdr);
    assert(draw("",0,960,CVarView::All,0,0)<without_hdr);
    assert(draw("",0,960,CVarView::All,1,1)==open);
    assert(draw("",0,380)>open);
    std::vector<SharedCVar> nested_rows;
    const auto exported=ExportCVarSetup();
    assert(ParseCVarSetup(exported.c_str(),&nested_rows,&error));
    assert(std::any_of(nested_rows.begin(),nested_rows.end(),[](const auto& row){return row.category=="Example / Water";}));
    assert(std::any_of(nested_rows.begin(),nested_rows.end(),[](const auto& row){
        return row.category=="Example / Shadows / Quality / Near / Detail";
    }));
    cvar_dialog.pending=std::move(nested_rows);
    for(int frame=0;frame<4;++frame){
        ImGui::NewFrame();
        ImGui::Begin("Import");
        {
            const rats::ui::skin::Scope scope(frame<2?&theme:nullptr);
            if(!frame)cvar_dialog.Open("Clipboard import",true);
            DrawCVarReview(&error,true);
            assert(ImGui::IsPopupOpen("Review CVar setup"));
        }
        ImGui::End();
        ImGui::Render();
        assert(ImGui::GetDrawData()->TotalVtxCount<50000);
    }
    assert(ExportCVarSetup()==exported);
    ImGui::DestroyContext();
    std::puts("Shared CVar batch, persistence, clipboard, links, clipping and hotkey review: PASS");
}
