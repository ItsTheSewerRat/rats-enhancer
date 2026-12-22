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
rats_add_enhancer(wuwa addon.cpp cvars/alteria.cpp "${generated}/camera_bridge.hpp" "${generated}/zh_cn_table.hpp")
target_compile_features(wuwa PRIVATE cxx_std_20)
target_compile_definitions(wuwa PRIVATE NOMINMAX WIN32)
target_compile_options(wuwa PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/bigobj> $<$<COMPILE_LANGUAGE:CXX>:/utf-8>)
target_include_directories(wuwa PRIVATE "${CMAKE_CURRENT_BINARY_DIR}" "${RATS_RESHADE_DIR}"
  "${RATS_ROOT}/external/streamline/include" "${RATS_MINHOOK_DIR}/src/hde")
target_link_libraries(wuwa PRIVATE rats_minhook windowscodecs ole32 shell32 advapi32 winhttp bcrypt)

if(BUILD_TESTING)
  add_executable(wuwa-artwork-test tests/artwork_test.cpp)
  add_executable(wuwa-alteria-test tests/alteria_test.cpp cvars/alteria.cpp)
  add_executable(wuwa-browser-test tests/browser_test.cpp)
  foreach(feature artwork alteria browser)
    target_compile_features(wuwa-${feature}-test PRIVATE cxx_std_20)
    target_compile_options(wuwa-${feature}-test PRIVATE /UNDEBUG /W4 /WX /utf-8)
    target_compile_definitions(wuwa-${feature}-test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_include_directories(wuwa-${feature}-test PRIVATE "${RATS_ROOT}/shared/include")
    add_test(NAME wuwa-${feature} COMMAND wuwa-${feature}-test)
  endforeach()
  target_link_libraries(wuwa-alteria-test PRIVATE winhttp shell32 ole32)
  target_link_libraries(wuwa-artwork-test PRIVATE windowscodecs ole32 advapi32 winhttp bcrypt)
  target_include_directories(wuwa-artwork-test SYSTEM PRIVATE "${RATS_RESHADE_DIR}/include" "${RATS_RESHADE_DIR}/deps/imgui")
endif()
