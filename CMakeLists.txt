cmake_minimum_required(VERSION 3.24)
project(meshkit LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(cmake/Dependencies.cmake)

# --- report: mesh'ten bagimsiz (solver da sadece bunu baglayabilir) ---
add_library(meshkit_report INTERFACE)
target_include_directories(meshkit_report INTERFACE report/include)
target_link_libraries(meshkit_report INTERFACE tl::expected)

# --- core ---
add_library(meshkit_core STATIC
  core/src/version.cpp
  core/src/stl_importer.cpp
  core/src/topology.cpp
  core/src/statistics.cpp
  core/src/validation.cpp)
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

# --- tests ---
enable_testing()
add_subdirectory(tests)
