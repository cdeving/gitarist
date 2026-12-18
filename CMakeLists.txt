cmake_minimum_required(VERSION 3.22)

project(gitarist
    VERSION 0.1.0
    DESCRIPTION "Publish git repositories as fully static websites"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

cmake_policy(SET CMP0135 NEW)  # FetchContent: use extraction timestamps

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(GITARIST_BUILD_TESTS "Build tests" ON)

include(FetchContent)

# ---------------------------------------------------------------- CLI11
set(CLI11_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(CLI11_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CLI11_BUILD_DOCS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(CLI11
    URL https://github.com/CLIUtils/CLI11/archive/refs/tags/v2.4.2.tar.gz)
FetchContent_MakeAvailable(CLI11)

# ---------------------------------------------------------------- toml++
set(TOMLPLUSPLUS_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(TOMLPLUSPLUS_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(TOMLPLUSPLUS_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(tomlplusplus
    URL https://github.com/marzer/tomlplusplus/archive/refs/tags/v3.4.0.tar.gz)
FetchContent_MakeAvailable(tomlplusplus)

# ---------------------------------------------------------------- Catch2
set(CATCH_BUILD_TESTING OFF CACHE BOOL "" FORCE)
FetchContent_Declare(Catch2
    URL https://github.com/catchorg/Catch2/archive/refs/tags/v3.7.0.tar.gz)
FetchContent_MakeAvailable(Catch2)

# ---------------------------------------------------------------- core lib
add_library(gitarist_core STATIC
    src/app.cpp
    src/assets.cpp
    src/assets_app.cpp
    src/config.cpp
    src/git.cpp
    src/render.cpp
    src/template.cpp)
target_include_directories(gitarist_core PUBLIC src)
target_link_libraries(gitarist_core PUBLIC CLI11::CLI11 tomlplusplus::tomlplusplus)
target_compile_definitions(gitarist_core PUBLIC GITARIST_VERSION="${PROJECT_VERSION}")
target_compile_options(gitarist_core PRIVATE -Wall -Wextra)

# ---------------------------------------------------------------- binary
add_executable(gitarist src/main.cpp)
target_link_libraries(gitarist PRIVATE gitarist_core)

# ---------------------------------------------------------------- dev tools
# Linked against the same core lib as the binary, so they can never render
# against a stale copy of the templates/assets.
add_executable(gen_golden tools/gen_golden.cpp)
target_link_libraries(gen_golden PRIVATE gitarist_core Catch2::Catch2)
target_include_directories(gen_golden PRIVATE tests)

add_executable(dump tools/dump.cpp)
target_link_libraries(dump PRIVATE gitarist_core)

# ---------------------------------------------------------------- tests
if(GITARIST_BUILD_TESTS)
    enable_testing()
    include(CTest)
    include(Catch)

    add_executable(gitarist_tests
        tests/e2e_clone_test.cpp
        tests/golden_test.cpp
        tests/lifecycle_test.cpp
        tests/smoke_test.cpp
        tests/config_test.cpp
        tests/git_test.cpp
        tests/render_test.cpp
        tests/template_test.cpp)
    target_link_libraries(gitarist_tests PRIVATE gitarist_core Catch2::Catch2WithMain)
    target_compile_definitions(gitarist_tests PRIVATE GITARIST_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    catch_discover_tests(gitarist_tests)
endif()
