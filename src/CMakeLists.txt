# Everything except main() lives in game_core so the tests can link against it.
add_library(game_core STATIC
    core/Application.cpp
    core/Application.h
    core/Input.cpp
    core/Input.h
    core/Log.cpp
    core/Log.h
    debug/DebugCamera.cpp
    debug/DebugCamera.h
    debug/DebugOverlay.cpp
    debug/DebugOverlay.h
    render/Renderer.cpp
    render/Renderer.h
    ui/MainMenu.cpp
    ui/MainMenu.h
    world/ComponentStore.h
    world/Components.h
    world/Entity.h
    world/EntityFactory.cpp
    world/EntityFactory.h
    world/EntityRegistry.cpp
    world/EntityRegistry.h
    world/TestScene.cpp
    world/TestScene.h
    world/World.cpp
    world/World.h
)
target_include_directories(game_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(game_core PUBLIC raylib)
target_compile_features(game_core PUBLIC cxx_std_20)
game_configure_target(game_core)

add_executable(game main.cpp)
target_link_libraries(game PRIVATE game_core)
game_configure_target(game)

# Run from the repository root inside Visual Studio so logs/ lands next to the sources.
set_target_properties(game PROPERTIES VS_DEBUGGER_WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
set_property(DIRECTORY "${PROJECT_SOURCE_DIR}" PROPERTY VS_STARTUP_PROJECT game)
