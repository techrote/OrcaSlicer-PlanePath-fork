cmake_minimum_required(VERSION 3.15)
project(PlanePathPatternTests LANGUAGES CXX)
enable_testing()
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT DEFINED PLANEPATH_LUA_PREFIX)
    message(FATAL_ERROR "PLANEPATH_LUA_PREFIX must identify the pinned Orca Lua dependency")
endif()
find_package(PlanePathLua 5.5.1 EXACT CONFIG REQUIRED
    PATHS "${PLANEPATH_LUA_PREFIX}/lib/cmake/PlanePathLua" NO_DEFAULT_PATH)
if(NOT PlanePathLua_REVISION STREQUAL "5.5.1-pp1")
    message(FATAL_ERROR "Unexpected Lua dependency profile")
endif()
get_target_property(_kind PlanePathLua::Lua TYPE)
if(NOT _kind STREQUAL "STATIC_LIBRARY")
    message(FATAL_ERROR "PlanePath requires static pinned Lua")
endif()

get_filename_component(_root "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(_oracle "${CMAKE_CURRENT_BINARY_DIR}/native_hilbert.inc")
add_custom_command(OUTPUT "${_oracle}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/extract_native_hilbert.py"
        "${_root}/src/libslic3r/Fill/FillPlanePath.cpp" "${_oracle}"
    DEPENDS "${_root}/src/libslic3r/Fill/FillPlanePath.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/extract_native_hilbert.py"
    VERBATIM)
add_executable(planepath_pattern_tests main.cpp "${_oracle}"
    "${_root}/src/libslic3r/Script/ScriptRuntime.cpp")
target_include_directories(planepath_pattern_tests PRIVATE
    "${_root}/src/libslic3r/Script" "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(planepath_pattern_tests PRIVATE PlanePathLua::Lua)
option(PLANEPATH_SANITIZE "Instrument the production host and pattern harness" OFF)
if(PLANEPATH_SANITIZE)
    if(MSVC)
        message(FATAL_ERROR "ASan/UBSan profile requires GCC or Clang")
    endif()
    target_compile_options(planepath_pattern_tests PRIVATE
        -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(planepath_pattern_tests PRIVATE -fsanitize=address,undefined)
endif()
add_test(NAME planepath_native_hilbert_parity
    COMMAND planepath_pattern_tests --hilbert
        "${_root}/resources/planepath/patterns/hilbert/main.lua")
set_tests_properties(planepath_native_hilbert_parity PROPERTIES
    TIMEOUT 60 LABELS "ScriptPatterns;PlanePathConformance")

set_tests_properties(planepath_native_hilbert_parity PROPERTIES
    FIXTURES_SETUP NativeHilbertParity)
add_test(NAME planepath_pattern_library
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/run_patterns.py"
        "$<TARGET_FILE:planepath_pattern_tests>"
        "${_root}/resources/planepath/patterns"
        --output "${CMAKE_CURRENT_BINARY_DIR}/evidence")
set_tests_properties(planepath_pattern_library PROPERTIES
    TIMEOUT 180 LABELS "ScriptPatterns;Geometry;Security"
    FIXTURES_REQUIRED NativeHilbertParity)
