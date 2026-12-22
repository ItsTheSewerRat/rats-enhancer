// SPDX-License-Identifier: MIT
#include "../cvars/alteria.hpp"
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdio>

namespace console { enum class Kind { Integer, Float, String, Boolean }; }
constexpr char kCVarWaitingStatus[] = "Waiting";
#include "../../../shared/include/rats/cvars/settings.inl"
#include "../cvars/alteria_controls.inl"

int main(int argc, char** argv) {
    using namespace silverpalace::alteria;
    {
        ConsoleGraphicsSetting row;
        row.name = row.label = "r.Shadow.RadiusThreshold";
        row.category = "AlteriaX";
        row.value = .04;
        alteria_controls::Upgrade(&row);
        assert(row.widget == GraphicsWidget::Slider && !row.whole_numbers && row.value == .04);
        assert(row.minimum == 0 && row.maximum == .1 && row.name != row.label);
        row = {};
        row.name = "r.streaming.dropmips";
        row.label = "My setting";
        row.category = "AlteriaX streaming";
        row.value = 3;
        alteria_controls::Upgrade(&row);
        assert(row.widget == GraphicsWidget::Input && row.label == "My setting");
        row.label = row.name;
        alteria_controls::Upgrade(&row);
        assert(row.widget == GraphicsWidget::Dropdown && row.options.size() == 4 && row.whole_numbers);
        assert(row.options.back().value == row.value);
        row = {};
        row.name = row.label = "SP.MouseSmoothEnable";
        row.category = "AlteriaX";
        row.value = 2;
        alteria_controls::Upgrade(&row);
        assert(row.widget == GraphicsWidget::Input && row.value == 2);
        row.label = row.name;
        row.value = 1;
        row.whole_numbers = false;
        alteria_controls::Upgrade(&row);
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
        if (size) files[0] += "[WindowsClient " + std::to_string(size) + " DeviceProfile]\r\nCVars=r.Test=" + std::to_string(size) + "\r\n";
    for (size_t i = 1; i < files.size(); ++i)
        files[i] = "\xef\xbb\xbf[SystemSettings]\r\n;r.FilmGrain=0\nr.Value = -0.5 ; test\nSP.MouseSmoothEnable=0\n"
                   "[/Script/Engine.RendererSettings]\nr.XeFG.Load=0\n";
    Library data;
    assert(Parse(files, data));
    assert(data.streaming[0].empty() && data.streaming[6][0].number == 16384);
    assert(data.configs[4].size() == 2 && data.configs[4][0].number == -0.5);
    assert(data.Streaming("R.streaming.PoolSize") && data.Streaming("r.RenderTargetPoolMin"));
    assert(data.profile_names.size() == 1); // Same key in all six profiles.
    assert(data.Streaming("r.TEST") && !data.Streaming("r.Value"));
    assert(!data.Streaming("r.StreamingSomethingElse"));
    assert(Revision(std::string(40,'a')) && !Revision(std::string(40,'z')));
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
        assert(state.pending_cache && state.library && state.CanReview(""));
        detail::Update(state, false, path); // Retry the same files without a new download.
        assert(!state.pending_cache && state.latest.empty());
        Snapshot cached;
        detail::Update(cached, false, path);
        assert(cached.library && cached.library->revision == previous);
        assert(cached.CanReview(previous) && !cached.Outdated(applied) && !cached.CanReview(applied));
        cached.latest = applied;
        detail::Publish(cached, {}, path); // Incomplete refresh must leave the previous library intact.
        assert(cached.library->revision == previous && !cached.CanReview(applied) && !cached.CanReview(previous));
        assert(cached.Outdated(previous) && !cached.Outdated(applied));
        detail::Publish(cached, files, path);
        assert(cached.CanReview(applied) && cached.CanReview(previous) && !cached.pending_cache);
        cached.busy = true;
        assert(!cached.CanReview(applied));
        Snapshot reloaded;
        detail::Update(reloaded, false, path);
        assert(reloaded.library && reloaded.library->revision == applied);
        fs::remove(path);
        fs::remove(dir);
    }
    for (auto bad : {"r.X=nan", "r.X=1; harmless\nexec=1", "r.X=1\nr.x=2", "r.X=1 && x", "exec=1", "r.X=1e400",
                     "r.XeFG.Load=1", "r.streamline.dlssg.load=1", "r.FidelityFX.FI.Load=0", ""}) {
        files[3] = std::string("[SystemSettings]\n") + bad;
        assert(!Parse(files, data));
        assert(data.configs[4].size() == 2);
    }
    files[3] = "[SystemSettings]\nr.TEST=1";
    assert(!Parse(files, data)); // Conflicts with the streaming profile.
    files[3] = files[1];
    files[0].clear();
    assert(!Parse(files, data));
    // Optional manual integration check in an isolated cache.
    if (argc == 2) {
        Snapshot online, cached;
        auto status = detail::Update(online, true, argv[1]);
        std::printf("%s %s\n", status, online.latest.c_str());
        if (!online.library) return 1;
        detail::Update(cached, false, argv[1]);
        assert(cached.library && cached.library->revision == online.latest);
        for (auto& tier : cached.library->configs) std::printf("%zu controls\n", tier.size());
        for (auto& pool : cached.library->streaming) std::printf("%zu streaming controls\n", pool.size());
        assert(online.library->revision == cached.library->revision);
    }
}
