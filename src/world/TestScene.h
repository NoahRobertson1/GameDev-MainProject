#pragma once

namespace game
{
    class World;

    // Fills the world with a forest clearing used to test assets and
    // performance: a textured forest floor, 200 Poly Haven fir trees, and
    // placeholder shapes (road, farmhouse, abandoned car, spinning markers
    // that show the simulation is updating). Placement is seeded, so the scene
    // is the same on every run.
    void BuildTestScene(World& world);

    // Height of the test scene's ground at (x, z): flat, apart from one hill.
    // Shared by collision and the rendered ground mesh.
    float TestSceneGroundHeight(float x, float z);
}
