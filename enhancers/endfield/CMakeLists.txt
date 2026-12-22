# Endfield-specific build. Root owns dependency registration and output directories.
if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "Endfield requires Windows x64")
endif()
set(RATS_GTL_DIR "${RATS_ROOT}/external/gtl" CACHE PATH "GTL source directory")
foreach(dependency IN ITEMS "${RATS_RESHADE_DIR}/include/reshade.hpp" "${RATS_GTL_DIR}/include/gtl/phmap.hpp")
  if(NOT EXISTS "${dependency}")
    message(FATAL_ERROR "Missing pinned Endfield source dependency: ${dependency}")
  endif()
endforeach()
set(RATS_STREAMLINE_DIR "${RATS_ROOT}/external/streamline" CACHE PATH "Streamline headers (legacy only)")
set(endfield_source "${CMAKE_CURRENT_SOURCE_DIR}/src/games/endfield-enhancer")
set(endfield_generated "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${endfield_generated}/embed")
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
rats_add_enhancer(endfield "${endfield_source}/addon.cpp" ${endfield_shader_headers})
target_compile_features(endfield PRIVATE cxx_std_20)
target_compile_definitions(endfield PRIVATE NOMINMAX WIN32=1 ENDFIELD_SHADER_UTILS_V2=1)
target_compile_options(endfield PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/bigobj> $<$<COMPILE_LANGUAGE:CXX>:/EHsc>)
target_include_directories(endfield PRIVATE "${endfield_generated}" "${RATS_RESHADE_DIR}"
  "${RATS_ROOT}/external"
  "${RATS_ROOT}/external/renodx/external/frozen/include"
  "${RATS_GTL_DIR}/include"
)
target_link_libraries(endfield PRIVATE rats_minhook user32 shell32 advapi32 crypt32)

if(BUILD_TESTING)
  enable_testing()
  foreach(test IN ITEMS render_quality keybind_input ssr_depth fps_unlock)
    add_executable(endfield-test-${test} "${endfield_source}/tests/${test}_test.cpp")
    target_compile_features(endfield-test-${test} PRIVATE cxx_std_20)
    target_compile_options(endfield-test-${test} PRIVATE /UNDEBUG /EHsc)
    set_property(TARGET endfield-test-${test} PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_test(NAME endfield-${test} COMMAND endfield-test-${test})
  endforeach()
endif()
