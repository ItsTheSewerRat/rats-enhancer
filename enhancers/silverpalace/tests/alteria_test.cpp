// SPDX-License-Identifier: MIT
#include "../cvars/alteria.hpp"
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdio>

const char* kCVarSharePrefix="SilverPalace-CVars";
const char* kCVarShareName="Silver Palace";
#include "../../../tests/cvar_fixture.hpp"
#include "../menu/navigation.hpp"
#include "../menu/summary.hpp"

namespace alteria = silverpalace::alteria;
namespace theme_ui = silverpalace::theme_ui;
bool cvar_pending = false;
std::atomic<bool> editor_enabled{true};
constexpr int enhancer_profile = 1;
#include "../cvars/alteria_controls.inl"
#include "../cvars/categories.inl"
#include "../menu/presets.inl"
#include "../menu/cvar_delete.inl"
#include <rats/cvars/editor.inl>

int main(int argc, char** argv) {
    using namespace silverpalace::alteria;
    // Optional offline upgrade check. The fixture never flushes the INI.
    if (argc == 4 && std::string_view(argv[1]) == "--verify-profile") {
        namespace presets = cvar_presets;
        kConfigSection = "silverpalace-enhancer";
        const char* sections[]{kConfigSection};
        assert(rats::config::test_settings.Open(argv[2],sections));
        LoadCVars();
        const auto count = CustomCVarCount();
        current_preset_key = presets::ReadString("Preset.Current");
        const auto key = current_preset_key;
        AlteriaSource source;
        assert(source.Load(key));
        presets::LoadLibraryState();
        assert(presets::warning.empty());
        Snapshot cached;
        detail::Update(cached,false,argv[3]);
        assert(cached.Baseline(source.revision));
        preset_update.action = AlteriaAction::Cache;
        preset_update.source = key;
        preset_update.profile = enhancer_profile;
        preset_update.setup = cvar_setup_revision;
        preset_update.target = source;
        ApplyPresetUpdate(cached);
        assert(!preset_update.Pending() && current_preset_key == key && CustomCVarCount() == count);
        auto stack = presets::Current();
        const auto index = presets::Find(stack,presets::alteria_id);
        assert(index && stack[index].enabled && !stack[index].rows.empty());
        std::printf("%s, %zu controls, %zu in tier, %zu personal\n",source.Name().c_str(),
                    count,stack[index].rows.size(),stack.front().rows.size());
        presets::PersonalDraft draft;
        const auto& groups = draft.sources[index].groups;
        size_t displayed = 0;
        for (const auto& group : groups) displayed += group.direct.size();
        assert(displayed == stack[index].rows.size());
        std::printf("%zu tier controls in %zu sections\n",displayed,groups.size()-1);
        const auto hdr = presets::Find(stack,presets::hdr_id);
        if (hdr && stack[hdr].enabled) {
            const auto verify_order = [&] {
                CVarCategoryTree tree;
                tree.Add("HDR",{0});
                tree.Add("AlteriaX / Shadows",{1});
                presets::OrderPresetCategories(&tree);
                const auto& first = tree.nodes[tree.nodes.front().children.front()].path;
                assert(first == (presets::Find(presets::saved,presets::alteria_id) >
                                 presets::Find(presets::saved,presets::hdr_id) ? "AlteriaX" : "HDR"));
                std::printf("First preset heading: %s\n",first.c_str());
            };
            verify_order();
            auto reversed = stack;
            std::swap(reversed[index],reversed[hdr]);
            auto swap = presets::Plan(std::move(reversed));
            std::string message;
            assert(presets::Commit(&swap,&message));
            verify_order();
            auto restore = presets::Plan(stack);
            assert(presets::Commit(&restore,&message));
            draft = presets::PersonalDraft{};
        }
        if (!draft.winners.empty()) {
            presets::Layer custom{"user.verify","Offline test",{},true,{}};
            SharedCVarLayout layout;
            std::string message;
            assert(presets::Parse(&custom,draft.Export().c_str(),&layout,&message));
            auto library = presets::Library();
            assert(draft.SaveAndActivate("Offline test",library.size(),&library));
            assert(presets::saved.back().id == library.back().id && presets::saved.back().enabled);
            assert(presets::Summary().wins.back() == custom.rows.size());
            for (const auto& entry : console_graphics_settings)
                if (draft.winners.contains(entry.name)) assert(CVarCategoryRoot(entry.category) == "Offline test");
            auto restored = presets::Current();
            restored.pop_back();
            auto drop = presets::Plan(std::move(restored));
            assert(presets::Commit(&drop,&message));
            assert(current_preset_key == key && CustomCVarCount() == count-custom.rows.size());
            std::printf("Personal selection: %zu CVars, %zu remain after removal\n",custom.rows.size(),CustomCVarCount());
            auto restore = presets::Plan(stack);
            assert(presets::Commit(&restore,&message) && CustomCVarCount() == count);
        }
        stack.erase(stack.begin()+index);
        auto remove = presets::Plan(std::move(stack));
        std::string error;
        assert(presets::Commit(&remove,&error) && current_preset_key.empty());
        std::printf("Removing tier leaves %zu controls\n",CustomCVarCount());
        return 0;
    }
    {
        ConsoleGraphicsSetting row;
        row.name = row.label = "r.Shadow.RadiusThreshold";
        row.category = "AlteriaX";
        row.value = .04;
        if (alteria_controls::LegacyInput(row)) alteria_controls::Configure(&row, *alteria_controls::Find(row.name));
        assert(row.widget == GraphicsWidget::Slider && !row.whole_numbers && row.value == .04);
        assert(row.minimum == 0 && row.maximum == .1 && row.name != row.label);
        row = {};
        row.name = "r.streaming.dropmips";
        row.label = "My setting";
        row.category = "AlteriaX streaming";
        row.value = 3;
        if (alteria_controls::LegacyInput(row)) alteria_controls::Configure(&row, *alteria_controls::Find(row.name));
        assert(row.widget == GraphicsWidget::Input && row.label == "My setting");
        row.label = row.name;
        if (alteria_controls::LegacyInput(row)) alteria_controls::Configure(&row, *alteria_controls::Find(row.name));
        assert(row.widget == GraphicsWidget::Dropdown && row.options.size() == 4 && row.whole_numbers);
        assert(row.options.back().value == row.value);
        row = {};
        row.name = row.label = "SP.MouseSmoothEnable";
        row.category = "AlteriaX";
        row.value = 2;
        if (alteria_controls::LegacyInput(row)) alteria_controls::Configure(&row, *alteria_controls::Find(row.name));
        assert(row.widget == GraphicsWidget::Input && row.value == 2);
        row.label = row.name;
        row.value = 1;
        row.whole_numbers = false;
        if (alteria_controls::LegacyInput(row)) alteria_controls::Configure(&row, *alteria_controls::Find(row.name));
        assert(row.widget == GraphicsWidget::Toggle && row.whole_numbers);
        row = {};
        row.name = "r.Lumen.Reflections.Temporal.MaxFramesAccumulated";
        row.value = 4;
        alteria_controls::Configure(&row, *alteria_controls::Find(row.name));
        alteria_controls::ApplyNativeType(&row, console::Kind::Integer);
        assert(row.widget == GraphicsWidget::Slider && row.whole_numbers && row.value == 4);
        assert(!alteria_controls::Find("r.Future.NewSetting"));
    }
    Files files;
    for (auto size : memory)
        if (size) files[0] += "[WindowsClient " + std::to_string(size) + " DeviceProfile]\r\n"
            "CVars=r.Streaming.PoolSize=" + std::to_string(size) + "\r\n"
            "CVars=r.RenderTargetPoolMin=200\nCVars=r.Streaming.PoolSizeForMeshes=-1\n"
            "CVars=r.Streaming.ProtectVisibleMips=0\nCVars=r.Streaming.DropMips=3\n";
    for (size_t i = 1; i < files.size(); ++i)
        files[i] = "\xef\xbb\xbf[SystemSettings]\r\n;r.FilmGrain=0\nr.Tonemapper.Sharpen = -0.5 ; test\n"
                   "r.ShadowQuality=5\nr.Shadow.MaxResolution=4096\nr.DistanceFieldAO=1\nr.AOQuality=2\n"
                   "r.MaxAnisotropy=16\nr.ViewDistanceScale=3\nr.SSR.MaxRoughness=1\nr.Upscale.Quality=3\n"
                   "SP.MouseSmoothEnable=0\n[/Script/Engine.RendererSettings]\nr.XeFG.Load=0\n";
    Library data;
    assert(Parse(files, data));
    assert(data.streaming[0].empty() && data.streaming[6][0].number == 16384);
    assert(data.configs[4].size() == 10 && data.configs[4][0].number == -0.5);
    assert(data.Streaming("R.streaming.PoolSize") && data.Streaming("r.RenderTargetPoolMin"));
    assert(data.profile_names.size() == 5);
    assert(!data.Streaming("r.StreamingSomethingElse"));
    assert(Revision(std::string(40,'a')) && !Revision(std::string(40,'z')));
    auto expanded = files;
    expanded[0] = "[Android DeviceProfile]\nCVars=r.Streaming.DropMips=bad\n" + files[0] +
        "BaseProfileName=Windows\n +CVars = r.Streaming.Boost = 1.5 # test\n";
    expanded[3] = "\xef\xbb\xbf[Core.System]\nPaths=../../../Content\n[Core.Log]\nLogTemp=Warning\n"
        "[/Script/Engine.RendererSettings]\nr.MaxAnisotropy=4\nr.XeFG.Load=1\n"
        "[Other]\nr.AOQuality=bad\n [ systemsettings ] \r\n"
        "r.XeFG.Load=1\nr.streamline.dlssg.load=1\nr.FidelityFX.FI.Load=0\nr.RayTracing=True\n"
        "r.SetRes=3840x2160f\nUnrelated=words\nr.Lumen.DiffuseIndirect.Allow = TrUe\n"
        "r.BloomQuality=off ; flag\n" + files[1].substr(files[1].find('\n'));
    assert(Parse(expanded, data) && data.configs[2].size() == 12 && data.streaming[6].size() == 6);
    assert(data.configs[2][0].literal == "1" && data.configs[2][1].number == 0);
    for (const auto& tier : data.configs) for (const auto& row : tier)
        assert(!StartupSwitch(row.name) && !Category(row.name).empty());
    for (auto bad : {"r.TSR.X=nan", "r.TSR.X=1\nR.tsr.x=2", "r.Shadow.X=1 && x", "r.TSR.X=1e400",
                     "r.TSR.X", "r.TSR.X=", "r.TSR.X=1x", "r.TSR..X=0", "R.AOQuality=3",
                     "r.Streaming.PoolSize=200", "[SystemSettings]", "[broken"}) {
        auto invalid = files;
        invalid[4].insert(invalid[4].find('\n')+1, std::string(bad)+"\n");
        assert(!Parse(invalid, data));
        assert(data.configs[2].size() == 12); // No partial result on failure.
    }
    for (size_t i = 0; i < files.size(); ++i) {
        auto invalid = files;
        invalid[i].resize(invalid[i].size()/2);
        assert(!Parse(invalid, data));
        invalid[i].clear();
        assert(!Parse(invalid, data));
        invalid[i].resize(limit+1,'x');
        assert(!Parse(invalid, data));
    }
    for (auto suffix : {"[WindowsClient 3072 DeviceProfile]\n", "CVars=r.Streaming.Boost=nan\n",
                        "CVars=r.streaming.dropmips=1\n", "+CVars=\n"}) {
        auto invalid = files;
        invalid[0] += suffix;
        assert(!Parse(invalid, data));
    }
    {
        namespace fs = std::filesystem;
        const auto dir = fs::temp_directory_path() / ("sp-alteria-" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        assert(fs::create_directory(dir));
        const auto path = dir / "test.cache";
        const std::string applied(40, 'b'), previous(40, 'a');
        Snapshot state;
        state.latest = previous;
        detail::Publish(state, files, {});
        assert(state.pending_cache && state.library && state.CanApply(""));
        detail::Update(state, false, path); // Retry the same files without a new download.
        assert(!state.pending_cache && state.latest.empty());
        Snapshot cached;
        detail::Update(cached, false, path);
        assert(cached.library && cached.library->revision == previous);
        assert(cached.CanApply(previous) && !cached.Outdated(applied) && !cached.CanApply(applied));
        cached.latest = applied;
        detail::Publish(cached, {}, path); // Incomplete refresh must leave the previous library intact.
        assert(cached.library->revision == previous && !cached.CanApply(applied) && !cached.CanApply(previous));
        assert(cached.Outdated(previous) && !cached.Outdated(applied));
        assert(!cached.checked && !cached.changed);
        Snapshot failed;
        detail::Update(failed, false, path);
        assert(failed.library && failed.library->revision == previous);
        cached.previous = cached.library;
        detail::Publish(cached, expanded, path);
        assert(cached.checked && cached.changed && cached.Baseline(previous) && cached.Baseline(applied));
        assert(cached.CanApply(applied) && cached.CanApply(previous) && !cached.pending_cache);
        cached.busy = true;
        assert(!cached.CanApply(applied));
        Snapshot reloaded;
        detail::Update(reloaded, false, path);
        assert(reloaded.library && reloaded.library->revision == applied);
        fs::remove(path);
        fs::remove(dir);
    }
    // Exercise the same import, storage and linked controls as the overlay.
    {
        auto old = std::make_shared<Library>(data);
        old->revision.assign(40, 'a');
        auto latest = std::make_shared<Library>(*old);
        latest->revision.assign(40, 'b');
        auto& next = latest->configs[0];
        std::erase_if(next, [](const auto& row) {
            return row.name == "r.AOQuality" || row.name == "r.DistanceFieldAO";
        });
        for (auto& row : next) {
            if (row.name == "r.ShadowQuality") row = {row.name,"3",3};
            if (row.name == "r.ViewDistanceScale") row = {row.name,"2",2};
        }
        next.push_back({"r.Lumen.Reflections.Allow","1",1});
        next.push_back({"r.BloomQuality","4",4});
        next.push_back({"r.FilmGrain","0",0});
        next.push_back({"r.Tonemapper.Quality","2",2});
        Snapshot snapshot;
        snapshot.library = old;
        const auto find = [](const char* name) {
            for (size_t i = 0; i < console_graphics_settings.size(); ++i)
                if (console_graphics_settings[i].name == name && !console_graphics_settings[i].removed) return i;
            return SIZE_MAX;
        };
        const auto row = [&](const char* name) -> ConsoleGraphicsSetting& {
            return console_graphics_settings.at(find(name));
        };
        const AlteriaSource original{0,1,old->revision}, updated{0,1,latest->revision};
        AlteriaSource source;
        assert(source.Load(original.Key()) && source.Key() == original.Key());
        assert(!source.Load("alteria.0.7."+old->revision) && !source.Load("user.1"));
        QueuePresetUpdate(AlteriaAction::Select, original);
        ApplyPresetUpdate(snapshot);
        assert(current_preset_key == original.Key() && cvar_pending);
        {
            cvar_presets::PersonalDraft draft;
            const auto& groups = draft.sources[1].groups;
            assert(groups.front().direct.empty() && groups.front().children.size() > 1);
            const auto shadows = std::find_if(groups.begin(),groups.end(),[](const auto& g){return g.title == "Shadows";});
            assert(shadows != groups.end() && shadows->direct.size() == 2);
            draft.Pick(1,SIZE_MAX,true,shadows-groups.begin());
            assert(draft.winners.size() == 2 && groups.front().count == 2 && shadows->count == 2);
            strcpy_s(draft.filter,"r.ShadowQuality");
            draft.Filter();
            assert(groups.size() == 2 && groups[1].title == "Shadows" && groups[1].count == 1);
            draft.Pick(1,SIZE_MAX,false,1);
            assert(groups[1].count == 0 && draft.winners.size() == 1 && draft.winners.contains("r.Shadow.MaxResolution"));
            draft.filter[0] = 0;
            draft.Filter();
            assert(groups.front().count == 1);
        }
        assert(row("r.ShadowQuality").category == "AlteriaX / Shadows");
        assert(row("r.Streaming.DropMips").category == "AlteriaX / Texture streaming");
        const auto begin = [&](AlteriaAction action) {
            preset_update = {};
            preset_update.action = action;
            preset_update.profile = enhancer_profile;
            preset_update.setup = cvar_setup_revision;
            preset_update.source = current_preset_key;
            assert(preset_update.target.Load(current_preset_key));
        };
        row("r.ShadowQuality").category = "AlteriaX";
        row("r.Streaming.DropMips").category = "AlteriaX streaming";
        row("r.DistanceFieldAO").category = "AlteriaX";
        row("r.DistanceFieldAO").label = "My AO switch";
        begin(AlteriaAction::Cache);
        ApplyPresetUpdate(snapshot);
        assert(row("r.ShadowQuality").category == "AlteriaX / Shadows");
        assert(row("r.Streaming.DropMips").category == "AlteriaX / Texture streaming");
        assert(row("r.DistanceFieldAO").label == "My AO switch");
        row("r.ShadowQuality").enabled = false;
        graphics_controls[find("r.ShadowQuality")].hotkey = 0x152;
        row("r.ViewDistanceScale").value = 1.5;
        RemoveImportedControl(find("r.MaxAnisotropy"));
        const auto master = AddCVar("r.BloomQuality");
        const auto child = AddCVar("r.FilmGrain");
        const auto sibling = AddCVar("r.MyControl");
        for (auto index : {master,child,sibling}) {
            auto& saved = console_graphics_settings[index];
            saved.saved = saved.value_valid = saved.enabled = true;
            saved.category = "Personal";
            saved.value = 7;
            if (index != master) saved.linked_to = master;
        }
        console_graphics_settings[master].combined = true;
        console_graphics_settings[master].group_value = 7;
        graphics_controls[master].hotkey = 0x151;
        const auto disabled = AddCVar("r.Tonemapper.Quality");
        console_graphics_settings[disabled].saved = true;
        console_graphics_settings[disabled].value_valid = true;
        console_graphics_settings[disabled].value = 1;
        graphics_controls[disabled].hotkey = 0x154;
        SaveCVars();
        const auto untouched = ExportCVarSetup();
        snapshot.library = latest;
        snapshot.checked = true;
        snapshot.latest = latest->revision;
        begin(AlteriaAction::Check);
        ApplyPresetUpdate(snapshot);
        assert(!preset_update.Pending() && current_preset_key == original.Key() && ExportCVarSetup() == untouched);
        snapshot.previous = old;
        for (int stale = 0; stale < 3; ++stale) {
            begin(AlteriaAction::Check);
            if (stale == 0) ++cvar_setup_revision;
            if (stale == 1) preset_update.profile = 0;
            if (stale == 2) preset_update.source = "user.0";
            ApplyPresetUpdate(snapshot);
            assert(!preset_update.Pending() && ExportCVarSetup() == untouched);
        }
        begin(AlteriaAction::Check);
        ApplyPresetUpdate(snapshot);
        assert(preset_update.conflicts.size() == 3 && preset_update.conflicts[0].linked);
        assert(preset_update.conflicts[0].current == "7" && preset_update.conflicts[0].incoming == "4");
        ImGui::CreateContext();
        auto& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = {1280,720};
        unsigned char* pixels = nullptr;
        int width = 0, height = 0;
        io.Fonts->GetTexDataAsRGBA32(&pixels,&width,&height);
        io.Fonts->SetTexID(1);
        auto theme = theme_ui::palette;
        theme.letters = 2;
        for (auto& face : theme.faces) face.advance.fill(18);
        theme_ui::visible = theme_ui::Panel::Presets;
        for (const float w : {960.f,320.f,960.f,320.f}) {
            ImGui::NewFrame();
            ImGui::SetNextWindowSize({w,620});
            ImGui::Begin("Presets");
            {
                const rats::ui::skin::Scope scope(w == 320 ? &theme : nullptr);
                hdr_preset::Draw();
                if (!rats::ui::skin::current) ImGui::SetNextItemOpen(true);
                DrawAlteria(snapshot);
                DrawAlteriaConflict();
                assert(ImGui::IsPopupOpen("AlteriaX conflict"));
            }
            ImGui::End();
            ImGui::Render();
            assert(ImGui::GetDrawData()->TotalVtxCount < 25000);
        }
        ImGui::DestroyContext();
        assert(ExportCVarSetup() == untouched);
        preset_update.Answer(false,false);
        preset_update.Answer(true,true);
        assert(preset_update.answered == 3 && preset_update.replace.size() == 2 &&
               !preset_update.replace.contains("r.BloomQuality"));
        ++cvar_setup_revision;
        ApplyPresetUpdate(snapshot);
        assert(!preset_update.Pending() && ExportCVarSetup() == untouched);
        begin(AlteriaAction::Check);
        ApplyPresetUpdate(snapshot);
        preset_update.Answer(true,false);
        preset_update.Answer(false,true);
        assert(preset_update.answered == 3 && preset_update.replace.size() == 1 &&
               preset_update.replace.contains("r.BloomQuality"));
        preset_update.Finish("Cancelled");
        ApplyPresetUpdate(snapshot);
        assert(ExportCVarSetup() == untouched && current_preset_key == original.Key());
        begin(AlteriaAction::Check);
        ApplyPresetUpdate(snapshot);
        assert(preset_update.replace.empty() && preset_update.answered == 0);
        preset_update.Answer(true,false);
        ApplyPresetUpdate(snapshot);
        assert(preset_update.Pending() && ExportCVarSetup() == untouched);
        preset_update.Answer(false,false);
        preset_update.Answer(true,true);
        ApplyPresetUpdate(snapshot);
        assert(current_preset_key == updated.Key() && !preset_update.Pending());
        assert(row("r.ShadowQuality").value == 3 && !row("r.ShadowQuality").enabled);
        assert(graphics_controls[find("r.ShadowQuality")].hotkey == 0x152);
        assert(row("r.ViewDistanceScale").value == 1.5 && find("r.MaxAnisotropy") == SIZE_MAX);
        assert(row("r.DistanceFieldAO").label == "My AO switch" && find("r.AOQuality") == SIZE_MAX);
        assert(row("r.Lumen.Reflections.Allow").value == 1);
        assert(row("r.BloomQuality").value == 4 && !row("r.BloomQuality").combined);
        for (const auto& entry : cvar_presets::saved.front().rows)
            assert(entry.name != "r.Tonemapper.Quality" && entry.name != "r.BloomQuality");
        assert(!row("r.Tonemapper.Quality").enabled && row("r.Tonemapper.Quality").value == 2);
        assert(graphics_controls[find("r.Tonemapper.Quality")].hotkey == 0x154);
        assert(row("r.FilmGrain").value == 7 && row("r.FilmGrain").combined);
        assert(row("r.MyControl").linked_to == find("r.FilmGrain"));
        assert(graphics_controls[find("r.FilmGrain")].hotkey == 0x151);
        const auto once = cvar_setup_revision;
        ApplyPresetUpdate(snapshot);
        begin(AlteriaAction::Check);
        ApplyPresetUpdate(snapshot);
        assert(!preset_update.Pending() && once == cvar_setup_revision);
        QueuePresetUpdate(AlteriaAction::Reset, updated);
        ApplyPresetUpdate(snapshot);
        assert(preset_update.conflicts.size() == 1 && preset_update.conflicts.front().name == "r.FilmGrain");
        preset_update.answered = 1; // Skip
        ApplyPresetUpdate(snapshot);
        assert(row("r.MaxAnisotropy").value == 16 && row("r.ViewDistanceScale").value == 2);
        assert(row("r.ShadowQuality").enabled && graphics_controls[find("r.ShadowQuality")].hotkey == 0x152);
        QueuePresetUpdate(AlteriaAction::Select, {1,0,latest->revision});
        ApplyPresetUpdate(snapshot);
        // A modified retired control is now personal, even if another tier brings it back.
        assert(preset_update.conflicts.size() == 1 && preset_update.conflicts.front().name == "r.DistanceFieldAO");
        preset_update.answered = 1;
        ApplyPresetUpdate(snapshot);
        assert(row("r.DistanceFieldAO").label == "My AO switch");
        assert(!preset_update.Pending() && row("r.Streaming.PoolSize").value == 3072);
        assert(row("r.MyControl").linked_to == find("r.FilmGrain"));
        console_graphics_settings.clear();
        graphics_controls.clear();
        LoadCVars();
        assert(row("r.MyControl").linked_to == find("r.FilmGrain"));
        assert(row("r.ShadowQuality").category == "AlteriaX / Shadows");
        assert(graphics_controls[find("r.ShadowQuality")].hotkey == 0x152);

        // Keep the personal value even when an explicit tier selection puts
        // AlteriaX first. Updating its hidden value must preserve that choice.
        {
            namespace layers = cvar_presets;
            std::string message;
            auto next_library = std::make_shared<Library>(*latest);
            next_library->revision.assign(40,'c');
            auto& tier_rows = next_library->configs[1];
            auto entry = std::find_if(tier_rows.begin(),tier_rows.end(),[](const auto& item){return item.name=="r.ShadowQuality";});
            assert(entry != tier_rows.end());
            *entry = {entry->name,"1",1};
            auto custom = SnapshotCVar(find("r.ShadowQuality"));
            custom.value = 0;
            custom.category = "Personal";
            auto add = layers::Add({"user.42","Personal",{custom},true,{}},false);
            assert(layers::Commit(&add,&message));
            QueuePresetUpdate(AlteriaAction::Select,{1,0,latest->revision});
            ApplyPresetUpdate(snapshot);
            assert(preset_update.conflicts.size() == 1 && preset_update.conflicts.front().category == "Personal");
            preset_update.Answer(false,true);
            ApplyPresetUpdate(snapshot);
            assert(!preset_update.Pending() && layers::saved.back().id == layers::alteria_id);
            assert(row("r.ShadowQuality").value == 0 && row("r.ShadowQuality").category == "Personal");
            auto live = snapshot;
            live.library = next_library;
            live.latest = next_library->revision;
            live.previous = latest;
            begin(AlteriaAction::Check);
            ApplyPresetUpdate(live);
            assert(!preset_update.Pending() && current_preset_key.ends_with(next_library->revision));
            assert(row("r.ShadowQuality").value == 0 && row("r.ShadowQuality").category == "Personal");
            layers::LoadLibraryState();
            assert(layers::warning.empty() && layers::saved.size() == 3);
            auto stack = layers::Current();
            assert(layers::Priority(stack).at("r.ShadowQuality") == 1);
            stack.erase(stack.begin()+1);
            auto remove = layers::Plan(std::move(stack));
            assert(layers::Commit(&remove,&message));
            assert(row("r.ShadowQuality").value == 1 && row("r.ShadowQuality").category == "AlteriaX / Shadows");
            assert(graphics_controls[find("r.ShadowQuality")].hotkey == 0x152);
        }

        const auto tier = current_preset_key;
        const auto count = CustomCVarCount();
        editor_enabled = false;
        assert(!hdr_preset::Apply(true).empty() && CustomCVarCount() == count);
        editor_enabled = true;
        assert(!hdr_preset::Apply(false).empty() && CustomCVarCount() == count);
        const auto apply_hdr = [&] {
            auto result = hdr_preset::Apply(true);
            if (result.empty()) {
                auto& dialog = cvar_presets::preview;
                assert(dialog.change && dialog.choose_mode && !dialog.replace);
                dialog.Confirm(&result);
                dialog = {};
            }
            return result;
        };
        cvar_pending = false;
        assert(apply_hdr().empty() && cvar_pending);
        assert(CustomCVarCount() == count+4 && current_preset_key == tier);
        assert(row("r.HDR.Display.OutputDevice").options[3].value == 3);
        assert(row("r.HDR.Display.ColorGamut").options[2].label == "BT.2020");
        assert(row("r.HDR.UI.CompositeMode").widget == GraphicsWidget::Toggle);
        assert(std::string_view(hdr_preset::Status()).starts_with("Waiting"));
        for (const auto& item : hdr_preset::controls) {
            auto& hdr = row(item.name);
            assert(hdr.enabled && hdr.value == item.value && hdr.category == "HDR");
            hdr.refresh = false;
            hdr.owned = true;
            hdr.current = hdr.value;
        }
        assert(std::string_view(hdr_preset::Status()).starts_with("HDR controls applied"));
        const auto applied = cvar_setup_revision;
        cvar_pending = false;
        assert(apply_hdr().empty() && applied == cvar_setup_revision && !cvar_pending);
        auto& gamut = row("r.HDR.Display.ColorGamut");
        gamut.failed = true;
        gamut.status = "Native setter rejected value";
        assert(std::string_view(hdr_preset::Status()).ends_with(gamut.status));
        assert(apply_hdr().empty() && cvar_pending && !gamut.failed && gamut.refresh);
        gamut.linked_to = find("r.FilmGrain");
        assert(!hdr_preset::Apply(false).empty() && row("r.HDR.EnableHDROutput").enabled);
        gamut.linked_to = SIZE_MAX;
        gamut.label = "My gamut";
        graphics_controls[find(gamut.name.c_str())].hotkey = 0x162;
        assert(hdr_preset::Apply(false).empty());
        for (const auto& item : hdr_preset::controls) assert(!row(item.name).enabled);
        row("r.HDR.EnableHDROutput").failed = true;
        row("r.HDR.EnableHDROutput").status = "Native restoration failed";
        assert(std::string_view(hdr_preset::Status()).ends_with("Native restoration failed"));
        assert(apply_hdr().empty());
        console_graphics_settings.clear();
        graphics_controls.clear();
        LoadCVars();
        assert(current_preset_key == tier && row("r.HDR.Display.ColorGamut").label == "My gamut");
        assert(graphics_controls[find("r.HDR.Display.ColorGamut")].hotkey == 0x162);
        assert(row("r.HDR.Display.OutputDevice").enabled && row("r.HDR.Display.OutputDevice").value == 3);
        assert(row("r.MyControl").linked_to == find("r.FilmGrain"));
        assert(row("r.ShadowQuality").category == "AlteriaX / Shadows");
        assert(graphics_controls[find("r.ShadowQuality")].hotkey == 0x152);
    }
    {
        using namespace cvar_presets;
        console_graphics_settings.clear();
        graphics_controls.clear();
        SelectCurrentPreset({});
        Clear();
        std::string message;
        auto apply = [&](Change change) {
            const bool ok = Commit(&change,&message);
            if (!ok) std::fprintf(stderr,"%s\n",message.c_str());
            assert(ok);
        };
        auto get = [](const char* name) -> ConsoleGraphicsSetting* {
            for (auto& row : console_graphics_settings)
                if (row.saved && !row.removed && !_stricmp(row.name.c_str(),name)) return &row;
            return nullptr;
        };
        auto reload = [&] {
            console_graphics_settings.clear();
            graphics_controls.clear();
            LoadCVars();
            LoadLibraryState();
            assert(warning.empty());
        };
        auto control = [](const char* name,double value) {
            SharedCVar row;
            row.name = row.label = name;
            row.value_valid = row.enabled = true;
            row.value = value;
            row.category = "My settings";
            return row;
        };
        const auto one = Layer{"user.1","First",{control("r.Shared",2),control("r.One",5)},true,{}};
        const auto two = Layer{"user.2","Second",{control("R.shared",3),control("r.Two",6)},true,{}};
        {
            apply(Add(one,false));
            ReviewAddition(two,{});
            assert(preview.conflicts.size() == 1 && preview.conflicts[0].category == "First");
            preview.Confirm(&message);
            assert(!message.empty() && saved.size() == 2);
            preview.Answer(false,true);
            preview.Confirm(&message);
            preview = {};
            reload();
            assert(saved.size() == 3 && get("r.Shared")->value == 2 && get("r.Two"));
            auto stack = Current();
            std::swap(stack[1],stack[2]);
            apply(Plan(std::move(stack)));
            ReviewAddition(two,{});
            preview.Answer(true,false);
            preview.Confirm(&message);
            preview = {};
            stack = Current();
            std::swap(stack[1],stack[2]);
            apply(Plan(std::move(stack)));
            reload();
            assert(get("r.Shared")->value == 3 && get("r.Shared")->category == "Second / My settings");
            PersonalDraft draft;
            draft.Pick(1,SIZE_MAX,true);
            draft.Pick(2,SIZE_MAX,true);
            assert(draft.winners.at("r.Shared") == 1);
            stack = Current();
            stack[1].enabled = false;
            apply(Plan(std::move(stack)));
            assert(get("r.Shared")->value == 2);
            stack = Current();
            stack[1].enabled = true;
            apply(Plan(std::move(stack)));
            assert(get("r.Shared")->value == 3);
            ReviewAddition({"user.3","Third",{control("r.Shared",4)},true,{}},{});
            preview.Answer(true,true);
            preview.Confirm(&message);
            preview = {};
            assert(get("r.Shared")->value == 4);
            stack = Current();
            stack.pop_back();
            apply(Plan(std::move(stack)));
            reload();
            assert(get("r.Shared")->value == 3);
            apply(Delete({"r.Shared","r.One","r.Two"}));
        }
        {
            auto mixed = one;
            mixed.rows.front().category = "Custom";
            apply(Add(mixed,false));
            cvar_categories::Set("First / Custom",false);
            assert(cvar_categories::Paused(*get("r.Shared")) && !cvar_categories::Paused(*get("r.One")));
            apply(Delete({"r.One"}));
            reload();
            assert(cvar_categories::Paused(*get("r.Shared")));
            cvar_categories::Set("First / Custom",true);
            apply(Delete({"r.Shared"}));
        }
        {
            auto start = Current();
            auto shadow = control("r.LocalShadow",1);
            shadow.category = "Lighting / Inside / Shadows";
            auto reflection = control("r.LocalReflection",2);
            reflection.category = "Lighting / Inside / Reflections";
            auto unrelated = control("r.Unrelated",3);
            unrelated.category = "Evening / Sound";
            auto left = control("r.Remaining",4);
            left.category = "Lighting / Inside / Fog";
            start.front().rows = {shadow,reflection,unrelated,left};
            apply(Plan(std::move(start)));
            cvar_category_order = {reflection.category,shadow.category,unrelated.category};
            cvar_categories::Set("Lighting / Inside",false);
            cvar_categories::Set(unrelated.category,false);
            PersonalDraft draft;
            draft.Pick(0,2,false);
            draft.Pick(0,3,false);
            auto library = cvar_presets::Library();
            assert(draft.SaveAndActivate("Evening",library.size(),&library));
            const auto& order = cvar_category_order;
            const auto position = [&](const std::string& path){return std::find(order.begin(),order.end(),path);};
            assert(cvar_categories::Paused(*get("r.LocalShadow")));
            assert(cvar_categories::Paused(*get("r.LocalReflection")));
            assert(position("Evening / "+reflection.category) < position("Evening / "+shadow.category));
            PersonalDraft again;
            again.Pick(0,SIZE_MAX,false);
            again.Pick(1,SIZE_MAX,true);
            SharedCVarLayout layout;
            cvar_presets::Rows contents;
            assert(ParseCVarSetup(again.Export().c_str(),&contents,&message,&layout));
            assert((layout.categories == std::vector<std::string>{reflection.category,shadow.category}));
            assert(RenamePersonal(&library.back(),"Dusk",&message));
            assert(cvar_categories::Paused(*get("r.Unrelated")));
            assert(position(unrelated.category) != order.end());
            assert(!cvar_categories::paused.contains("Dusk / Sound"));
            reload();
            cvar_categories::paused.clear();
            cvar_categories::Load();
            assert(cvar_categories::Paused(*get("r.LocalShadow")));
            assert(cvar_categories::Paused(*get("r.Unrelated")));
            cvar_categories::Set("Dusk / Lighting / Inside",true);
            assert(!cvar_categories::Paused(*get("r.LocalShadow")));
            assert(cvar_categories::Paused(*get("r.Remaining")));
            cvar_categories::paused.clear();
            cvar_categories::Save();
            cvar_category_order.clear();
            apply(Delete({"r.LocalShadow","r.LocalReflection","r.Unrelated","r.Remaining"}));
        }
        {
            // A later edit to an applied preset can match the setting it
            // covers. Its independent fallback must still survive a restart.
            auto base = Current();
            base.front().rows.push_back(control("r.Shared",1));
            apply(Plan(std::move(base)));
            apply(Add(one,false));
            get("r.Shared")->value = 1;
            apply(Plan(Current()));
            reload();
            auto remove = Current();
            remove.pop_back();
            apply(Plan(std::move(remove)));
            assert(get("r.Shared") && get("r.Shared")->value == 1);
            apply(Delete({"r.Shared"}));
        }
        {
            auto start = Current();
            auto own = control("r.Mine",12);
            own.category = "Custom";
            auto deep = control("r.Deep",25);
            deep.category = "Lighting / Inside / Shadows / Distance";
            start.front().rows = {own,deep};
            apply(Plan(std::move(start)));
            cvar_categories::Set("Custom",false);
            apply(Add(one,false));
            auto library = cvar_presets::Library();
            const size_t slot = library.size();
            PersonalDraft draft;
            draft.Pick(1,0,true);
            assert(!draft.SaveAndActivate("Photo",slot,&library));
            assert(draft.activation && draft.activation->conflicts.size() == 1 && library.size() == slot);
            draft.activation->Answer(true,false);
            assert(draft.SaveAndActivate("Photo",slot,&library));
            const auto id = library[slot].id;
            assert(saved.size() == 3 && saved.back().id == id && saved.back().enabled);
            assert(saved.front().rows.empty() && saved.back().rows.size() == 3);
            assert(get("r.Mine")->category == "Photo / Custom" && get("r.Shared")->category == "Photo / My settings");
            assert(cvar_categories::Paused(*get("r.Mine")) && !cvar_categories::Paused(*get("r.Shared")));
            cvar_categories::Set("Photo / Custom",true);
            assert(get("r.Deep")->category == "Photo / "+deep.category);
            assert(Summary().wins[1] == 1 && Summary().wins[2] == 3);
            assert(!draft.SaveAndActivate("Stale",slot,&library) && library[slot].name == "Photo");
            reload();
            assert(get("r.Deep")->category == "Photo / "+deep.category);
            assert(Current().back().rows[1].category == deep.category);
            // Reordering the headings must not move an explicitly retained control.
            ImGui::CreateContext();
            auto& io = ImGui::GetIO();
            io.IniFilename = nullptr;
            io.DisplaySize = {1024,720};
            unsigned char* pixels = nullptr;
            int width = 0, height = 0;
            io.Fonts->GetTexDataAsRGBA32(&pixels,&width,&height);
            io.Fonts->SetTexID(1);
            static std::vector<std::string> headings;
            const auto render = [](const char* search) {
                headings.clear();
                ImGui::NewFrame();
                ImGui::SetNextWindowSize({540,640});
                ImGui::Begin("Controls");
                const auto left = ImGui::GetCursorPosX();
                DrawCVarEditor(search,CVarView::Saved,nullptr,
                    [](const std::string& path,const char*,float,bool,bool*) {
                        headings.push_back(path);
                        return path != "Photo / Lighting / Inside";
                    },OrderPresetCategories);
                assert(std::abs(left-ImGui::GetCursorPosX()) < 1.f);
                ImGui::End();
                ImGui::Render();
            };
            render("");
            assert(headings.front() == "Photo" && std::find(headings.begin(),headings.end(),
                "Photo / Lighting / Inside / Shadows") == headings.end());
            render("r.Deep");
            assert(headings.size() == 5 && headings.back() == "Photo / "+deep.category);
            const auto swap_priority = [&] {
                auto order = Current();
                std::swap(order[1],order[2]);
                apply(Plan(std::move(order)));
            };
            swap_priority();
            render("");
            assert(headings.front() == "First" && get("r.Shared")->category == "Photo / My settings");
            swap_priority();
            render("");
            assert(headings.front() == "Photo" && get("r.Shared")->category == "Photo / My settings");
            selection = {};
            selection.active = true;
            for (const auto* query : {"","r.Deep","r.Deep","r.Mine"}) {
                ImGui::NewFrame();
                ImGui::Begin("Delete");
                DrawCVarEditor(query,CVarView::Saved,DrawDelete,CategoryHeader,OrderPresetCategories);
                ImGui::End();
                ImGui::Render();
                const auto& tree = selection.tree;
                assert(tree.nodes[tree.nodes.front().children.front()].title == "Photo");
                assert(selection.visible == (*query ? 1 : 4));
                if (std::string_view(query) == "r.Deep")
                    assert(tree.nodes.at(tree.paths.at("Photo / Lighting / Inside")).visible.size() == 1);
            }
            selection = {};
            ImGui::DestroyContext();
            PersonalDraft overwrite;
            const auto& branches = overwrite.sources.back().groups;
            const auto branch = std::find_if(branches.begin(),branches.end(),
                [](const auto& node){return node.title == "Inside";});
            assert(branch != branches.end() && branch->visible.size() == 1 && branch->direct.empty());
            overwrite.Pick(2,SIZE_MAX,true,branch-branches.begin());
            assert(overwrite.winners.size() == 1 && overwrite.winners.contains("r.Deep"));
            overwrite.Pick(2,SIZE_MAX,true);
            assert(!overwrite.SaveAndActivate("Photo",slot,&library) && overwrite.activation);
            overwrite.activation->Answer(true,true);
            assert(overwrite.SaveAndActivate("Photo",slot,&library));
            assert(saved.size() == 3 && saved.back().id == id && get("r.Deep")->category == "Photo / "+deep.category);
            cvar_categories::Set("Photo / Lighting / Inside",false);
            assert(cvar_categories::Paused(*get("r.Deep")) && !cvar_categories::Paused(*get("r.Mine")));
            assert(RenamePersonal(&library[slot],"Evening",&message));
            assert(get("r.Deep")->category == "Evening / "+deep.category);
            cvar_categories::paused.clear();
            cvar_categories::Load();
            assert(cvar_categories::Paused(*get("r.Deep")));
            cvar_categories::Set("Evening / Lighting / Inside",true);
            assert(!cvar_categories::Paused(*get("r.Deep")));
            auto keep = Current();
            keep.pop_back();
            apply(Plan(std::move(keep)));
            assert(!get("r.Deep") && !get("r.Mine") && get("r.Shared")->category == "First / My settings");
            apply(Delete({"r.Shared","r.One"}));
            assert(saved.size() == 1 && !CustomCVarCount());
        }
        // Save an independent control alongside a preset, then apply, reload
        // and remove it. Only the original preset's controls should remain.
        {
            auto base = Current();
            auto custom = control("r.Mine",25);
            custom.custom_description = "Only this control";
            custom.hotkey = 0x156;
            base.front().rows.push_back(custom);
            apply(Plan(std::move(base)));
            apply(Add(one,false));
            PersonalDraft draft;
            assert(draft.winners.size() == 1 && draft.winners.contains(custom.name));
            SharedCVarLayout picked;
            Layer mine{"user.mine","My preset",{},true,{}};
            assert(Parse(&mine,draft.Export().c_str(),&picked,&message));
            assert(mine.rows.size() == 1 && mine.rows.front().hotkey == custom.hotkey &&
                   mine.rows.front().custom_description == custom.custom_description);
            assert(picked.controls.size() == 1 && picked.controls.front() == custom.name);
            auto add = Add(mine,false,picked);
            assert(add.adopted == 1 && add.stack.front().rows.empty() && add.review.remove.empty());
            apply(std::move(add));
            assert(draft.Export().empty());
            reload();
            auto remove = Current();
            assert(remove.front().rows.empty());
            remove.pop_back();
            apply(Plan(std::move(remove)));
            assert(!get("r.Mine") && get("r.Shared") && get("r.One"));
            // Repair the earlier stack format with an identical manual copy.
            auto duplicate = Current();
            duplicate.front().rows.push_back(custom);
            duplicate.push_back(mine);
            apply(Plan(std::move(duplicate)));
            auto version_one = Encode(saved);
            version_one[0] = '1';
            rats::config::Set(kConfigSection,storage,version_one.c_str());
            reload();
            assert(saved.front().rows.empty());
            apply(Delete({"r.Mine","r.Shared","r.One"}));
        }
        auto manual = Current();
        manual.front().rows = {control("r.Shared",1),control("r.Manual",25)};
        apply(Plan(std::move(manual)));
        apply(Add(one,false));
        get("r.Shared")->value = 2.5;
        SaveCVars();
        apply(Add(two,false));
        assert(saved.size() == 3 && get("r.Shared")->value == 3 && CustomCVarCount() == 4);
        reload();
        assert(saved.size() == 3 && get("r.Shared")->value == 3);
        {
            PersonalDraft draft;
            assert(draft.winners.size() == 1 && draft.winners.contains("r.Manual"));
            draft.Pick(1,SIZE_MAX,true);
            assert(draft.winners.size() == 3);
            cvar_presets::Rows picked;
            assert(ParseCVarSetup(draft.Export().c_str(),&picked,&message));
            assert(picked[1].value == 2.5); // Lower preset keeps its own hidden value.
            draft.Pick(2,0,true);
            assert(draft.winners.size() == 3 && draft.selected == 4 && draft.winners.at("r.Shared") == 2);
            assert(ParseCVarSetup(draft.Export().c_str(),&picked,&message));
            assert(picked.back().value == 3);
            strcpy_s(draft.filter,"r.Two");
            draft.Filter();
            draft.Pick(2,SIZE_MAX,true);
            assert(draft.winners.size() == 4 && draft.winners.at("r.Shared") == 2);
            draft.Pick(2,SIZE_MAX,false);
            assert(draft.winners.size() == 3 && draft.winners.at("r.Shared") == 2);
        }
        auto stack = Current();
        stack[2].enabled = false;
        apply(Plan(std::move(stack)));
        assert(get("r.Shared")->value == 2.5 && !get("r.Two"));
        reload();
        stack = Current();
        assert(!stack[2].enabled);
        {
            PersonalDraft draft;
            assert(!draft.winners.contains("r.Two"));
            draft.Pick(2,SIZE_MAX,true);
            assert(draft.winners.contains("r.Two") && !get("r.Two"));
        }
        stack[2].enabled = true;
        std::swap(stack[1],stack[2]);
        apply(Plan(std::move(stack)));
        assert(get("r.Shared")->value == 2.5 && get("r.Two"));
        stack = Current();
        stack.erase(stack.begin()+1);
        apply(Plan(std::move(stack)));
        assert(get("r.Shared")->value == 2.5 && !get("r.Two"));
        apply(Add(two,true));
        assert(saved.size() == 2 && !get("r.One") && get("r.Shared")->value == 3 && get("r.Manual"));
        stack = Current();
        stack.pop_back();
        apply(Plan(std::move(stack)));
        assert(get("r.Shared")->value == 1 && get("r.Manual")->value == 25);
        apply(Add(one,false));
        apply(Add(two,false));
        auto stale = Delete({"r.Shared"});
        SaveCVars();
        assert(!Commit(&stale,&message) && get("r.Shared"));
        apply(Delete({"r.shared","r.One"}));
        reload();
        stack = Current();
        stack.pop_back();
        apply(Plan(std::move(stack)));
        assert(!get("r.Shared") && !get("r.One") && get("r.Manual"));
        apply(Delete({"r.Manual"}));
        assert(saved.size() == 1 && !CustomCVarCount());
        auto group = Current();
        auto& rows = group.front().rows;
        rows = {control("r.Leader",1),control("r.Child",2),control("r.Other",3)};
        rows[0].combined = true;
        rows[0].hotkey = 0x151;
        rows[1].parent = rows[2].parent = rows[0].name;
        rows[0].category = "Personal / Linked";
        apply(Plan(std::move(group)));
        {
            PersonalDraft draft;
            const auto& sections = draft.sources.front().groups;
            assert(sections.size() == 3 && sections[1].title == "Personal" && sections[2].title == "Linked");
            assert(sections[1].count == 3 && sections[2].direct.size() == 3);
            draft.Pick(0,1,false);
            assert(draft.Export().empty());
            draft.Pick(0,0,true);
            cvar_presets::Rows linked;
            assert(ParseCVarSetup(draft.Export().c_str(),&linked,&message) && linked.size() == 3);
            assert(linked[1].linked_to == 0 && linked[2].linked_to == 0);
        }
        auto split = Add({"user.3","Partial",{control("r.Child",4)},true,{}},false);
        assert(!Commit(&split,&message) && get("r.Child")->value == 2);
        apply(Delete({"r.Leader"}));
        assert(get("r.Child")->combined && graphics_controls[0].hotkey == 0x151 &&
               get("r.Other")->linked_to == 0);
        reload();
        assert(get("r.Other")->linked_to == 0);
        get("r.Other")->category = "Different child category";
        cvar_categories::Set("Personal",false);
        assert(cvar_categories::Paused(*get("r.Child")) && cvar_categories::Paused(*get("r.Other")));
        cvar_categories::Set("Personal",true);
        get("r.Child")->owned = true;
        apply(Delete({"r.Child","r.Other"}));
        assert(!CustomCVarCount() && console_graphics_settings.size() == 1 &&
               console_graphics_settings.front().removed && console_graphics_settings.front().refresh);
        console_graphics_settings.front().owned = false;
        CompactRemovedCVars();

        SharedCVarLayout layout;
        Layer nub{"builtin.nub","Nub's Preset",{},true,{}}, natsu{"builtin.natsu","Natsu's Preset",{},true,{}};
        assert(Parse(&nub,kNubPreset,&layout,&message));
        assert(nub.rows.size() == 23 && layout.categories.size() == 7);
        for (const auto& row : nub.rows) assert(CVarCategoryRoot(row.category) == nub.title);
        apply(Add(nub,false,layout));
        assert(Parse(&natsu,kNatsuPreset,&layout,&message));
        assert(natsu.rows.size() == 52 && layout.categories.size() == 13);
        for (const auto& row : natsu.rows) assert(CVarCategoryRoot(row.category) == natsu.title);
        apply(Add(natsu,false,layout));
        reload();
        assert(saved.size() == 3 && saved[2].rows.size() == 52);
        const auto overlap = "r.Lumen.Reflections.DownsampleFactor";
        assert(CVarCategoryRoot(get(overlap)->category) == natsu.title);
        auto& control_row = *get(overlap);
        const auto category = control_row.category;
        control_row.enabled = false;
        const auto before_pause = ExportCVarSetup();
        cvar_categories::Set(category,false);
        cvar_categories::Set(natsu.title,false);
        cvar_categories::paused.clear();
        cvar_categories::Load();
        assert(cvar_categories::Paused(control_row));
        for (const auto& item : natsu.rows) assert(cvar_categories::Paused(*get(item.name.c_str())));
        cvar_categories::Set(natsu.title,true);
        assert(cvar_categories::Paused(control_row));
        cvar_categories::Set(category,true);
        assert(!cvar_categories::Paused(control_row) && !control_row.enabled && ExportCVarSetup() == before_pause);
        control_row.enabled = true;
        PersonalDraft picker;
        assert(picker.Export().empty());
        assert(picker.sources[1].groups.front().children.size() == 7);
        assert(picker.sources[2].groups.front().children.size() == 13);
        picker.Pick(1,SIZE_MAX,true);
        assert(picker.winners.size() == nub.rows.size());
        picker.Pick(2,SIZE_MAX,true);
        assert(picker.winners.size() == CustomCVarCount() && picker.winners.at(overlap) == 2);
        const auto personal_setup = ExportCVarSetup();
        Personal custom{"user.7","Night",personal_setup};
        StorePersonal(0,&custom);
        rats::config::Set(kConfigSection,"Preset.Count",1u);
        const auto personal = cvar_presets::Library();
        assert(personal.size() == 1 && personal[0].id == custom.id && personal[0].setup == personal_setup);
        {
            PersonalDraft from_library;
            from_library.Include(custom.id,custom.name,custom.setup.c_str());
            assert(from_library.winners.size() == CustomCVarCount() && saved.size() == 3);
            assert(from_library.sources[3].groups.front().children.size() == 2);
            from_library.Pick(3,SIZE_MAX,false);
            from_library.Pick(3,0,true);
            assert(from_library.winners.size() == 1 && !from_library.Export().empty());
        }
        Choose(nub.id,nub.title,kNubPreset,&message);
        assert(preview.change && !preview.changes.empty() && preview.change->revision == cvar_setup_revision);
        assert(preview.choose_mode && !preview.replace && preview.change->stack.size() == 3);
        preview.SetReplace(true);
        assert(preview.change->stack.size() == 2 && preview.change->stack.back().id == nub.id);
        preview = {}; // Cancel without changing the stack or remembering Replace.
        Choose(nub.id,nub.title,kNubPreset,&message);
        assert(!preview.replace && saved.size() == 3 && preview.change->stack.size() == 3);
        preview.SetReplace(true);
        preview.SetReplace(false);
        assert(preview.change->stack.size() == 3 && preview.change->stack.back().id == nub.id);
        ImGui::CreateContext();
        auto& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = {1280,920};
        unsigned char* pixels = nullptr;
        int width = 0, height = 0;
        io.Fonts->GetTexDataAsRGBA32(&pixels,&width,&height);
        io.Fonts->SetTexID(1);
        auto theme = theme_ui::palette;
        theme.letters = 2;
        for (auto& face : theme.faces) face.advance.fill(18);
        for (const float w : {960.f,320.f,960.f,320.f}) {
            ImGui::NewFrame();
            ImGui::SetNextWindowSize({w,820});
            ImGui::Begin("Preset manager");
            {
                const rats::ui::skin::Scope scope(w == 320 ? &theme : nullptr);
                strcpy_s(picker.filter,w == 320 ? "Lumen" : "");
                picker.Filter();
                DrawPersonalControls(&picker,personal);
                DrawCVarPresets(&message);
                bool paused = false;
                assert(CategoryHeader(natsu.title,natsu.title.c_str(),0,false,&paused) && !paused);
                assert(CategoryHeader(category,"Reflections",18,false,&paused) && !paused);
                selection = {};
                selection.active = true;
                std::vector<size_t> order;
                for (size_t i = 0; i < console_graphics_settings.size(); ++i) order.push_back(i);
                ImGui::PushID("delete");
                DrawDelete("",w == 320 ? "r.Lumen" : "",&message,cvar_category_order,order);
                ImGui::PopID();
            }
            ImGui::End();
            ImGui::Render();
            assert(ImGui::GetDrawData()->TotalVtxCount < 30000);
        }
        assert(ExportCVarSetup() == personal_setup);
        preview = {};
        ImGui::DestroyContext();
        stack = Current();
        stack.pop_back();
        Request(Plan(std::move(stack)),"Remove "+natsu.title,&message,&saved.back());
        assert(preview.retained && *preview.retained > 0 && *preview.retained+preview.change->review.remove.size() == natsu.rows.size());
        preview.Confirm(&message);
        preview = {};
        assert(CVarCategoryRoot(get(overlap)->category) == nub.title);
        assert(CustomCVarCount() == 23);
        Names all;
        for (const auto& row : nub.rows) all.insert(row.name);
        apply(Delete(all));
        reload();
        assert(saved.size() == 1 && !CustomCVarCount());

        // The legacy key is used only when the old setup actually matches.
        cvar_presets::Rows legacy;
        assert(ParseCVarSetup(kNubPreset,&legacy,&message));
        auto review = ReviewCVarImport(&legacy,false,false);
        assert(review.CanApply(false));
        ImportCVarSetup(&legacy,review);
        SaveCVars();
        SelectCurrentPreset("builtin.nub");
        reload();
        assert(saved.size() == 2 && saved[1].id == nub.id && CVarCategoryRoot(get(overlap)->category) == nub.title);
        const auto original = ExportCVarSetup();
        const auto encoded = ReadString(storage);
        rats::config::Set(kConfigSection,storage,encoded.substr(0,encoded.size()/2).c_str());
        LoadLibraryState();
        assert(!warning.empty() && saved.size() == 1 && ExportCVarSetup() == original);
        Clear();
        SelectCurrentPreset({});
        apply(Delete(all));
        assert(!CustomCVarCount());

        // A selected legacy tier stays selected without a cache, even when
        // another preset is appended before the first successful cache read.
        auto pinned = std::make_shared<alteria::Library>(data);
        pinned->revision.assign(40,'f');
        pinned->configs[0][0].number = 0;
        pinned->configs[0][0].literal = "0";
        const AlteriaSource source{0,6,pinned->revision};
        const auto original_rows = AlteriaRows(*pinned,source.tier,source.memory);
        const auto cache = [&](const std::shared_ptr<alteria::Library>& library) {
            Snapshot snapshot;
            snapshot.library = library;
            preset_update = {};
            preset_update.action = AlteriaAction::Cache;
            preset_update.profile = enhancer_profile;
            preset_update.setup = cvar_setup_revision;
            preset_update.source = current_preset_key;
            preset_update.target.Load(current_preset_key);
            ApplyPresetUpdate(snapshot);
            assert(!preset_update.Pending());
        };
        auto old_setup = Current();
        old_setup.front().rows = original_rows;
        apply(Plan(std::move(old_setup)));
        rats::config::Set(kConfigSection,storage,static_cast<const char*>(nullptr));
        SelectCurrentPreset(source.Key());
        reload();
        cache(nullptr);
        assert(Source(saved) == source.Key());
        apply(Add(one,false));
        assert(current_preset_key == source.Key());
        reload();
        cache(pinned);
        assert(saved[1].rows.size() == original_rows.size() && saved.front().rows.empty());
        SelectCurrentPreset({});
        reload();
        assert(Source(saved) == source.Key() && current_preset_key == source.Key());
        stack = Current();
        stack.erase(stack.begin()+1);
        apply(Plan(std::move(stack)));
        assert(CustomCVarCount() == 2 && get("r.One") && !get("r.ShadowQuality"));
        apply(Delete({"r.One","r.Shared"}));

        // A complete unique match can recover a lost selection. Do not guess
        // a tier from an ambiguous set or a similar personal category.
        stack = Current();
        stack.front().rows = original_rows;
        apply(Plan(std::move(stack)));
        rats::config::Set(kConfigSection,storage,static_cast<const char*>(nullptr));
        reload();
        auto ambiguous = std::make_shared<alteria::Library>(*pinned);
        ambiguous->configs[1] = ambiguous->configs[0];
        cache(ambiguous);
        assert(current_preset_key.empty() && saved.size() == 1);
        cache(pinned);
        assert(current_preset_key == source.Key() && saved.front().rows.empty());
        assert(hdr_preset::Apply(true).empty());
        preview.Confirm(&message);
        preview = {};
        assert(saved.size() == 3 && saved[2].id == hdr_id);
        {
            const auto order = [] {
                CVarCategoryTree tree;
                tree.Add("HDR",{0});
                tree.Add("My settings",{1});
                tree.Add("AlteriaX / Shadows",{2});
                tree.Add("AlteriaX / Texture streaming",{3});
                OrderPresetCategories(&tree);
                std::vector<std::string> titles;
                tree.Visit([&](const auto& node){titles.push_back(node.title);return true;});
                return titles;
            };
            assert((order() == std::vector<std::string>{"HDR","My settings","AlteriaX","Shadows","Texture streaming"}));
            auto reverse = Current();
            std::swap(reverse[1],reverse[2]);
            auto change = Plan(std::move(reverse));
            assert(!change.review.added && !change.review.updated && change.review.remove.empty());
            apply(std::move(change));
            reload();
            assert((order() == std::vector<std::string>{"AlteriaX","Shadows","Texture streaming","My settings","HDR"}));
            reverse = Current();
            std::swap(reverse[1],reverse[2]);
            apply(Plan(std::move(reverse)));
        }
        stack = Current();
        stack.front().rows.push_back(control("r.Personal",9));
        apply(Plan(std::move(stack)));
        stack = Current();
        for (size_t i = 1; i < stack.size(); ++i)
            for (const auto& entry : stack[i].rows) stack.front().rows.push_back(entry);
        auto duplicates = Encode(stack);
        duplicates[0] = '1';
        rats::config::Set(kConfigSection,storage,duplicates.c_str());
        reload();
        assert(saved.front().rows.size() == 1 && saved.front().rows.front().name == "r.Personal");
        cache(pinned);
        stack = Current();
        stack.resize(1);
        apply(Plan(std::move(stack)));
        reload();
        assert(CustomCVarCount() == 1 && get("r.Personal") && current_preset_key.empty());
        apply(Delete({"r.Personal"}));

        auto conflict = one;
        conflict.rows.front().hotkey = 0x141;
        {
            PersonalDraft draft;
            auto library = cvar_presets::Library();
            const auto prior = library.front();
            draft.Include(conflict.id,conflict.title,ExportCVarSetup(conflict.rows).c_str());
            assert(!draft.SaveAndActivate(prior.name,0,&library));
            assert(!draft.shared_hotkeys.empty() && library.front().setup == prior.setup &&
                   cvar_presets::Library().front().setup == prior.setup && saved.size() == 1);
        }
        auto collision = Add(conflict,false);
        assert(!collision.review.shared_hotkeys.empty() && !Commit(&collision,&message));
        assert(!CustomCVarCount() && saved.size() == 1);
        assert(Commit(&collision,&message,true));
        assert(CustomCVarCount() == 2);
    }
    // Optional manual integration check in an isolated cache.
    if (argc == 2 || argc == 3) {
        Snapshot online, cached;
        const std::string prior = argc == 3 ? argv[2] : "";
        auto status = detail::Update(online, true, argv[1], prior);
        std::printf("%s %s\n", status, online.latest.c_str());
        if (!online.checked || !online.library) return 1;
        if (!prior.empty()) assert(online.Baseline(prior));
        detail::Update(cached, false, argv[1]);
        assert(cached.library && cached.library->revision == online.latest);
        for (auto& tier : cached.library->configs) std::printf("%zu controls\n", tier.size());
        for (auto& pool : cached.library->streaming) std::printf("%zu streaming controls\n", pool.size());
        assert(online.library->revision == cached.library->revision);
    }
}
