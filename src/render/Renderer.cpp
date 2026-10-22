#include "render/Renderer.h"

#include "core/Log.h"
#include "data/AssetManifest.h"
#include "world/World.h"

#include <raymath.h>
#include <rlgl.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>

namespace game
{
    namespace
    {
        constexpr int RoundSlices = 8; // Low-poly look for cylinders, cones and spheres
        constexpr int SphereRings = 6;

        constexpr float RadiansToDegrees = 57.2957795f;

        // Translation * yaw (Y) * pitch (X) * roll (Z) * scale, matching Transform's convention.
        Matrix ToMatrix(const Transform& transform)
        {
            const Matrix scale = MatrixScale(transform.scale.x, transform.scale.y, transform.scale.z);
            const Matrix rotation = MatrixMultiply(MatrixMultiply(MatrixRotateZ(transform.rotation.z),
                                                                  MatrixRotateX(transform.rotation.x)),
                                                   MatrixRotateY(transform.rotation.y));
            const Matrix translation = MatrixTranslate(transform.position.x, transform.position.y, transform.position.z);
            return MatrixMultiply(MatrixMultiply(scale, rotation), translation);
        }

        // Keeps the shadow map bound to its own texture unit while lit geometry is drawn.
        void BindShadowMap(unsigned int textureId)
        {
            rlActiveTextureSlot(LitShader::ShadowMapTextureUnit);
            rlEnableTexture(textureId);
            rlActiveTextureSlot(0);
        }

        void UnbindShadowMap()
        {
            rlActiveTextureSlot(LitShader::ShadowMapTextureUnit);
            rlDisableTexture();
            rlActiveTextureSlot(0);
        }
    }

    Renderer::Renderer(GroundHeightFunction groundHeight)
        : models(modelShader.Get())
    {
        LoadAssets(groundHeight);
    }

    void Renderer::LoadAssets(const GroundHeightFunction& groundHeight)
    {
        if (!modelShader.IsValid())
        {
            Log::Error("Lit shader unavailable; models will not be drawn");
            return;
        }

        for (const AssetManifest::LodModelAsset& tree : AssetManifest::FirTrees)
        {
            models.LoadGltf(tree.name, tree.levelFiles, { tree.switchDistance });
        }

        const AssetManifest::GroundAsset& ground = AssetManifest::ForestGround;
        models.CreateGroundPlane(ground.name, ground.size, ground.tileSize, ground.colorTexture, ground.normalTexture,
                                 ground.roughnessTexture, ground.occlusionTexture, groundHeight);
    }

    void Renderer::CycleLodMode()
    {
        lodMode = NextLodMode(lodMode);
        Log::Info("LOD mode: {}", ToString(lodMode));
    }

    void Renderer::ToggleShadows()
    {
        shadowsEnabled = !shadowsEnabled;
        Log::Info("Shadows: {}", shadowsEnabled ? "on" : "off");
    }

    RenderStats Renderer::Render(const World& world, const Camera3D& camera)
    {
        RenderStats stats;
        CollectInstances(world, camera.position, stats);

        const bool shadows = shadowsEnabled && shadowMap.IsValid();
        if (shadows)
        {
            DrawShadowPass(world, camera, stats);
        }
        stats.shadows = shadows;
        const ShadowMap* activeShadows = shadows ? &shadowMap : nullptr;

        ClearBackground(LitShader::FogClearColor(lighting));
        BeginMode3D(camera);
        if (shadows)
        {
            BindShadowMap(shadowMap.DepthTextureId());
        }

        if (modelShader.IsValid())
        {
            modelShader.SetFrame(lighting, camera.position, activeShadows);
            DrawModels(stats);
        }

        if (shapeShader.IsValid())
        {
            shapeShader.SetFrame(lighting, camera.position, activeShadows);
            BeginShaderMode(shapeShader.Get());
            DrawShapes(world);
            EndShaderMode(); // Flushes the shapes while the shadow map is still bound
        }
        else
        {
            DrawShapes(world);
        }

        if (shadows)
        {
            UnbindShadowMap();
        }
        EndMode3D();

        return stats;
    }

    void Renderer::CollectInstances(const World& world, Vector3 cameraPosition, RenderStats& stats)
    {
        for (auto& [id, batch] : batches)
        {
            for (std::vector<Matrix>& transforms : batch.byLod)
            {
                transforms.clear();
            }
            batch.positions.clear();
            batch.scales.clear();
            batch.transforms.clear();
        }

        world.ModelRenderables().ForEach([&](EntityID entity, const ModelRenderable& renderable) {
            const Transform* transform = world.Transforms().Get(entity);
            if (transform == nullptr)
            {
                return;
            }

            const LodModel* model = models.Find(renderable.model);
            if (model == nullptr)
            {
                if (reportedMissing.insert(renderable.model).second)
                {
                    Log::Warning("No model loaded for id {:#010x}; instances will be skipped", renderable.model);
                }
                return;
            }

            const float distance = Vector3Distance(transform->position, cameraPosition);
            const int lod = std::min(SelectLod(distance, model->switchDistances, lodMode),
                                     static_cast<int>(model->levels.size()) - 1);
            const Matrix matrix = ToMatrix(*transform);

            ModelBatch& batch = batches[renderable.model];
            batch.byLod.resize(model->levels.size());
            batch.byLod[static_cast<std::size_t>(lod)].push_back(matrix);
            batch.positions.push_back(transform->position);
            batch.scales.push_back(std::max({ transform->scale.x, transform->scale.y, transform->scale.z }));
            batch.transforms.push_back(matrix);

            ++stats.modelInstances;
            ++stats.instancesPerLod[static_cast<std::size_t>(std::min(lod, 2))];
        });
    }

    void Renderer::DrawShadowPass(const World& world, const Camera3D& camera, RenderStats& stats)
    {
        shadowMap.Begin(camera, lighting.sunDirection);

        // Foliage cards must cast shadows from both sides.
        rlDisableBackfaceCulling();
        for (auto& [id, batch] : batches)
        {
            const LodModel* model = models.Find(id);
            if (model == nullptr || !model->castsShadows || batch.transforms.empty())
            {
                continue;
            }

            // Only instances that can throw a shadow into the covered area.
            batch.shadowCasters.clear();
            for (std::size_t i = 0; i < batch.transforms.size(); ++i)
            {
                if (shadowMap.Covers(batch.positions[i], model->boundingRadius * batch.scales[i]))
                {
                    batch.shadowCasters.push_back(batch.transforms[i]);
                }
            }
            if (batch.shadowCasters.empty())
            {
                continue;
            }

            // Shadows are blurry anyway: always use the least detailed level.
            const std::size_t lowest = model->levels.size() - 1;
            const Model& level = model->levels[lowest];
            const int count = static_cast<int>(batch.shadowCasters.size());
            for (int m = 0; m < level.meshCount; ++m)
            {
                Material material = level.materials[level.meshMaterial[m]];
                material.shader = shadowMap.InstancedDepthShader();
                DrawMeshInstanced(level.meshes[m], material, batch.shadowCasters.data(), count);
                ++stats.shadowDrawCalls;
            }
            stats.shadowCasters += count;
            stats.shadowTriangles += static_cast<std::int64_t>(model->levelTriangles[lowest]) * count;
        }
        rlEnableBackfaceCulling();

        BeginShaderMode(shadowMap.BatchDepthShader());
        DrawShapes(world);
        EndShaderMode();

        shadowMap.End();
    }

    void Renderer::DrawModels(RenderStats& stats)
    {
        // Foliage cards must be visible from both sides.
        rlDisableBackfaceCulling();
        for (const auto& [id, batch] : batches)
        {
            const LodModel* model = models.Find(id);
            for (std::size_t lod = 0; lod < batch.byLod.size(); ++lod)
            {
                const std::vector<Matrix>& transforms = batch.byLod[lod];
                if (transforms.empty())
                {
                    continue;
                }

                const Model& level = model->levels[lod];
                const int count = static_cast<int>(transforms.size());
                for (int m = 0; m < level.meshCount; ++m)
                {
                    const Material& material = level.materials[level.meshMaterial[m]];
                    modelShader.SetMaterial(material);
                    DrawMeshInstanced(level.meshes[m], material, transforms.data(), count);
                    ++stats.drawCalls;
                }
                stats.triangles += static_cast<std::int64_t>(model->levelTriangles[lod]) * count;
            }
        }
        rlEnableBackfaceCulling();
    }

    void Renderer::DrawShapes(const World& world) const
    {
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
    }

    void Renderer::DrawShape(const ShapeRenderable& renderable)
    {
        const Vector3 origin = renderable.offset; // Local-space centre (e.g. a door's panel beside its hinge)
        const Vector3 size = renderable.size;

        switch (renderable.shape)
        {
        case ShapeKind::Box:
            DrawCube(origin, size.x, size.y, size.z, renderable.color);
            break;

        case ShapeKind::Sphere:
            DrawSphereEx(origin, size.x * 0.5f, SphereRings, RoundSlices, renderable.color);
            break;

        case ShapeKind::Cylinder:
        case ShapeKind::Cone:
        {
            // raylib draws cylinders from their base; shift down so they are centred.
            // Note: raylib's cylinders carry no normals, so the lit shader treats them as facing up.
            const Vector3 base{ origin.x, origin.y - size.y * 0.5f, origin.z };
            const float bottomRadius = size.x * 0.5f;
            const float topRadius = renderable.shape == ShapeKind::Cone ? 0.0f : bottomRadius;
            DrawCylinder(base, topRadius, bottomRadius, size.y, RoundSlices, renderable.color);
            break;
        }
        }
    }
}
