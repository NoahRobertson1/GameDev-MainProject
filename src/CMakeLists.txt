# Everything except main() lives in game_core so the tests can link against it.
add_library(game_core STATIC
    ../data/AssetManifest.h
    ../data/InteractionTuning.h
    ../data/PlayerTuning.h
    ../data/RenderTuning.h
    ../data/TestSceneData.h
    core/Application.cpp
    core/Application.h
    core/AssetPaths.cpp
    core/AssetPaths.h
    core/Input.cpp
    core/Input.h
    core/Log.cpp
    core/Log.h
    debug/DebugCamera.cpp
    debug/DebugCamera.h
    debug/DebugOverlay.cpp
    debug/DebugOverlay.h
    interaction/Interaction.cpp
    interaction/Interaction.h
    player/PlayerController.cpp
    player/PlayerController.h
    render/LitShader.cpp
    render/LitShader.h
    render/Lod.cpp
    render/Lod.h
    render/ModelLibrary.cpp
    render/ModelLibrary.h
    render/Renderer.cpp
    render/Renderer.h
    render/ShadowMap.cpp
    render/ShadowMap.h
    ui/Hud.cpp
    ui/Hud.h
    ui/MainMenu.cpp
    ui/MainMenu.h
    world/CollisionWorld.cpp
    world/CollisionWorld.h
    world/ComponentStore.h
    world/Components.h
    world/Entity.h
    world/EntityFactory.cpp
    world/EntityFactory.h
    world/EntityRegistry.cpp
    world/EntityRegistry.h
    world/ModelIds.h
    world/TestScene.cpp
    world/TestScene.h
    world/World.cpp
    world/World.h
    world/WorldQuery.h
)
# src/ for code, and the project root so data headers are included as "data/...".
target_include_directories(game_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}")
target_link_libraries(game_core PUBLIC raylib)
target_compile_features(game_core PUBLIC cxx_std_20)
game_configure_target(game_core)

add_executable(game main.cpp)
target_link_libraries(game PRIVATE game_core)
game_configure_target(game)

# Run from the repository root inside Visual Studio so logs/ lands next to the sources.
set_target_properties(game PROPERTIES VS_DEBUGGER_WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
set_property(DIRECTORY "${PROJECT_SOURCE_DIR}" PROPERTY VS_STARTUP_PROJECT game)
