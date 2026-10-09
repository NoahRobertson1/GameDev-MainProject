#pragma once

#include <raylib.h>

namespace game
{
    class World;
    struct ShapeRenderable;

    // Draws the world from a camera. Reads world state only; gameplay
    // decisions never happen here.
    class Renderer
    {
    public:
        // Clears the frame and draws every entity that has both a Transform
        // and a ShapeRenderable. Call between BeginDrawing() and EndDrawing().
        void Render(const World& world, const Camera3D& camera) const;

        Color skyColor{ 136, 146, 152, 255 };

    private:
        static void DrawShape(const ShapeRenderable& renderable);
    };
}
