# Development tools: run on the developer's machine to prepare game data.
# They never ship with the game.

add_executable(region_tool region_tool/main.cpp)
target_link_libraries(region_tool PRIVATE game_core)
game_configure_target(region_tool)
set_target_properties(region_tool PROPERTIES
    VS_DEBUGGER_WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    VS_DEBUGGER_COMMAND_ARGUMENTS "regions/sample_region/region.json"
)
