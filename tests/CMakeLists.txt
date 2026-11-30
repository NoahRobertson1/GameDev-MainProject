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
    DirectorTests.cpp
    ComponentStoreTests.cpp
    EntityFactoryTests.cpp
    EntityRegistryTests.cpp
    FrustumTests.cpp
    GroupTests.cpp
    HealthTests.cpp
    HitMeshTests.cpp
    InteractionTests.cpp
    ItemTests.cpp
    ItemUseTests.cpp
    LodTests.cpp
    MainMenuTests.cpp
    NavigationTests.cpp
    PerceptionTests.cpp
    PlayerControllerTests.cpp
    PlayerSoundsTests.cpp
    Png16Tests.cpp
    RegionLoaderTests.cpp
    SaveTests.cpp
    ScatterTests.cpp
    ShadowMapTests.cpp
    StalkerTests.cpp
    WeaponTests.cpp
    RiverTests.cpp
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
# Saving and loading for real: one run rests at the safe location (and must
# have saved), the next starts from that save (and must have loaded it).
set(SMOKE_SAVE "${CMAKE_BINARY_DIR}/smoke_save.json")
add_test(NAME smoke_save COMMAND game --skip-menu --peaceful --save "${SMOKE_SAVE}" --rest-at 60 --quit-after-frames 120)
add_test(NAME smoke_continue COMMAND game --continue --save "${SMOKE_SAVE}" --quit-after-frames 120)
set_tests_properties(smoke_save PROPERTIES FIXTURES_SETUP saved PASS_REGULAR_EXPRESSION "Saved to")
set_tests_properties(smoke_continue PROPERTIES FIXTURES_REQUIRED saved PASS_REGULAR_EXPRESSION "Loaded the save")
set_tests_properties(smoke_menu smoke_world smoke_save smoke_continue PROPERTIES
    LABELS window
    TIMEOUT 60
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
)
