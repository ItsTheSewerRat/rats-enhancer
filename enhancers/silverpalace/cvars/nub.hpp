// SPDX-License-Identifier: MIT
#pragma once

// CVar setup by Nub, with an additional DoF control.
constexpr char kNubPreset[] = R"preset(SilverPalace-CVars/3 23 0 0 0 0 23
"r.NGX.DLSS.DenoiserMode" "r.Lumen.Reflections.DownsampleFactor" "r.Lumen.TranslucencyReflections.FrontLayer.Allow" "r.Lumen.Reflections.SmoothBias" "r.Lumen.Reflections.GGXSamplingBias" "r.Lumen.Reflections.ScreenTraces" "r.Lumen.Reflections.ScreenSpaceReconstruction" "r.Lumen.Reflections.BilateralFilter" "r.Lumen.Reflections.Temporal" "r.Lumen.HardwareRayTracing.LightingMode" "r.RayTracing.LightGridLocalLights" "r.RayTracing.Geometry.SkeletalMeshes.LODBias" "r.LumenScene.SurfaceCache.AtlasSize" "r.MegaLights.DownsampleMode" "r.MegaLights.CartoonLocalLightShadow.DownsampleFactor" "r.Shadow.Virtual.ResolutionLodBiasDirectional" "r.Shadow.Virtual.ResolutionLodBiasDirectionalMoving" "SP.MouseSmoothEnable" "r.Lumen.ScreenProbeGather.DownsampleFactor" "r.Lumen.ScreenProbeGather.RadianceCache.ProbeResolution" "r.Lumen.ScreenProbeGather.Temporal.MaxFramesAccumulated" "r.Shadow.Virtual.MaxPhysicalPages" "r.DOF.Gather.MaxMipMapCount"
7 "Main Options" "Raytracing" "Lumen Reflections" "Lumen Global Illumination" "Megalights" "VSM - Virtual Shadow Maps" "DoF"
"r.NGX.DLSS.DenoiserMode" "Ray Reconstruction" "Main Options" 3 0 0 100 1 1 0 0 "1" 0 0 "" 1 0 1 0 45 2 "On" 1 "Off" 0 1 "Enables Ray Reconstruction - fixes noise at a cost. Requires additional setup to work correctly and Reflection Quality - High below." 0 ""
"r.Lumen.Reflections.SmoothBias" "Reflection Smoothness Bias" "Lumen Reflections" 3 0 0 100 0.625 1 1 0 "0.625" 0 0 "" 1 0 1 0 0 4 "Rough/Accurate" 0 "Default" 0.40625 "Glossy" 0.625 "Mirror" 1 7 "" 0 ""
"r.Lumen.Reflections.GGXSamplingBias" "GGX Sample Bias" "Lumen Reflections" 0 0 0 100 1 1 1 0 "1" 0 0 "" 1 0 1 0 0 0 8 "Like smoothness bias but cheaper. Personal preference setting if you want to leave it alone." 0 ""
"r.Lumen.Reflections.ScreenTraces" "Screen Traces" "Lumen Reflections" 0 0 0 100 0 1 1 0 "0" 0 0 "" 1 0 1 0 0 0 10 "" 0 ""
"r.Lumen.Reflections.ScreenSpaceReconstruction" "Screenspace Reconstruction Pass" "Lumen Reflections" 0 0 0 100 0 1 1 0 "0" 0 0 "" 1 0 1 0 0 0 11 "" 0 ""
"r.Lumen.Reflections.BilateralFilter" "Bilateral Filter Pass" "Lumen Reflections" 0 0 0 100 0 1 1 0 "0" 0 0 "" 1 0 1 0 0 0 12 "" 0 ""
"r.Lumen.Reflections.Temporal" "Temporal Filter Pass" "Lumen Reflections" 0 0 0 100 0 1 1 0 "0" 0 0 "" 1 0 1 0 0 0 13 "" 0 ""
"r.Lumen.Reflections.DownsampleFactor" "Reflection Quality" "Lumen Reflections" 3 0 0 100 1 1 1 0 "1" 0 0 "" 1 0 1 0 0 2 "High" 1 "Default" 2 14 "If this is below 1 (High) you will probably require all of the passes below (Screenspace, Bilateral, Temporal)." 1 ""
"r.Lumen.TranslucencyReflections.FrontLayer.Allow" "Front Layer Translucency - Expensive" "Lumen Reflections" 3 0 0 100 0 1 1 0 "0" 0 0 "" 1 0 1 0 0 2 "On" 1 "Off" 0 20 "" 0 ""
"r.LumenScene.SurfaceCache.AtlasSize" "r.LumenScene.SurfaceCache.AtlasSize" "Raytracing" 0 0 0 4096 4096 1 1 0 "4096" 0 0 "" 1 0 1 0 0 0 22 "" 0 ""
"r.Lumen.HardwareRayTracing.LightingMode" "Hit Lighting Mode - Expensive" "Raytracing" 3 0 0 100 2 1 1 0 "1" 0 0 "" 1 0 1 0 0 3 "GI + Reflections" 1 "Reflections Only" 2 "Default - Cheap" 3 23 "" 0 ""
"r.RayTracing.LightGridLocalLights" "Raytraced Local Lights" "Raytracing" 3 0 0 100 1 1 1 0 "1" 0 0 "" 1 0 1 0 0 2 "On" 1 "Off" 0 25 "" 0 ""
"r.RayTracing.Geometry.SkeletalMeshes.LODBias" "Raytraced Skeletal Meshes LOD Bias" "Raytracing" 0 0 0 100 0 1 1 0 "0" 0 0 "" 1 0 1 0 0 0 26 "" 0 ""
"r.MegaLights.DownsampleMode" "Megalight Quality" "Megalights" 3 0 0 100 0 1 1 0 "1" 0 0 "" 1 0 1 0 0 3 "High" 0 "Medium" 1 "Low *Default*" 2 28 "" 0 ""
"r.MegaLights.CartoonLocalLightShadow.DownsampleFactor" "Local Cartoon Shadow Quality" "Megalights" 3 0 0 100 1 1 1 0 "1" 0 0 "" 1 0 1 0 0 2 "Improved" 1 "Default" 2 29 "" 0 ""
"r.Shadow.Virtual.ResolutionLodBiasDirectional" "Resolution LOD Bias" "VSM - Virtual Shadow Maps" 0 0 -1 100 -1 1 1 0 "-1" 0 0 "" 1 0 1 0 0 0 30 "" 0 ""
"r.Shadow.Virtual.ResolutionLodBiasDirectionalMoving" "Resolution LOD Bias Moving" "VSM - Virtual Shadow Maps" 0 0 -1 100 -1 1 1 0 "-1" 0 0 "" 1 0 1 0 0 0 31 "" 0 ""
"SP.MouseSmoothEnable" "Mouse Smoothing" "Main Options" 3 0 0 100 0 1 1 0 "0" 0 0 "" 1 0 1 0 0 2 "Off" 0 "On *Default*" 1 33 "" 0 ""
"r.Lumen.ScreenProbeGather.DownsampleFactor" "Probe Downsample Quality" "Lumen Global Illumination" 3 0 0 100 16 1 1 0 "16" 0 0 "" 1 0 1 0 0 3 "High" 8 "Medium" 16 "Low *Default*" 32 41 "Recommend Medium at least for stability." 1 ""
"r.Shadow.Virtual.MaxPhysicalPages" "Max Physical Pages" "VSM - Virtual Shadow Maps" 0 0 0 100 4096 1 1 0 "4096" 0 0 "" 1 0 1 0 0 0 68 "" 0 ""
"r.Lumen.ScreenProbeGather.Temporal.MaxFramesAccumulated" "Temporal Max Frames Accumulated" "Lumen Global Illumination" 0 0 0 100 32 1 1 0 "32" 0 0 "" 1 0 1 0 0 0 48 "I found 32 will stabilize fine windy foliage best. Please let me know otherwise!" 1 ""
"r.Lumen.ScreenProbeGather.RadianceCache.ProbeResolution" "Probe Resolution" "Lumen Global Illumination" 3 0 0 100 16 1 1 0 "16" 0 0 "" 1 0 1 0 0 3 "High" 32 "Medium" 16 "Low *Default*" 8 57 "" 0 ""
"r.DOF.Gather.MaxMipMapCount" "Max mipmap count" "DoF" 0 1 0 100 1 1 1 0 "1" 0 0 "" 1 0 1 0 0 0 69 "" 0 "")preset";
