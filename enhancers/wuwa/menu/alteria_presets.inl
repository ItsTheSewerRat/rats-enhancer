// SPDX-License-Identifier: MIT
#pragma once
// Active runtime CVars from https://github.com/AlteriaX/WuWa-Configs (Configs 1–5).
struct PresetCVar {
  const char *name,*label,*category;
  GraphicsWidget widget;
  bool whole;
  double minimum,maximum;
  const char* options;
  std::array<std::optional<double>,5> values;
  unsigned enabled_tiers=0b11111;
  bool extra=false;
};
constexpr PresetCVar kAlteriaCVars[]={
  // Enhancer additions. Disabled tiers leave the game's value in effect.
  {"r.Shadow.MaxCSMResolution","CSM resolution","Shadows",GraphicsWidget::Dropdown,true,1024,4096,"1024\n2048\n4096",{4096,2048,1024,1024,1024},0b00011,true},
  {"r.Shadow.DistanceScale","Shadow distance","Shadows",GraphicsWidget::Slider,false,0.5,5,"",{1,1,1,1,1},0b00001,true},
  {"r.ViewDistanceScale","Object draw distance","View distance",GraphicsWidget::Slider,true,1,5,"",{3,2,1,1,1},0b00011,true},
  {"r.HZBOcclusion","HZB occlusion","Culling",GraphicsWidget::Toggle,true,0,1,"",{1,1,1,1,1},0b00001,true},
  {"r.RayTracing.Shadow.SamplesPerPixel","Shadow samples","Ray tracing",GraphicsWidget::Slider,true,1,16,"",{2,1,1,1,1},0b00001,true},
  {"r.Lumen.ScreenProbeGather.Temporal.MaxRayDirections","GI temporal directions","Ray tracing",GraphicsWidget::Slider,true,1,256,"",{32,16,16,16,16},0b00001,true},
  {"r.Lumen.Reflections.Temporal.MaxRayDirections","Reflection temporal directions","Ray tracing",GraphicsWidget::Slider,true,1,256,"",{32,16,16,16,16},0b00001,true},
  {"r.Lumen.Reflections.ScreenSpaceReconstruction","Reflection reconstruction","Ray tracing",GraphicsWidget::Toggle,true,0,1,"",{1,1,1,1,1},0b00001,true},
  {"r.ParallelFrustumCull", "Parallel frustum culling", "Culling", GraphicsWidget::Toggle, true, 0, 1, "", {1, 1, 1, 1, 1}},
  {"r.SceneColorFringeQuality", "Chromatic aberration", "Post-processing", GraphicsWidget::Toggle, true, 0, 1, "", {0, 0, 0, 0, 0}},
  {"r.Shadow.RadiusThreshold", "Small-shadow radius threshold", "Shadows", GraphicsWidget::Slider, false, 0, 0.1, "", {0.01, 0.01, 0.01, 0.02, 0.06}},
  {"r.Shadow.PerObjectResolutionMax", "Per-object shadow maximum", "Shadows", GraphicsWidget::Dropdown, true, 128, 2048, "128\n256\n512\n768\n1024\n2048", {1024, 768, 768, 512, 256}},
  {"r.Shadow.PerObjectResolutionMin", "Per-object shadow minimum", "Shadows", GraphicsWidget::Dropdown, true, 128, 2048, "128\n256\n512\n768\n1024\n2048", {1024, 768, 768, 512, 256}},
  {"r.DistanceFieldShadowing", "Distance-field shadows", "Shadows", GraphicsWidget::Toggle, true, 0, 1, "", {1, std::nullopt, 0, 0, 0}},
  {"r.DFShadowQuality", "Distance-field shadow quality", "Shadows", GraphicsWidget::Dropdown, true, 0, 3, "0 Off\n1 Low\n2 Medium\n3 High", {3, std::nullopt, std::nullopt, std::nullopt, std::nullopt}},
  {"r.AODownsampleFactor", "Distance-field AO resolution", "Ambient occlusion", GraphicsWidget::Dropdown, true, 1, 2, "1 Full\n2 Half", {1, 2, 2, 2, std::nullopt}},
  {"r.AmbientOcclusion.Intensity", "AO intensity override", "Ambient occlusion", GraphicsWidget::Slider, false, -1, 2, "", {-1, -1, -1, -1, std::nullopt}},
  {"r.AmbientOcclusionMaxQuality", "Screen-space AO quality limit", "Ambient occlusion", GraphicsWidget::Slider, false, -100, 100, "", {100, 100, 100, 100, 0}},
  {"foliage.LODDistanceScale", "Foliage LOD distance scale", "View distance", GraphicsWidget::Slider, false, 1, 32, "", {3, 2, 1, 1, 1}, 0b00011},
  {"r.Kuro.Foliage.NearCullDistanceMax", "Near foliage cutoff", "View distance", GraphicsWidget::Slider, true, 100, 200000, "", {13000, 9750, 9750, 6500, 5000}},
  {"r.Kuro.Foliage.MiddleCullDistanceMax", "Middle foliage cutoff", "View distance", GraphicsWidget::Slider, true, 100, 200000, "", {21000, 15750, 15750, 10500, 7500}},
  {"r.Kuro.Foliage.FarCullDistanceMax", "Far foliage cutoff", "View distance", GraphicsWidget::Slider, true, 100, 200000, "", {45000, 35000, 22500, 15000, 7500}},
  {"r.Kuro.Foliage.GrassCullDistanceMax", "Grass cutoff", "View distance", GraphicsWidget::Slider, true, 100, 200000, "", {45000, 35000, 22500, 15000, 7500}},
  {"r.Kuro.Foliage.Grass3_0CullDistanceMax", "Grass 3.0 cutoff", "View distance", GraphicsWidget::Slider, true, 100, 200000, "", {50000, 40000, 35000, 15000, 7500}},
  {"wp.Runtime.SoraGridBlackListHeight", "Flight grid blacklist height", "World streaming", GraphicsWidget::Slider, true, 0, 200000, "", {20000, 15000, 10000, 7500, 1500}},
  {"r.Streaming.UsingKuroStreamingPriority", "Texture streaming priority", "Texture streaming", GraphicsWidget::Dropdown, true, 0, 3, "0 Off\n1 Retention\n2 Loading\n3 Retention and loading", {0, 0, 0, 0, 0}},
  {"r.StaticMeshLODDistanceScale", "Static mesh LOD distance scale", "Model detail", GraphicsWidget::Slider, false, 0.03125, 2, "", {0.5, 0.5, 0.5, 0.7, 0.7}},
  {"wp.Runtime.PlannedLoadingRangeScale", "Planned grid loading range scale", "World streaming", GraphicsWidget::Slider, false, 0.1, 4, "", {1.0, 1.0, 0.9, 0.6, 0.4}},
  {"r.Kuro.SkeletalMesh.DistanceLODBaseFOV", "Skeletal mesh LOD reference FOV", "Model detail", GraphicsWidget::Slider, false, 30, 170, "", {150.0, 150.0, 150.0, 150.0, 150.0}},
  {"r.TyndallScatteringQuality", "Light shaft scattering", "Lighting", GraphicsWidget::Toggle, true, 0, 1, "", {1, 1, 0, 0, 0}},
  {"r.LightShaftDownSampleFactor", "Light shaft downsample factor", "Lighting", GraphicsWidget::Slider, true, 1, 8, "", {1, 1, 1, 1, 2}},
  {"r.Kuro.KuroTyndallScatteringsDownSampleFactor", "Tyndall scattering downsample factor", "Lighting", GraphicsWidget::Slider, true, 1, 8, "", {1, 1, 1, 2, 2}},
  {"r.KuroVolumetricLight.ColorMaskDownSampleFactor", "Volumetric light mask downsample factor", "Lighting", GraphicsWidget::Slider, true, 1, 4, "", {1, 1, 1, 2, 4}},
  {"r.KuroVolumetricLight.DownSampleFactor", "Volumetric light downsample factor", "Lighting", GraphicsWidget::Slider, true, 1, 4, "", {1, 1, 1, 2, 4}},
  {"r.SSR.MaxRoughness", "SSR roughness cutoff", "Reflections", GraphicsWidget::Slider, false, -1, 1, "", {1.0, 1.0, 1.0, 1.0, std::nullopt}},
  {"r.SSR.HalfResSceneColor", "Half-resolution SSR input", "Reflections", GraphicsWidget::Toggle, true, 0, 1, "", {0, 0, 0, 0, std::nullopt}},
  {"a.URO.Enable", "Animation update-rate optimization", "Animation", GraphicsWidget::Toggle, true, 0, 1, "", {0, 0, 0, 0, 0}},
  {"a.URO.EnableScreenRatio", "Screen-size animation optimization", "Animation", GraphicsWidget::Toggle, true, 0, 1, "", {0, 0, 0, 0, 0}},
  {"r.Upscale.Quality", "Spatial upscaling filter", "Rendering", GraphicsWidget::Dropdown, true, 0, 5, "0 Nearest\n1 Bilinear\n2 Sharpened directional\n3 Catmull-Rom\n4 Lanczos\n5 Gaussian", {3, 3, 3, 3, 3}},
  {"r.SSFS.DownSampleFator", "Screen-space fog downsample factor", "Fog", GraphicsWidget::Slider, true, 1, 4, "", {1, 2, 2, 4, std::nullopt}},
  {"r.MeshBlend.Quality", "Mesh blending quality", "Model detail", GraphicsWidget::Dropdown, true, 0, 3, "0 Low\n1 Medium\n2 High\n3 Epic", {3, 2, 2, 1, 0}, 0b00001},
  {"r.Kuro.KuroFFTDynamicQuality", "Automatic FFT quality", "Bloom", GraphicsWidget::Toggle, true, 0, 1, "", {0, 0, 0, 0, 0}},
  {"r.Kuro.KuroFFTHighQuality", "Fixed FFT downsample factor", "Bloom", GraphicsWidget::Slider, true, 1, 4, "", {1, 2, 2, 3, 4}},
  {"r.KuroDownsampleTranslucencyFullRes", "Full-resolution translucency", "Rendering", GraphicsWidget::Toggle, true, 0, 1, "", {1, 0, 0, 0, 0}},
  {"foliage.DensityScaleLOD.DrawCallOptimize", "Foliage draw-call optimization", "View distance", GraphicsWidget::Toggle, true, 0, 1, "", {1, 1, 1, 1, 1}},
  {"r.MaxAnisotropy", "Anisotropic filtering", "Texture detail", GraphicsWidget::Dropdown, true, 1, 16, "1\n2\n4\n8\n16", {16, 16, 16, 16, 4}},
  {"r.Shadow.PerObjectShadowMapResolution", "Per-object shadow map size", "Shadows", GraphicsWidget::Dropdown, true, 128, 2048, "128\n256\n512\n768\n1024\n2048", {std::nullopt, std::nullopt, std::nullopt, 512, 256}},
  {"r.Kuro.MaterialDesktopQualityShoulderRender", "Desktop shoulder material quality", "Model detail", GraphicsWidget::Input, true, 0, 4, "", {std::nullopt, std::nullopt, std::nullopt, std::nullopt, 0}},
  {"r.SSR.Quality", "Screen-space reflection quality", "Reflections", GraphicsWidget::Slider, true, 0, 4, "", {std::nullopt, std::nullopt, std::nullopt, std::nullopt, 0}},
  {"r.SSFS", "Screen-space fog scattering", "Fog", GraphicsWidget::Toggle, true, 0, 1, "", {std::nullopt, std::nullopt, std::nullopt, std::nullopt, 0}},
  {"r.Kuro.InteractionEffect.EnableBushInteractionEffect", "Bush interaction", "Foliage", GraphicsWidget::Toggle, true, 0, 1, "", {std::nullopt, std::nullopt, std::nullopt, std::nullopt, 0}},
  {"r.Kuro.InteractionEffect.EnableFoliageEffect", "Foliage interaction", "Foliage", GraphicsWidget::Toggle, true, 0, 1, "", {std::nullopt, std::nullopt, std::nullopt, std::nullopt, 0}},
  {"r.Kuro.InteractionEffect.UseCppWaterEffect", "Native water interaction", "Effects", GraphicsWidget::Toggle, true, 0, 1, "", {std::nullopt, std::nullopt, std::nullopt, std::nullopt, 0}},
  {"foliage.CullAll", "Hide all foliage", "Foliage", GraphicsWidget::Toggle, true, 0, 1, "", {std::nullopt, std::nullopt, std::nullopt, std::nullopt, 1}},
  {"r.Streaming.RenderAssetMinKuroBoostFactor","Minimum streaming boost","Texture streaming",GraphicsWidget::Slider,false,0,4,"",{}},
  {"r.Kuro.LandscapeCaptureSize","Landscape capture size","Model detail",GraphicsWidget::Slider,true,0,2,"",{}},
  {"wp.Runtime.PlannedLoadingRangeScaleExtra","Extra grid loading range","World streaming",GraphicsWidget::Slider,false,0.1,4,"",{}},
  {"kuro.BirdFlock.Enable","Bird flocks","Model detail",GraphicsWidget::Toggle,true,0,1,"",{}},
  {"r.VRS.BasePass","Base pass","Variable rate shading",GraphicsWidget::Toggle,true,0,1,"",{}},
  {"r.VRS.Decals","Decals","Variable rate shading",GraphicsWidget::Toggle,true,0,1,"",{}},
  {"r.VRS.Lights","Lights","Variable rate shading",GraphicsWidget::Toggle,true,0,1,"",{}},
  {"r.VRS.ReflectionEnvironmentSky","Sky reflections","Variable rate shading",GraphicsWidget::Toggle,true,0,1,"",{}},
  {"r.VRS.Translucency","Translucency","Variable rate shading",GraphicsWidget::Toggle,true,0,1,"",{}},
};

