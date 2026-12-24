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
#include "../menu/alteria.inl"
#include "../menu/hdr_preset.inl"

int main(int argc, char** argv) {
    using namespace silverpalace::alteria;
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
        preset_update.replace.insert("r.BloomQuality");
        preset_update.answered = preset_update.conflicts.size();
        ++cvar_setup_revision;
        ApplyPresetUpdate(snapshot);
        assert(!preset_update.Pending() && ExportCVarSetup() == untouched);
        begin(AlteriaAction::Check);
        ApplyPresetUpdate(snapshot);
        preset_update.replace.insert("r.BloomQuality");
        preset_update.answered = 1;
        ApplyPresetUpdate(snapshot);
        assert(preset_update.Pending() && ExportCVarSetup() == untouched);
        preset_update.replace.insert("r.Tonemapper.Quality");
        preset_update.answered = preset_update.conflicts.size();
        ApplyPresetUpdate(snapshot);
        assert(current_preset_key == updated.Key() && !preset_update.Pending());
        assert(row("r.ShadowQuality").value == 3 && !row("r.ShadowQuality").enabled);
        assert(graphics_controls[find("r.ShadowQuality")].hotkey == 0x152);
        assert(row("r.ViewDistanceScale").value == 1.5 && find("r.MaxAnisotropy") == SIZE_MAX);
        assert(row("r.DistanceFieldAO").label == "My AO switch" && find("r.AOQuality") == SIZE_MAX);
        assert(row("r.Lumen.Reflections.Allow").value == 1);
        assert(row("r.BloomQuality").value == 4 && !row("r.BloomQuality").combined);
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

        const auto tier = current_preset_key;
        const auto count = CustomCVarCount();
        editor_enabled = false;
        assert(!hdr_preset::Apply(true).empty() && CustomCVarCount() == count);
        editor_enabled = true;
        assert(!hdr_preset::Apply(false).empty() && CustomCVarCount() == count);
        cvar_pending = false;
        assert(hdr_preset::Apply(true).empty() && cvar_pending);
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
        assert(hdr_preset::Apply(true).empty() && applied == cvar_setup_revision && !cvar_pending);
        auto& gamut = row("r.HDR.Display.ColorGamut");
        gamut.failed = true;
        gamut.status = "Native setter rejected value";
        assert(std::string_view(hdr_preset::Status()).ends_with(gamut.status));
        assert(hdr_preset::Apply(true).empty() && cvar_pending && !gamut.failed && gamut.refresh);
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
        assert(hdr_preset::Apply(true).empty());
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
