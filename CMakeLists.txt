cmake_minimum_required(VERSION 3.25) # raylib 6.0 requires 3.25

project(GameDevMainProject
    VERSION 0.1.0
    DESCRIPTION "First-person survival horror / exploration shooter"
    LANGUAGES C CXX)

# Link the C/C++ runtime into the programs, so the game runs on a machine without the Visual C++
# redistributable installed (the release zip is just game.exe, assets/ and data/).
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(GAME_BUILD_TESTS "Build the unit tests and the windowed smoke test" ON)
option(GAME_BUILD_TOOLS "Build the development tools (region_tool)" ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(CompilerSettings)
include(Dependencies)

add_subdirectory(src)

if (GAME_BUILD_TOOLS)
    add_subdirectory(tools)
endif()

if (GAME_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
