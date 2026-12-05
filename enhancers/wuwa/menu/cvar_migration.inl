// SPDX-License-Identifier: MIT
// One-time import of pre-editor ReShade.ini keys. These are not built-in controls.
void MigrateLegacyCVars() {
  int schema=0;
  if(reshade::get_config_value(nullptr,kConfigSection,"CVar.Schema",schema))return;
  struct Legacy {const char* key;const char* name;const char* label;const char* group;double preset,minimum,maximum,units;bool inverse,toggle;};
  static constexpr Legacy legacy[]={
    {"Graphics.RTShadowSamples","r.RayTracing.Shadow.SamplesPerPixel","Shadow samples","Ray tracing",2.0f,-1.0f,64.0f,1.0f,false,false},
    {"Graphics.LumenGIRayDirections","r.Lumen.ScreenProbeGather.Temporal.MaxRayDirections","GI temporal directions","Ray tracing",32.0f,1.0f,1024.0f,1.0f,false,false},
    {"Graphics.LumenReflectionRayDirections","r.Lumen.Reflections.Temporal.MaxRayDirections","Reflection temporal directions","Ray tracing",32.0f,1.0f,4096.0f,1.0f,false,false},
    {"Graphics.LumenReflectionReconstruction","r.Lumen.Reflections.ScreenSpaceReconstruction","Reflection reconstruction","Ray tracing",1.0f,0.0f,1.0f,1.0f,false,true},
    {"Graphics.ParallelFrustumCull","r.ParallelFrustumCull","Parallel frustum culling","Culling",1.0f,0.0f,1.0f,1.0f,false,true},
    {"Graphics.HZBOcclusion","r.HZBOcclusion","HZB occlusion","Culling",1.0f,0.0f,1.0f,1.0f,false,true},
    {"Graphics.r.Streaming.UsingKuroStreamingPriority","r.Streaming.UsingKuroStreamingPriority","Texture streaming priority","Texture detail",3.0f,0.0f,3.0f,1.0f,false,false},
    {"Graphics.r.MeshBlend.Quality","r.MeshBlend.Quality","Mesh blend quality","Texture detail",3.0f,1.0f,4.0f,1.0f,false,false},
    {"Graphics.wp.Runtime.PlannedLoadingRangeScale","wp.Runtime.PlannedLoadingRangeScale","World loading range","Texture detail",1.0f,0.1f,1.0f,1.0f,false,false},
    {"Graphics.r.Kuro.Foliage.NearCullDistanceMax","r.Kuro.Foliage.NearCullDistanceMax","Near foliage cutoff","View distance",97.5f,1.0f,2000.0f,100.0f,false,false},
    {"Graphics.r.Kuro.Foliage.MiddleCullDistanceMax","r.Kuro.Foliage.MiddleCullDistanceMax","Middle foliage cutoff","View distance",157.5f,1.0f,2000.0f,100.0f,false,false},
    {"Graphics.r.Kuro.Foliage.FarCullDistanceMax","r.Kuro.Foliage.FarCullDistanceMax","Far foliage cutoff","View distance",225.0f,1.0f,2000.0f,100.0f,false,false},
    {"Graphics.r.Kuro.Foliage.GrassCullDistanceMax","r.Kuro.Foliage.GrassCullDistanceMax","Grass cutoff","View distance",225.0f,1.0f,2000.0f,100.0f,false,false},
    {"Graphics.r.Kuro.Foliage.Grass3_0CullDistanceMax","r.Kuro.Foliage.Grass3_0CullDistanceMax","Grass 3.0 cutoff","View distance",300.0f,1.0f,2000.0f,100.0f,false,false},
    {"Graphics.r.SSR.Quality","r.SSR.Quality","SSR quality","Reflections",3.0f,0.0f,4.0f,1.0f,false,false},
    {"Graphics.r.SSR.MaxRoughness","r.SSR.MaxRoughness","SSR roughness cutoff","Reflections",1.0f,0.0f,1.0f,1.0f,false,false},
    {"Graphics.r.SSR.HalfResSceneColor","r.SSR.HalfResSceneColor","Half-resolution SSR input","Reflections",0.0f,0.0f,1.0f,1.0f,false,true},
    {"Graphics.r.Shadow.RadiusThreshold","r.Shadow.RadiusThreshold","Small-shadow cutoff","Shadows",0.01f,0.0f,0.1f,1.0f,false,false},
    {"Graphics.r.Shadow.PerObjectResolutionMin","r.Shadow.PerObjectResolutionMin","Character shadow minimum","Shadows",512.0f,128.0f,2048.0f,1.0f,false,false},
    {"Graphics.r.Shadow.PerObjectResolutionMax","r.Shadow.PerObjectResolutionMax","Character shadow maximum","Shadows",1024.0f,128.0f,2048.0f,1.0f,false,false},
    {"Graphics.r.Shadow.CacheDirectLightShadow","r.Shadow.CacheDirectLightShadow","Shadow caching","Shadows",3.0f,0.0f,3.0f,1.0f,false,false},
    {"Graphics.r.DistanceFieldShadowing","r.DistanceFieldShadowing","Distance-field shadows","Shadows",1.0f,0.0f,1.0f,1.0f,false,true},
    {"Graphics.r.DFShadowQuality","r.DFShadowQuality","Distance-field shadow quality","Shadows",3.0f,0.0f,3.0f,1.0f,false,false},
    {"Graphics.r.AODownsampleFactor","r.AODownsampleFactor","DFAO resolution","Ambient occlusion",2.0f,1.0f,2.0f,1.0f,false,false},
    {"Graphics.r.AmbientOcclusion.Intensity","r.AmbientOcclusion.Intensity","AO intensity","Ambient occlusion",0.9f,0.0f,2.0f,1.0f,false,false},
    {"Graphics.r.SSFS","r.SSFS","Fog scattering","Fog",1.0f,0.0f,1.0f,1.0f,false,true},
    {"Graphics.r.SSFS.DownSampleFator","r.SSFS.DownSampleFator","Fog resolution","Fog",1.0f,1.0f,4.0f,1.0f,false,false},
    {"Graphics.r.Kuro.KuroEnableFFTBloom","r.Kuro.KuroEnableFFTBloom","FFT bloom","Post-processing",1.0f,0.0f,1.0f,1.0f,false,true},
    {"Graphics.r.Kuro.KuroEnableToonFFTBloom","r.Kuro.KuroEnableToonFFTBloom","Toon FFT bloom","Post-processing",1.0f,0.0f,1.0f,1.0f,false,true},
    {"Graphics.r.Kuro.KuroBloomStreak","r.Kuro.KuroBloomStreak","Bloom streaks","Post-processing",1.0f,0.0f,1.0f,1.0f,false,true},
    {"Graphics.r.EnableLensflareSceneSample","r.EnableLensflareSceneSample","Lens flare","Post-processing",1.0f,0.0f,1.0f,1.0f,false,true},
    {"Graphics.r.SceneColorFringeQuality","r.SceneColorFringeQuality","Chromatic aberration","Post-processing",1.0f,0.0f,1.0f,1.0f,false,true},
    {"Graphics.r.Kuro.NiagaraBlur.Enable","r.Kuro.NiagaraBlur.Enable","Effect radial blur","Post-processing",1.0f,0.0f,1.0f,1.0f,false,true},
    {"Graphics.r.DepthOfFieldQuality","r.DepthOfFieldQuality","Depth of field","Post-processing",2.0f,0.0f,4.0f,1.0f,false,false},
    {"Graphics.a.URO.Enable","a.URO.Enable","Animation rate optimization","Effects / Others",1.0f,0.0f,1.0f,1.0f,false,true},
    {"Graphics.a.URO.EnableScreenRatio","a.URO.EnableScreenRatio","Screen-size animation optimization","Effects / Others",1.0f,0.0f,1.0f,1.0f,false,true},
    {"Graphics.r.DetailMode","r.DetailMode","Effect detail","Effects / Others",2.0f,0.0f,2.0f,1.0f,false,false},
    {"Graphics.r.Upscale.Quality","r.Upscale.Quality","Spatial upscale quality","Effects / Others",3.0f,0.0f,3.0f,1.0f,false,false},
    {"Graphics.r.LightShaftDownSampleFactor","r.LightShaftDownSampleFactor","Light-shaft resolution","Effects / Others",1.0f,1.0f,8.0f,1.0f,false,false},
    {"Graphics.r.Kuro.KuroTyndallScatteringsDownSampleFactor","r.Kuro.KuroTyndallScatteringsDownSampleFactor","Tyndall resolution","Effects / Others",1.0f,1.0f,8.0f,1.0f,false,false},
    {"Graphics.r.TyndallScatteringQuality","r.TyndallScatteringQuality","Tyndall scattering","Effects / Others",1.0f,0.0f,1.0f,1.0f,false,true},
    {"Graphics.r.KuroVolumetricLight.ColorMaskDownSampleFactor","r.KuroVolumetricLight.ColorMaskDownSampleFactor","Volumetric mask resolution","Effects / Others",1.0f,1.0f,4.0f,1.0f,false,false},
    {"Graphics.r.KuroVolumetricLight.DownSampleFactor","r.KuroVolumetricLight.DownSampleFactor","Volumetric light resolution","Effects / Others",1.0f,1.0f,4.0f,1.0f,false,false},
    {"Graphics.r.Kuro.KuroFFTDynamicQuality","r.Kuro.KuroFFTDynamicQuality","Automatic FFT quality","Effects / Others",1.0f,0.0f,1.0f,1.0f,false,true},
    {"Graphics.r.Kuro.KuroFFTHighQuality","r.Kuro.KuroFFTHighQuality","FFT resolution","Effects / Others",1.0f,1.0f,4.0f,1.0f,false,false},
    {"Graphics.r.KuroDownsampleTranslucencyFullRes","r.KuroDownsampleTranslucencyFullRes","Full-resolution translucency","Effects / Others",1.0f,0.0f,1.0f,1.0f,false,true},
    {"Graphics.r.Kuro.InteractionEffect.UseCppWaterEffect","r.Kuro.InteractionEffect.UseCppWaterEffect","Native water interaction","Effects / Others",1.0f,0.0f,1.0f,1.0f,false,true},
    {"Graphics.foliage.DensityScaleLOD.DrawCallOptimize","foliage.DensityScaleLOD.DrawCallOptimize","Foliage draw-call optimization","Effects / Others",1.0f,0.0f,1.0f,1.0f,false,true},
    {"Graphics.wp.Runtime.SoraGridBlackListHeight","wp.Runtime.SoraGridBlackListHeight","Flight loading height","Effects / Others",200.0f,0.0f,2000.0f,100.0f,false,false},
    {"Graphics.r.Lumen.ScreenProbeGather.Temporal.DistanceThreshold","r.Lumen.ScreenProbeGather.Temporal.DistanceThreshold","GI history rejection","Ray tracing",0.03f,0.001f,0.2f,1.0f,false,false},
    {"Graphics.r.Lumen.Reflections.AsyncCompute","r.Lumen.Reflections.AsyncCompute","Async reflections","Ray tracing",1.0f,0.0f,1.0f,1.0f,false,true},
    {"Graphics.r.Lumen.Reflections.ScreenTraces","r.Lumen.Reflections.ScreenTraces","Reflection screen traces","Ray tracing",1.0f,0.0f,1.0f,1.0f,false,true},
    {"Graphics.r.Lumen.Reflections.SmoothBias","r.Lumen.Reflections.SmoothBias","Reflection smoothness bias","Ray tracing",0.5f,0.0f,1.0f,1.0f,false,false},
    {"Graphics.StaticMeshLODMultiplier","r.StaticMeshLODDistanceScale","Static mesh LOD distance","Texture detail",1.0f,1.0f,32.0f,1.0f,true,false},
    {"Graphics.foliage.LODDistanceScale","foliage.LODDistanceScale","Foliage LOD distance","Texture detail",1.0f,1.0f,32.0f,1.0f,false,false},
    {"Graphics.r.ViewDistanceScale","r.ViewDistanceScale","Object draw distance","View distance",1.0f,1.0f,32.0f,1.0f,false,false},
    {"Graphics.r.BatchSystem.CullDistance","r.BatchSystem.CullDistance","Batched mesh draw distance","View distance",20.0f,1.0f,640.0f,100.0f,false,false},
  };
  for(const auto& old:legacy) {
    double value=old.preset;
    if(!reshade::get_config_value(nullptr,kConfigSection,old.key,value))continue;
    if(!std::isfinite(value))continue;
    const auto index=AddCVar(old.name);if(index==SIZE_MAX)continue;
    auto& entry=console_graphics_settings[index];
    value=std::clamp(value,old.minimum,old.maximum);
    entry.value=old.inverse?1.0/value:value*old.units;
    entry.minimum=old.inverse?1.0/old.maximum:old.minimum*old.units;
    entry.maximum=old.inverse?1.0/old.minimum:old.maximum*old.units;
    entry.label=old.label;entry.category=old.group;
    entry.widget=old.toggle?GraphicsWidget::Toggle:GraphicsWidget::Slider;
    entry.saved=true;entry.value_valid=true;
    reshade::get_config_value(nullptr,kConfigSection,(std::string(old.key)+".Enabled").c_str(),entry.enabled);
    auto& control=graphics_controls[kConsoleGraphicsControlBase+index];
    control.value=entry.value;control.enabled=entry.enabled;
    reshade::get_config_value(nullptr,kConfigSection,(std::string(old.key)+".Hotkey").c_str(),control.hotkey);
    if(!wuwa::hotkeys::Valid(control.hotkey))control.hotkey=0;
  }
  int resolution=0;bool enabled=true;
  if(reshade::get_config_value(nullptr,kConfigSection,"Graphics.CSMResolution",resolution) && resolution>0) {
    const auto index=AddCVar("r.Shadow.MaxCSMResolution");
    if(index!=SIZE_MAX) {
      auto& entry=console_graphics_settings[index];
      reshade::get_config_value(nullptr,kConfigSection,"Graphics.CSMResolution.Enabled",enabled);
      entry.label="CSM resolution";entry.category="Shadows";entry.widget=GraphicsWidget::Slider;
      entry.minimum=512;entry.maximum=4096;entry.value=std::min(resolution,4096);
      entry.saved=true;entry.value_valid=true;entry.enabled=enabled;
      auto& control=graphics_controls[kConsoleGraphicsControlBase+index];control.value=entry.value;control.enabled=enabled;
      reshade::get_config_value(nullptr,kConfigSection,"Graphics.CSMResolution.Hotkey",control.hotkey);
    }
  }
  double scale=1;enabled=true;
  reshade::get_config_value(nullptr,kConfigSection,"Graphics.ShadowDistance",scale);
  reshade::get_config_value(nullptr,kConfigSection,"Graphics.ShadowDistance.Enabled",enabled);
  if(std::isfinite(scale) && scale>1) {
    scale=std::min(scale,5.0);
    for(unsigned i=0;i<8;++i) {
      const auto name=i==0?std::string("r.Shadow.DistanceScale"):"r.Shadow.CSM"+std::to_string(i-1)+"Distance";
      const auto index=AddCVar(name);if(index==SIZE_MAX)continue;
      auto& entry=console_graphics_settings[index];
      entry.category="Shadows";entry.saved=true;entry.enabled=enabled;
      entry.migration_scale=scale;entry.migration_cap=i==0?2:0;
      graphics_controls[kConsoleGraphicsControlBase+index].enabled=enabled;
    }
  }
  SaveCVars();
}
