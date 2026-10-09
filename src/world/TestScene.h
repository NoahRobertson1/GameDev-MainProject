#pragma once

namespace game
{
    class World;

    // Fills the world with a small placeholder forest clearing: ground, a dirt
    // road, a farmhouse, an abandoned car, trees and a few spinning markers
    // that show the simulation is updating. Placement is seeded, so the scene
    // is the same on every run.
    void BuildTestScene(World& world);
}
