# Everything except main() lives in game_core so the tests can link against it.
add_library(game_core STATIC
    ../data/AudioData.h
    ../data/CombatData.h
    ../data/InteractionTuning.h
    ../data/PlayerTuning.h
    ../data/RegionData.h
    ../data/RenderTuning.h
    ../data/TerrainGeneratorData.h
    audio/AmbientEvents.cpp
    audio/AmbientEvents.h
    audio/AudioMath.cpp
    audio/AudioMath.h
    audio/AudioSystem.cpp
    audio/AudioSystem.h
    audio/SoundBank.cpp
    audio/SoundBank.h
    combat/Ballistics.cpp
    combat/Ballistics.h
    combat/CombatLoader.cpp
    combat/CombatLoader.h
    combat/Firearms.cpp
    combat/Firearms.h
    combat/PracticeTargets.cpp
    combat/SpentCases.cpp
    combat/PracticeTargets.h
    core/Application.cpp
    core/Application.h
    core/AssetPaths.cpp
    core/AssetPaths.h
    core/Input.cpp
    core/Input.h
    core/JsonReader.h
    core/LoadMessages.h
    core/Log.cpp
    core/Log.h
    core/Png16.cpp
    core/Png16.h
    debug/DebugCamera.cpp
    debug/DebugCamera.h
    debug/DebugOverlay.cpp
    debug/DebugOverlay.h
    interaction/Interaction.cpp
    interaction/Interaction.h
    player/PlayerController.cpp
    player/PlayerController.h
    player/PlayerSounds.cpp
    player/PlayerSounds.h
    render/Frustum.cpp
    render/Frustum.h
    render/GrassRenderer.cpp
    render/GrassRenderer.h
    render/ImpactEffects.cpp
    render/ImpactEffects.h
    render/Impostors.cpp
    render/Impostors.h
    render/LightingUniforms.cpp
    render/LightingUniforms.h
    render/LitShader.cpp
    render/LitShader.h
    render/Lod.cpp
    render/Lod.h
    render/ModelLibrary.cpp
    render/ModelLibrary.h
    render/Renderer.cpp
    render/Renderer.h
    render/ShaderLoader.cpp
    render/ShaderLoader.h
    render/ShadowMap.cpp
    render/ShadowMap.h
    render/TerrainRenderer.cpp
    render/TerrainRenderer.h
    render/ViewModel.cpp
    render/ViewModel.h
    ui/Hud.cpp
    ui/Hud.h
    ui/MainMenu.cpp
    ui/MainMenu.h
    world/CollisionWorld.cpp
    world/CollisionWorld.h
    world/ComponentStore.h
    world/Components.cpp
    world/Components.h
    world/Entity.h
    world/EntityFactory.cpp
    world/EntityFactory.h
    world/EntityRegistry.cpp
    world/EntityRegistry.h
    world/HitMesh.cpp
    world/HitMesh.h
    world/Events.h
    world/RegionBuilder.cpp
    world/RegionBuilder.h
    world/RegionGeometry.cpp
    world/RegionGeometry.h
    world/RegionLoader.cpp
    world/RegionLoader.h
    world/Scatter.cpp
    world/Scatter.h
    world/Terrain.cpp
    world/Terrain.h
    world/TerrainGenerator.cpp
    world/TerrainGenerator.h
    world/World.cpp
    world/World.h
    world/WorldQuery.h
)
# src/ for code, and the project root so data headers are included as "data/...".
target_include_directories(game_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}")
target_link_libraries(game_core PUBLIC raylib PRIVATE nlohmann_json::nlohmann_json)
target_compile_features(game_core PUBLIC cxx_std_20)
game_configure_target(game_core)

add_executable(game main.cpp)
target_link_libraries(game PRIVATE game_core)
game_configure_target(game)

# Run from the repository root inside Visual Studio so logs/ lands next to the sources.
set_target_properties(game PROPERTIES VS_DEBUGGER_WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
set_property(DIRECTORY "${PROJECT_SOURCE_DIR}" PROPERTY VS_STARTUP_PROJECT game)
