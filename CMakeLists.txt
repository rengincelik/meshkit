cmake_minimum_required(VERSION 3.24)
project(meshkit LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(EMSCRIPTEN)
  include(cmake/Emscripten.cmake)
endif()

include(cmake/Dependencies.cmake)

# --- report: mesh'ten bagimsiz (solver da sadece bunu baglayabilir) ---
add_library(meshkit_report INTERFACE)
target_include_directories(meshkit_report INTERFACE report/include)
target_link_libraries(meshkit_report INTERFACE tl::expected)

# --- core ---
add_library(meshkit_core STATIC
  core/src/version.cpp
  core/src/io_util.cpp
  core/src/stl_importer.cpp
  core/src/obj_importer.cpp
  core/src/importer.cpp
  core/src/topology.cpp
  core/src/statistics.cpp
  core/src/classify.cpp
  core/src/validation.cpp
  core/src/slice.cpp)
target_include_directories(meshkit_core PUBLIC core/include)
target_link_libraries(meshkit_core PUBLIC meshkit_report)
if(MSVC)
  target_compile_options(meshkit_core PRIVATE /W4 /permissive-)
else()
  target_compile_options(meshkit_core PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
endif()

# --- cli ---
add_library(meshkit_cli STATIC cli/src/cli.cpp)
target_include_directories(meshkit_cli PUBLIC cli/include)
target_link_libraries(meshkit_cli PUBLIC meshkit_core)
if(MSVC)
  target_compile_options(meshkit_cli PRIVATE /W4 /permissive-)
else()
  target_compile_options(meshkit_cli PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
endif()

add_executable(meshcheck cli/main.cpp)
target_link_libraries(meshcheck PRIVATE meshkit_cli)

# --- benchmark araci ---
add_executable(meshbench tools/meshbench.cpp)
target_link_libraries(meshbench PRIVATE meshkit_core)
if(MSVC)
  target_compile_options(meshbench PRIVATE /W4 /permissive-)
else()
  target_compile_options(meshbench PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
endif()

# --- web goruntuleyici (istege bagli) ---
option(MESHKIT_BUILD_VIEWER "Build the optional web viewer" OFF)
if(MESHKIT_BUILD_VIEWER)
  add_subdirectory(viewer)
endif()

# --- tests ---
enable_testing()
add_subdirectory(tests)

# meshbench'in cokmedigini ve ayni sonucu verdigini kontrol eden duman testi
add_test(NAME meshbench_smoke
  COMMAND meshbench ${PROJECT_SOURCE_DIR}/data/cube_binary.stl --runs 3)
set_tests_properties(meshbench_smoke PROPERTIES
  PASS_REGULAR_EXPRESSION "triangles: +12.*volume: +1\\.000000")
