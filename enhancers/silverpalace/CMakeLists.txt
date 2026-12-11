rats_add_enhancer(silverpalace addon.cpp)
target_compile_definitions(silverpalace PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE ImTextureID=ImU64)
target_compile_options(silverpalace PRIVATE /W4 /WX /utf-8)
target_include_directories(silverpalace SYSTEM PRIVATE
    "${RATS_RESHADE_DIR}/include"
    "${RATS_RESHADE_DIR}/deps/imgui"
)
target_link_libraries(silverpalace PRIVATE dxgi shell32)
