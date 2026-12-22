// SPDX-License-Identifier: MIT
// Presentation defaults only. Keep the downloaded value, literal and native name.
namespace alteria_controls {
struct Control {
    const char* name;
    const char* label;
    GraphicsWidget widget;
    bool integer;
    double minimum = 0, maximum = 100;
    std::vector<CVarOption> options{};
};

const Control* Find(const std::string& name) {
    using enum GraphicsWidget;
    static const std::vector<CVarOption> resolution{{"512",512},{"1024",1024},{"2048",2048},{"4096",4096},{"8192",8192}};
    static const std::vector<CVarOption> anisotropy{{"1x",1},{"2x",2},{"4x",4},{"8x",8},{"16x",16}};
    static const Control controls[]{
        {"r.ScreenPercentage.MinResolution", "Minimum render resolution", Input, true},
        {"r.PSOPrecaching", "PSO precaching", Toggle, true},
        {"r.SceneColorFringeQuality", "Chromatic aberration", Toggle, true},
        {"r.Tonemapper.Sharpen", "Tonemapper sharpening (-1 = game)", Slider, false, -1, 10},
        {"r.ShadowQuality", "Shadow quality", Dropdown, true, 0, 5,
            {{"Off",0},{"Low",1},{"Medium",2},{"High",3},{"Very high",4},{"Maximum",5}}},
        {"r.Shadow.RadiusThreshold", "Shadow radius threshold", Slider, false, 0, .1},
        {"r.Shadow.MaxResolution", "Maximum shadow resolution", Dropdown, true, 512, 8192, resolution},
        {"r.Shadow.MaxCSMResolution", "Cascaded shadow resolution", Dropdown, true, 512, 8192, resolution},
        {"r.Shadow.DistanceScale", "Shadow distance scale", Slider, false, 0, 2},
        {"r.Shadow.PreShadowResolutionFactor", "Pre-shadow resolution scale", Slider, false, 0, 2},
        {"r.DistanceFieldAO", "Distance field ambient occlusion", Toggle, true},
        {"r.AOQuality", "Distance field AO quality", Dropdown, true, 0, 2, {{"Off",0},{"Medium",1},{"High",2}}},
        {"r.AmbientOcclusionMaxQuality", "Maximum ambient occlusion quality", Slider, true, -100, 100},
        {"r.SkylightIntensityMultiplier", "Skylight intensity", Slider, false, 0, 2},
        {"r.MaxAnisotropy", "Anisotropic filtering", Dropdown, true, 1, 16, anisotropy},
        {"r.VT.MaxAnisotropy", "Virtual texture anisotropy", Dropdown, true, 1, 16, anisotropy},
        {"r.StaticMeshLODDistanceScale", "Static mesh LOD distance scale", Slider, false, 0, 4},
        {"r.ViewDistanceScale", "View distance scale", Slider, false, 0, 5},
        {"r.LightMaxDrawDistanceScale", "Light draw distance scale", Slider, false, 0, 5},
        {"r.RayTracing.LightGridLocalLights", "Ray-traced local lights", Toggle, true},
        {"r.Lumen.DiffuseIndirect.Allow", "Allow Lumen indirect lighting", Toggle, true},
        {"r.Lumen.LocalGI.Allow", "Allow Lumen local GI", Toggle, true},
        {"r.Lumen.LocalGI.Enable", "Enable Lumen local GI", Toggle, true},
        {"r.Lumen.TranslucencyVolume.GridPixelSize", "Lumen translucency grid size", Dropdown, true, 8, 64,
            {{"8 px",8},{"16 px",16},{"32 px",32},{"64 px",64}}},
        {"r.Lumen.ScreenProbeGather.RadianceCache.ProbeResolution", "Lumen radiance probe resolution", Dropdown, true, 8, 32,
            {{"8",8},{"16",16},{"32",32}}},
        {"r.Lumen.ScreenProbeGather.IntegrateDownsampleFactor", "Lumen probe downsampling", Dropdown, true, 1, 4,
            {{"1x",1},{"2x",2},{"4x",4}}},
        {"r.Lumen.ScreenProbeGather.Temporal.MaxFramesAccumulated", "Lumen probe history (frames)", Slider, false, 1, 64},
        {"r.SSR.TraceMethod", "Screen-space reflection trace method", Input, true},
        {"r.SSR.HalfResSceneColor", "Half-resolution SSR scene color", Toggle, true},
        {"r.SSR.MaxRoughness", "SSR maximum roughness", Slider, false, -1, 1},
        {"r.SSR.ForceVRS", "Force variable rate shading for SSR", Toggle, true},
        {"r.Lumen.Reflections.Allow", "Allow Lumen reflections", Toggle, true},
        {"r.Lumen.Reflections.DownsampleFactor", "Lumen reflection downsampling", Dropdown, true, 1, 2, {{"1x",1},{"2x",2}}},
        {"r.Lumen.Reflections.DownsampleCheckerboard", "Checkerboard reflection sampling", Toggle, true},
        {"r.Lumen.TranslucencyReflections.FrontLayer.Allow", "Allow front layer reflections", Toggle, true},
        {"r.Lumen.TranslucencyReflections.FrontLayer.Enable", "Enable front layer reflections", Toggle, true},
        {"r.Lumen.Reflections.GGXSamplingBias", "Reflection GGX sampling bias", Slider, false, 0, 1},
        {"r.Lumen.Reflections.SmoothBias", "Reflection smoothness bias", Slider, false, 0, 1},
        {"r.Lumen.Reflections.BilateralFilter", "Reflection bilateral filter", Toggle, true},
        {"r.Lumen.Reflections.ScreenSpaceReconstruction", "Reflection screen-space reconstruction", Toggle, true},
        {"r.Lumen.Reflections.Temporal", "Temporal reflection filter", Toggle, true},
        {"r.Lumen.Reflections.Temporal.MaxFramesAccumulated", "Reflection history (frames)", Slider, false, 1, 64},
        {"r.TemporalAACurrentFrameWeight", "Temporal AA current frame weight", Slider, false, 0, 1},
        {"r.TSR.History.UpdateQuality", "TSR history update quality", Dropdown, true, 0, 3,
            {{"Low",0},{"Medium",1},{"High",2},{"Epic",3}}},
        {"r.TSR.RejectionAntiAliasingQuality", "TSR rejection AA quality", Dropdown, true, 0, 2,
            {{"Off",0},{"Low",1},{"High",2}}},
        {"r.TSR.Velocity.WeightClampingSampleCount", "TSR velocity sample count", Slider, false, 0, 16},
        {"r.TSR.ShadingRejection.Flickering.Period", "TSR flicker period", Slider, false, 0, 10},
        {"r.TSR.Velocity.WeightClampingPixelSpeed", "TSR velocity threshold", Slider, false, 0, 10},
        {"a.URO.ForceAnimRate", "Forced animation update interval", Input, true},
        {"r.Upscale.Quality", "Spatial upscaling filter", Dropdown, true, 0, 5,
            {{"Nearest",0},{"Bilinear",1},{"Directional",2},{"Bicubic",3},{"Lanczos",4},{"Gaussian",5}}},
        {"SP.MouseSmoothEnable", "Mouse smoothing", Toggle, true},
        {"r.Streaming.PoolSize", "Texture pool (MB)", Input, true},
        {"r.RenderTargetPoolMin", "Minimum render target pool (MB)", Input, true},
        {"r.Streaming.PoolSizeForMeshes", "Mesh pool (MB, -1 = shared)", Input, true},
        {"r.Streaming.ProtectVisibleMips", "Protect visible mip levels", Toggle, true},
        {"r.Streaming.DropMips", "Discard mip levels", Dropdown, true, 0, 3,
            {{"None",0},{"Cached",1},{"Cached and hidden",2},{"Mode 3",3}}},
        {"r.Streaming.Boost", "Texture resolution boost", Slider, false, 0, 4},
    };
    for (const auto& control : controls)
        if (!_stricmp(control.name, name.c_str())) return &control;
    return nullptr;
}

void Configure(CVarConfiguration* row, const Control& control) {
    row->label = control.label;
    row->widget = control.widget;
    row->whole_numbers = control.integer && std::trunc(row->value) == row->value;
    // A future preset may introduce a mode this build doesn't know.
    if ((control.widget == GraphicsWidget::Toggle && row->value != 0 && row->value != 1)
        || (control.widget == GraphicsWidget::Dropdown && std::none_of(control.options.begin(), control.options.end(),
            [&](const auto& option) { return option.value == row->value; }))) {
        row->widget = GraphicsWidget::Input;
    } else {
        row->minimum = std::min(control.minimum, row->value);
        row->maximum = std::max(control.maximum, row->value);
        row->options = control.options;
    }
}

bool Preset(const CVarConfiguration& row) {
    return row.category == "AlteriaX" || row.category == "AlteriaX streaming";
}

void ApplyNativeType(CVarConfiguration* row, console::Kind kind) {
    const auto* control = Find(row->name);
    if (!control || row->label != control->label || row->widget != control->widget ||
        row->whole_numbers != control->integer || row->combined || row->linked_to != SIZE_MAX) return;
    if (kind == console::Kind::Boolean && (row->value == 0 || row->value == 1)) {
        row->widget = GraphicsWidget::Toggle;
        row->options.clear();
        row->whole_numbers = true;
    } else if (kind == console::Kind::Integer && std::trunc(row->value) == row->value) {
        row->whole_numbers = true;
    } else if (kind == console::Kind::Float && row->widget != GraphicsWidget::Toggle) {
        row->whole_numbers = false;
    }
}

void Upgrade(ConsoleGraphicsSetting* row) {
    if (!Preset(*row) || row->label != row->name || row->widget != GraphicsWidget::Input ||
        row->text || row->combined || row->linked_to != SIZE_MAX || row->whole_numbers ||
        !row->custom_description.empty() || !row->options.empty() || row->minimum != 0 || row->maximum != 100) return;
    if (const auto* control = Find(row->name)) Configure(row, *control);
}
}
