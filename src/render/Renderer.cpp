#include "render/Renderer.h"

#include "world/World.h"

#include <rlgl.h>

namespace game
{
    namespace
    {
        constexpr int RoundSlices = 8; // Low-poly look for cylinders, cones and spheres
        constexpr int SphereRings = 6;

        // Without lighting every face of a shape has the same colour, so a
        // darker outline is drawn to keep silhouettes and edges readable.
        constexpr float OutlineDarkening = -0.35f;

        constexpr float RadiansToDegrees = 57.2957795f;
    }

    void Renderer::Render(const World& world, const Camera3D& camera) const
    {
        ClearBackground(skyColor);

        BeginMode3D(camera);

        world.Renderables().ForEach([&](EntityID entity, const ShapeRenderable& renderable) {
            const Transform* transform = world.Transforms().Get(entity);
            if (transform == nullptr)
            {
                return;
            }

            rlPushMatrix();
            rlTranslatef(transform->position.x, transform->position.y, transform->position.z);
            rlRotatef(transform->rotation.y * RadiansToDegrees, 0.0f, 1.0f, 0.0f);
            rlRotatef(transform->rotation.x * RadiansToDegrees, 1.0f, 0.0f, 0.0f);
            rlRotatef(transform->rotation.z * RadiansToDegrees, 0.0f, 0.0f, 1.0f);
            rlScalef(transform->scale.x, transform->scale.y, transform->scale.z);
            DrawShape(renderable);
            rlPopMatrix();
        });

        EndMode3D();
    }

    void Renderer::DrawShape(const ShapeRenderable& renderable)
    {
        const Vector3 origin{ 0.0f, 0.0f, 0.0f };
        const Vector3 size = renderable.size;
        const Color fill = renderable.color;
        const Color outline = ColorBrightness(fill, OutlineDarkening);

        switch (renderable.shape)
        {
        case ShapeKind::Box:
            DrawCube(origin, size.x, size.y, size.z, fill);
            DrawCubeWires(origin, size.x, size.y, size.z, outline);
            break;

        case ShapeKind::Sphere:
            DrawSphereEx(origin, size.x * 0.5f, SphereRings, RoundSlices, fill);
            break;

        case ShapeKind::Cylinder:
        case ShapeKind::Cone:
        {
            // raylib draws cylinders from their base; shift down so they are centred.
            const Vector3 base{ 0.0f, -size.y * 0.5f, 0.0f };
            const float bottomRadius = size.x * 0.5f;
            const float topRadius = renderable.shape == ShapeKind::Cone ? 0.0f : bottomRadius;
            DrawCylinder(base, topRadius, bottomRadius, size.y, RoundSlices, fill);
            DrawCylinderWires(base, topRadius, bottomRadius, size.y, RoundSlices, outline);
            break;
        }
        }
    }
}
