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
