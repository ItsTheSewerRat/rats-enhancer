# Endfield-specific build. Root owns dependency registration and output directories.
if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "Endfield requires Windows x64")
endif()
set(RATS_MINHOOK_DIR "${RATS_ROOT}/third_party/minhook" CACHE PATH "MinHook 1.3.4 source directory")
set(RATS_FROZEN_DIR "${RATS_ROOT}/third_party/frozen" CACHE PATH "frozen source directory")
set(RATS_GTL_DIR "${RATS_ROOT}/third_party/gtl" CACHE PATH "GTL source directory")
foreach(dependency IN ITEMS "${RATS_RESHADE_DIR}/include/reshade.hpp" "${RATS_MINHOOK_DIR}/src/hook.c" "${RATS_FROZEN_DIR}/include/frozen/map.h" "${RATS_GTL_DIR}/include/gtl/phmap.hpp")
  if(NOT EXISTS "${dependency}")
    message(FATAL_ERROR "Missing pinned Endfield source dependency: ${dependency}")
  endif()
endforeach()
enable_language(C)
if(NOT TARGET rats_endfield_minhook)
  add_library(rats_endfield_minhook STATIC
    "${RATS_MINHOOK_DIR}/src/buffer.c" "${RATS_MINHOOK_DIR}/src/hook.c"
    "${RATS_MINHOOK_DIR}/src/trampoline.c" "${RATS_MINHOOK_DIR}/src/hde/hde64.c")
  target_include_directories(rats_endfield_minhook PUBLIC "${RATS_MINHOOK_DIR}/include")
  set_property(TARGET rats_endfield_minhook PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
set(RATS_STREAMLINE_DIR "${RATS_ROOT}/third_party/streamline" CACHE PATH "Streamline headers (legacy only)")
set(endfield_source "${CMAKE_CURRENT_SOURCE_DIR}/src/games/endfield-enhancer")
set(endfield_generated "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${endfield_generated}/embed")
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(RATS_ENDFIELD_GLAD_DIR "${RATS_RESHADE_DIR}/deps/glad" CACHE PATH "Pinned glad generator source")
if(NOT EXISTS "${RATS_ENDFIELD_GLAD_DIR}/glad/files/vk.xml")
  message(FATAL_ERROR "Initialize ReShade's pinned deps/glad submodule (27bed1181560211b55e39a9b132fef8c5846aae5)")
endif()
# Reproducible mode uses glad's pinned registry/platform files without network access.
set(glad_env "${CMAKE_CURRENT_BINARY_DIR}/glad-env")
set(glad_python "${glad_env}/Scripts/python.exe")
add_custom_command(OUTPUT "${glad_env}/ready"
  COMMAND "${Python3_EXECUTABLE}" -m venv "${glad_env}"
  COMMAND "${glad_python}" -m pip install --disable-pip-version-check -r "${CMAKE_CURRENT_SOURCE_DIR}/scripts/glad-requirements.txt"
  COMMAND "${CMAKE_COMMAND}" -E touch "${glad_env}/ready"
  DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/scripts/glad-requirements.txt" VERBATIM)
set(endfield_vulkan "${endfield_generated}/vulkan")
file(GLOB_RECURSE endfield_glad_inputs CONFIGURE_DEPENDS "${RATS_ENDFIELD_GLAD_DIR}/glad/*.py" "${RATS_ENDFIELD_GLAD_DIR}/glad/*.xml" "${RATS_ENDFIELD_GLAD_DIR}/glad/*.h" "${RATS_ENDFIELD_GLAD_DIR}/glad/*.jinja")
add_custom_command(
  OUTPUT "${endfield_vulkan}/include/glad/vulkan.h" "${endfield_vulkan}/include/vk_platform.h"
  COMMAND "${CMAKE_COMMAND}" -E env "PYTHONPATH=${RATS_ENDFIELD_GLAD_DIR}"
    "${glad_python}" -m glad --quiet --reproducible --api vulkan=1.3
    --extensions VK_KHR_swapchain,VK_KHR_win32_surface --out-path "${endfield_vulkan}" c --mx
  DEPENDS ${endfield_glad_inputs} "${glad_env}/ready"
  VERBATIM)
add_custom_target(endfield-vulkan-headers DEPENDS "${endfield_vulkan}/include/glad/vulkan.h" "${endfield_vulkan}/include/vk_platform.h")
set(endfield_shader_headers)
if(EXISTS "${endfield_source}/graphics/ssr/ssr_resolve_dx11.hpp")
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  find_program(RATS_ENDFIELD_FXC NAMES fxc REQUIRED DOC "Windows SDK FXC compiler; tested SDK 10.0.26100.0")
  foreach(hash IN ITEMS 0x18BD6E91 0xDA42CB07 0x4ED659BE)
    set(binary "${endfield_generated}/${hash}.cso")
    set(header "${endfield_generated}/embed/${hash}.h")
    add_custom_command(OUTPUT "${header}"
      COMMAND "${RATS_ENDFIELD_FXC}" /nologo /O3 /T cs_5_0 /E main /Fo "${binary}" "${endfield_source}/graphics/ssr/${hash}.cs_5_0.hlsl"
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/embed_shader.py" "${binary}" "${header}" "__${hash}"
      DEPENDS "${endfield_source}/graphics/ssr/${hash}.cs_5_0.hlsl" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/embed_shader.py"
      VERBATIM)
    list(APPEND endfield_shader_headers "${header}")
  endforeach()
endif()
add_library(endfield-legacy MODULE "${endfield_source}/addon.cpp" "${endfield_source}/version.rc" ${endfield_shader_headers})
add_dependencies(endfield-legacy endfield-vulkan-headers)
target_compile_features(endfield-legacy PRIVATE cxx_std_20)
target_compile_definitions(endfield-legacy PRIVATE NOMINMAX WIN32=1 ENDFIELD_SHADER_UTILS_V2=1)
target_compile_options(endfield-legacy PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/bigobj> $<$<COMPILE_LANGUAGE:CXX>:/EHsc>)
target_include_directories(endfield-legacy PRIVATE "${endfield_generated}" "${RATS_RESHADE_DIR}"
  "${RATS_FROZEN_DIR}/include" "${RATS_GTL_DIR}/include"
  "${RATS_STREAMLINE_DIR}/include"
  "${endfield_vulkan}/include")
target_link_libraries(endfield-legacy PRIVATE rats_endfield_minhook user32 shell32 advapi32 crypt32)
set_target_properties(endfield-legacy PROPERTIES PREFIX "" OUTPUT_NAME "renodx-endfield-enhancer" SUFFIX ".addon64"
  MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(RATS_ENDFIELD_LEGACY_LOADER "Build retired Vulkan loader forwarder" OFF)
if(RATS_ENDFIELD_LEGACY_LOADER)
  add_library(endfield-legacy-vulkan-loader SHARED "${endfield_source}/platform/vulkan/vulkan_loader_forwarder.cpp")
  target_compile_features(endfield-legacy-vulkan-loader PRIVATE cxx_std_20)
  target_compile_definitions(endfield-legacy-vulkan-loader PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
  add_dependencies(endfield-legacy-vulkan-loader endfield-vulkan-headers)
  target_include_directories(endfield-legacy-vulkan-loader PRIVATE "${endfield_vulkan}/include")
  set_target_properties(endfield-legacy-vulkan-loader PROPERTIES PREFIX "" OUTPUT_NAME "vulkan-1" SUFFIX ".dll")
endif()

option(RATS_ENDFIELD_BUILD_TESTS "Build Endfield legacy regression tests" OFF)
if(RATS_ENDFIELD_BUILD_TESTS)
  foreach(fixture IN ITEMS camera/lens_trigger_result_test world/shared_facility_attack_policy)
    get_filename_component(name "${fixture}" NAME)
    add_executable(endfield-test-${name} "${endfield_source}/tests/${fixture}.cpp")
    target_compile_features(endfield-test-${name} PRIVATE cxx_std_20)
    target_compile_options(endfield-test-${name} PRIVATE /UNDEBUG)
    add_test(NAME endfield-${name} COMMAND endfield-test-${name})
  endforeach()
endif()
