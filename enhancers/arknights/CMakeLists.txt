if(NOT EXISTS "${RATS_RESHADE_DIR}/include/reshade.hpp")
    message(FATAL_ERROR
        "ArknightsEnhancer requires the shared ReShade SDK at RATS_RESHADE_DIR.")
endif()

if(NOT EXISTS "${RATS_RESHADE_DIR}/deps/imgui/imgui.h")
    message(FATAL_ERROR
        "ArknightsEnhancer requires the shared ReShade SDK's ImGui submodule.")
endif()

rats_add_enhancer(arknights
    src/arknights_enhancer.cpp
    src/shortcut_settings.cpp
    src/system_page.cpp
    src/unity_input.cpp
    src/window_enhancements.cpp
)

target_compile_features(arknights PRIVATE cxx_std_17)
target_compile_definitions(arknights PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    UNICODE
    _UNICODE
    ImTextureID=ImU64
    IMGUI_USER_CONFIG="../imgui_config.hpp"
    IMGUI_DEFINE_MATH_OPERATORS
    IMGUI_DISABLE_OBSOLETE_FUNCTIONS
    IMGUI_DISABLE_FILE_FUNCTIONS
    IMGUI_DISABLE_WIN32_DEFAULT_IME_FUNCTIONS
)
target_include_directories(arknights SYSTEM PRIVATE
    "${RATS_RESHADE_DIR}/include"
    "${RATS_RESHADE_DIR}/deps/imgui"
)
target_link_libraries(arknights PRIVATE
    dwmapi
    dxgi
    gdi32
    ole32
    shell32
    version
    user32
)

if(MSVC)
    target_compile_options(arknights PRIVATE
        /W4
        /WX
        /permissive-
        /utf-8
        /guard:cf
    )
    target_link_options(arknights PRIVATE /guard:cf)
endif()
