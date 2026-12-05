find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_program(DOTNET_EXECUTABLE dotnet REQUIRED)
set(bridge "${CMAKE_CURRENT_SOURCE_DIR}/camera/bridge")
set(generated "${CMAKE_CURRENT_BINARY_DIR}/wuwa_generated")
file(MAKE_DIRECTORY "${generated}")
file(GLOB managed_sources CONFIGURE_DEPENDS "${bridge}/*.cs")
add_custom_command(OUTPUT "${generated}/camera_bridge.hpp"
  COMMAND "${DOTNET_EXECUTABLE}" build "${bridge}/CameraBridge.csproj" -c Release
    -o "${generated}/managed" "-p:BaseIntermediateOutputPath=${generated}/obj/"
  COMMAND "${Python3_EXECUTABLE}" "${bridge}/embed.py"
    "${generated}/managed/WuWaEnhancer.CameraBridge.dll" "${generated}/camera_bridge.hpp"
  DEPENDS ${managed_sources} "${bridge}/CameraBridge.csproj" "${bridge}/embed.py" "${bridge}/packages.lock.json" VERBATIM)
set(locale "${CMAKE_CURRENT_SOURCE_DIR}/menu/localization")
add_custom_command(OUTPUT "${generated}/zh_cn_table.hpp"
  COMMAND "${Python3_EXECUTABLE}" "${locale}/generate.py" "${generated}/zh_cn_table.hpp"
  DEPENDS "${locale}/generate.py" "${locale}/zh_CN.json" VERBATIM)
set(minhook "${RATS_RESHADE_DIR}/deps/minhook")
add_library(wuwa_minhook STATIC "${minhook}/src/buffer.c" "${minhook}/src/hook.c"
  "${minhook}/src/trampoline.c" "${minhook}/src/hde/hde64.c")
target_include_directories(wuwa_minhook SYSTEM PUBLIC "${minhook}/include")
target_compile_options(wuwa_minhook PRIVATE /FIintrin.h)
add_library(wuwa MODULE addon.cpp version.rc "${generated}/camera_bridge.hpp" "${generated}/zh_cn_table.hpp")
target_compile_features(wuwa PRIVATE cxx_std_20)
target_compile_definitions(wuwa PRIVATE NOMINMAX WIN32)
target_compile_options(wuwa PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/bigobj> $<$<COMPILE_LANGUAGE:CXX>:/utf-8>)
target_include_directories(wuwa PRIVATE "${CMAKE_CURRENT_BINARY_DIR}" "${RATS_RESHADE_DIR}"
  "${RATS_ROOT}/third_party/streamline/include" "${minhook}/src/hde")
target_link_libraries(wuwa PRIVATE wuwa_minhook)
set_target_properties(wuwa PROPERTIES PREFIX "" OUTPUT_NAME "renodx-wuwa-enhancer" SUFFIX ".addon64")
