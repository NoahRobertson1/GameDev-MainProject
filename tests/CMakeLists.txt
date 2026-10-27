add_executable(game_tests
    main.cpp
    TestFramework.h
    SampleRegion.h
    AnimationTests.cpp
    AssetPathsTests.cpp
    AudioTests.cpp
    BehaviourTests.cpp
    BodyTests.cpp
    CameraFeelTests.cpp
    CollisionWorldTests.cpp
    CombatTests.cpp
    ComponentStoreTests.cpp
    EntityFactoryTests.cpp
    EntityRegistryTests.cpp
    FrustumTests.cpp
    HealthTests.cpp
    HitMeshTests.cpp
    InteractionTests.cpp
    LodTests.cpp
    NavigationTests.cpp
    PerceptionTests.cpp
    PlayerControllerTests.cpp
    PlayerSoundsTests.cpp
    Png16Tests.cpp
    RegionLoaderTests.cpp
    ScatterTests.cpp
    ShadowMapTests.cpp
    TerrainTests.cpp
    ViewModelTests.cpp
    WorldTests.cpp
)
target_link_libraries(game_tests PRIVATE game_core)
game_configure_target(game_tests)

add_test(NAME unit COMMAND game_tests)

# Smoke tests open a real window, render a few seconds of frames and exit.
# They need a display and a GPU, so they are labelled "window" and can be
# excluded with `ctest -LE window` (or the "unit" test preset).
add_test(NAME smoke_menu COMMAND game --quit-after-frames 120)
add_test(NAME smoke_world COMMAND game --skip-menu --quit-after-frames 180)
set_tests_properties(smoke_menu smoke_world PROPERTIES
    LABELS window
    TIMEOUT 60
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
)
