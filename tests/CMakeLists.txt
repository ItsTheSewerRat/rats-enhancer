set(imgui "${RATS_RESHADE_DIR}/deps/imgui")
add_executable(overlay-test overlay_test.cpp "${imgui}/imgui.cpp" "${imgui}/imgui_draw.cpp"
  "${imgui}/imgui_widgets.cpp" "${imgui}/imgui_tables.cpp")
target_compile_features(overlay-test PRIVATE cxx_std_17)
target_compile_options(overlay-test PRIVATE /UNDEBUG)
target_compile_definitions(overlay-test PRIVATE NOMINMAX _CRT_SECURE_NO_WARNINGS)
list(GET manifests 0 first_manifest)
get_filename_component(first_module "${first_manifest}" DIRECTORY)
target_include_directories(overlay-test PRIVATE "${imgui}" "${RATS_ROOT}/shared/include"
  "${CMAKE_BINARY_DIR}/${first_module}/metadata")
add_test(NAME shared-overlay COMMAND overlay-test)

add_executable(cvar-test cvar_test.cpp "${imgui}/imgui.cpp" "${imgui}/imgui_draw.cpp"
  "${imgui}/imgui_widgets.cpp" "${imgui}/imgui_tables.cpp")
target_compile_features(cvar-test PRIVATE cxx_std_20)
target_compile_options(cvar-test PRIVATE /UNDEBUG /utf-8)
target_compile_definitions(cvar-test PRIVATE NOMINMAX _CRT_SECURE_NO_WARNINGS)
target_include_directories(cvar-test PRIVATE "${imgui}" "${RATS_ROOT}/shared/include")
add_test(NAME shared-cvars COMMAND cvar-test)

add_executable(config-test config_test.cpp)
target_compile_features(config-test PRIVATE cxx_std_20)
target_compile_options(config-test PRIVATE /UNDEBUG /W4 /WX /utf-8)
target_compile_definitions(config-test PRIVATE NOMINMAX)
target_include_directories(config-test PRIVATE "${RATS_ROOT}/shared/include")
add_test(NAME shared-config COMMAND config-test)

add_executable(shortcut-test shortcut_test.cpp)
target_compile_features(shortcut-test PRIVATE cxx_std_20)
target_compile_options(shortcut-test PRIVATE /UNDEBUG /W4 /WX)
target_include_directories(shortcut-test PRIVATE "${RATS_ROOT}/shared/include")
add_test(NAME shared-shortcuts COMMAND shortcut-test)
