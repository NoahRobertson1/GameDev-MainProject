#include "render/Renderer.h"

#include "core/Log.h"
#include "render/Frustum.h"
#include "world/RegionLoader.h"
#include "world/Terrain.h"
#include "world/World.h"

#include <raymath.h>
#include <rlgl.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <string>
#include <string_view>
#include <vector>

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

        Matrix SpentCaseMatrix(const SpentCase& spent)
        {
            return MatrixMultiply(QuaternionToMatrix(spent.rotation), MatrixTranslate(spent.position.x, spent.position.y, spent.position.z));
        }

        // Impostor cards only turn about the vertical: their matrix keeps the yaw but not any lean.
        Matrix ToCardMatrix(const Transform& transform)
        {
            Transform upright = transform;
            upright.rotation.x = 0.0f;
            upright.rotation.z = 0.0f;
            return ToMatrix(upright);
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

    Renderer::Renderer()
        : models(modelShader.Get()), characterModels(characterShader.Get())
    {
        if (!modelShader.IsValid())
        {
            Log::Error("Lit shader unavailable; models will not be drawn");
        }
        if (!characterShader.IsValid())
        {
            Log::Error("Skinned lit shader unavailable; characters will not be drawn");
        }
    }

    bool Renderer::LoadRegion(const AssetCatalogue& catalogue, const RegionDefinition& region, const Terrain& regionTerrain)
    {
        const auto start = std::chrono::steady_clock::now();
        lighting = region.lighting;
        lights = RegionLights(region, regionTerrain);
        if (glowTexture.id == 0)
        {
            Image disc = GenImageGradientRadial(128, 128, 0.0f, WHITE, BLANK);
            glowTexture = LoadTextureFromImage(disc);
            UnloadImage(disc);
            SetTextureFilter(glowTexture, TEXTURE_FILTER_BILINEAR);
            Image tongue = GenImageGradientRadial(64, 64, 0.5f, WHITE, BLANK); // Solid at its heart: a flame is not a haze
            flameTexture = LoadTextureFromImage(tongue);
            UnloadImage(tongue);
            SetTextureFilter(flameTexture, TEXTURE_FILTER_BILINEAR);
        }
        scenery.clear();
        sceneryWorld = nullptr;
        if (modelShader.IsValid())
        {
            for (const ModelDefinition& definition : catalogue.models)
            {
                const std::vector<std::string_view> files(definition.levels.begin(), definition.levels.end());
                if (!models.LoadGltf(definition.name, files, definition.switchDistances, definition.castsShadows))
                {
                    continue;
                }
                const ModelId id = ModelIdFromName(definition.name);
                if (definition.drawDistance > 0.0f)
                {
                    drawDistances[id] = definition.drawDistance;
                }
                if (definition.impostorDistance > 0.0f && impostors.Bake(id, models.Find(id)->levels.front()))
                {
                    impostorDistances[id] = definition.impostorDistance;
                }
            }
        }

        if (characterShader.IsValid())
        {
            for (const CharacterDefinition& definition : catalogue.characters)
            {
                const std::array<std::string_view, 1> files{ definition.file };
                characterModels.LoadGltf(definition.name, files, {}, definition.castsShadows);
            }
        }

        std::array<const TerrainMaterialDefinition*, 4> layers{};
        for (std::size_t i = 0; i < layers.size(); ++i)
        {
            layers[i] = FindTerrainMaterial(catalogue, region.terrain.layers[i]);
            if (layers[i] == nullptr)
            {
                Log::Error("Terrain layer {} uses unknown material '{}'", i, region.terrain.layers[i]);
                return false;
            }
        }
        const bool built = terrain.Build(regionTerrain, layers, region.wetlands, region.rivers);
        grass.SetRegion(regionTerrain, region.grass, region.wetlands, region.roads, region.rivers);

        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        Log::Info("Renderer ready: {} models, {} characters, {} impostors, terrain {} ({:.2f} s)", models.Count(),
                  characterModels.Count(), impostors.Count(), built ? "built" : "FAILED", seconds);
        return built;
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

    void Renderer::AddImpacts(const std::vector<ImpactEvent>& impacts)
    {
        for (const ImpactEvent& impact : impacts)
        {
            effects.Add(impact);
        }
    }

    void Renderer::UpdateEffects(float frameSeconds)
    {
        effects.Update(frameSeconds);
    }

    RenderStats Renderer::Render(const World& world, const Camera3D& camera, float time, const ViewModelPose* viewModel,
                                 std::span<const CharacterDraw> characters, bool viewModelInWorld)
    {
        RenderStats stats;
        const float farPlane = view.viewDistance + 50.0f;
        rlSetClipPlanes(view.nearPlane, farPlane); // A tight range keeps depth precise at a distance
        const float aspect = static_cast<float>(GetRenderWidth()) / static_cast<float>(std::max(GetRenderHeight(), 1));
        const Frustum frustum = Frustum::FromCamera(camera, aspect, view.nearPlane, farPlane);

        ChooseLights(camera.position, time);
        const bool shadows = shadowsEnabled && shadowMap.IsValid();
        CollectInstances(world, frustum, camera.position, shadows, stats);
        if (shadows)
        {
            DrawShadowPass(world, camera, characters, viewModel, stats);
        }
        stats.shadows = shadows;
        const ShadowMap* activeShadows = shadows ? &shadowMap : nullptr;

        ClearBackground(LitShader::FogClearColor(lighting));
        BeginMode3D(camera);
        if (shadows)
        {
            BindShadowMap(shadowMap.DepthTextureId());
        }

        if (terrain.IsReady())
        {
            terrain.SetFrame(lighting, camera.position, activeShadows, time);
            const TerrainRenderStats terrainStats = terrain.Draw(frustum, view.viewDistance, camera.position);
            stats.terrainChunks = terrainStats.chunksDrawn;
            stats.terrainChunkCount = terrainStats.chunkCount;
            stats.triangles += terrainStats.triangles;

            grass.SetFrame(lighting, camera.position, activeShadows);
            stats.grassTufts = grass.Draw(frustum, camera.position, stats.triangles);
        }

        if (modelShader.IsValid())
        {
            modelShader.SetFrame(lighting, camera.position, activeShadows);
            impostors.SetFrame(lighting, camera.position, activeShadows);
            DrawModels(stats);
        }
        if (characterShader.IsValid())
        {
            characterShader.SetFrame(lighting, camera.position, activeShadows);
            DrawCharacters(characters, frustum, stats);
        }
        if (modelShader.IsValid())
        {
            stats.drawCalls += DrawHeldModels(characters, frustum);
        }
        if (viewModel != nullptr && viewModelInWorld && modelShader.IsValid())
        {
            DrawHeldRifle(*viewModel);
            effects.DrawMuzzleFlash(camera, viewModel->muzzle, viewModel->flash, 0.16f);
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

        terrain.DrawWater(frustum);
        effects.Draw(camera, lighting);
        DrawLightGlows(camera, time);

        if (shadows)
        {
            UnbindShadowMap();
        }
        EndMode3D();

        if (viewModel != nullptr && !viewModelInWorld && modelShader.IsValid())
        {
            DrawViewModel(world, camera, *viewModel, characters, shadows);
            rlSetClipPlanes(view.nearPlane, farPlane);
        }
        return stats;
    }

    namespace
    {
        // How bright a light is now: steady, or wavering gently as a fire's does (never cutting out).
        float Flicker(const LightSource& light, float time)
        {
            if (light.flicker <= 0.0f)
            {
                return 1.0f;
            }
            const float phase = light.position.x * 1.7f + light.position.z * 2.3f;
            const float waver = 0.5f * std::sin(time * 5.3f + phase) + 0.3f * std::sin(time * 9.1f + phase * 1.7f) +
                                0.2f * std::sin(time * 14.7f + phase * 0.6f);
            return 1.0f + 0.22f * light.flicker * waver;
        }

        // A number in [0, 1) that is always the same for the same two.
        float Chance(int a, int b)
        {
            const float value = std::sin(static_cast<float>(a) * 127.1f + static_cast<float>(b) * 311.7f) * 43758.5453f;
            return value - std::floor(value);
        }
    }

    Renderer::~Renderer()
    {
        if (glowTexture.id != 0)
        {
            UnloadTexture(glowTexture);
            UnloadTexture(flameTexture);
        }
    }

    void Renderer::DrawFlames(const Camera3D& camera, const LightSource& light, float time, float seen)
    {
        // Tongues of flame: soft discs, taller than wide, each born at the fire's foot, rising and
        // narrowing as it goes from white-yellow through orange to a dull red, and born again. Where
        // each is in its life follows from the time alone, so nothing is kept from frame to frame.
        constexpr int Tongues = 28;
        const Rectangle whole{ 0.0f, 0.0f, static_cast<float>(flameTexture.width), static_cast<float>(flameTexture.height) };
        const float width = light.fire;
        const float height = light.fire * 2.6f;
        const int fire = static_cast<int>(light.position.x * 13.0f + light.position.z * 7.0f);
        for (int i = 0; i < Tongues; ++i)
        {
            const float life = 0.55f + 0.5f * Chance(i, fire);            // Seconds from foot to tip
            const float clock = time / life + Chance(i, fire + 1);
            const int round = static_cast<int>(std::floor(clock));
            const float age = clock - static_cast<float>(round);          // 0 born .. 1 gone
            const float angle = Chance(i, round) * 2.0f * PI;
            const float out = std::sqrt(Chance(i + 31, round)) * width * 0.42f * (1.0f - 0.65f * age); // Drawn in as it rises
            const float sway = 0.06f * width * std::sin(time * 3.0f + static_cast<float>(i));
            const float reach = 0.55f + 0.45f * Chance(i + 67, round);    // Some tongues are shorter
            const Vector3 at{ light.position.x + std::cos(angle) * out + sway, light.position.y + std::pow(age, 1.25f) * height * reach + 0.12f * width,
                              light.position.z + std::sin(angle) * out };
            const float thin = 1.0f - 0.6f * age;
            const Vector2 size{ width * 0.62f * thin, width * 1.25f * (0.6f + 0.6f * age) * thin + 0.05f };
            Color colour = age < 0.35f ? ColorLerp(Color{ 255, 236, 170, 255 }, Color{ 255, 150, 40, 255 }, age / 0.35f)
                                       : ColorLerp(Color{ 255, 150, 40, 255 }, Color{ 190, 40, 10, 255 }, (age - 0.35f) / 0.65f);
            const float fade = std::min(age / 0.12f, 1.0f) * std::pow(1.0f - age, 1.3f);
            DrawBillboardRec(camera, flameTexture, whole, at, size, ColorAlpha(colour, std::clamp(1.4f * fade * seen, 0.0f, 1.0f)));
        }
        // Sparks: a few bright points carried up and aside.
        for (int i = 0; i < 6; ++i)
        {
            const float life = 1.3f + Chance(i, fire + 5);
            const float clock = time / life + Chance(i, fire + 9);
            const int round = static_cast<int>(std::floor(clock));
            const float age = clock - static_cast<float>(round);
            const float angle = Chance(i + 11, round) * 2.0f * PI;
            const float out = width * (0.1f + 0.5f * age) * Chance(i + 17, round);
            const Vector3 at{ light.position.x + std::cos(angle) * out + 0.1f * width * std::sin(time * 2.0f + static_cast<float>(i) * 2.1f),
                              light.position.y + height * (0.3f + 1.2f * age), light.position.z + std::sin(angle) * out };
            const float side = 0.035f + 0.02f * Chance(i, round);
            DrawBillboard(camera, flameTexture, at, side, ColorAlpha(Color{ 255, 190, 90, 255 }, std::clamp((1.0f - age) * seen, 0.0f, 1.0f)));
        }
    }

    void Renderer::ChooseLights(Vector3 cameraPosition, float time)
    {
        // The nearest (by how far their light is from the camera), no more than the shaders take.
        struct Near
        {
            float distance;
            const LightSource* light;
        };
        std::vector<Near> near;
        for (const LightSource& light : lights)
        {
            const float distance = Vector3Distance(light.position, cameraPosition) - light.range;
            if (distance < 140.0f)
            {
                near.push_back({ distance, &light });
            }
        }
        const std::size_t count = std::min<std::size_t>(near.size(), MaxLocalLights);
        std::partial_sort(near.begin(), near.begin() + static_cast<std::ptrdiff_t>(count), near.end(),
                          [](const Near& a, const Near& b) { return a.distance < b.distance; });
        lighting.localLightCount = static_cast<int>(count);
        for (std::size_t i = 0; i < count; ++i)
        {
            const LightSource& light = *near[i].light;
            LocalLight& lamp = lighting.localLights[i];
            lamp.position = light.position;
            if (light.fire > 0.0f)
            {
                lamp.position.y += light.fire * 0.6f; // From the flames, not the embers (and clear of its own drum)
            }
            lamp.range = light.range;
            lamp.colour = ToLinear(light.color, light.intensity * Flicker(light, time));
            lamp.direction = light.direction;
            lamp.cosOuter = light.spot ? std::cos(light.cone) : -2.0f;
            lamp.cosInner = light.spot ? std::cos(light.cone * 0.7f) : -1.5f;
        }
    }

    void Renderer::DrawLightGlows(const Camera3D& camera, float time)
    {
        if (lights.empty() || glowTexture.id == 0)
        {
            return;
        }
        rlDrawRenderBatchActive();
        BeginBlendMode(BLEND_ADDITIVE);
        rlDisableDepthMask(); // Hidden behind what is in front of them, hiding nothing themselves
        const Vector3 forward = Vector3Normalize(Vector3Subtract(camera.target, camera.position));
        for (const LightSource& light : lights)
        {
            if (light.glow <= 0.0f && light.fire <= 0.0f)
            {
                continue;
            }
            const Vector3 offset = Vector3Subtract(light.position, camera.position);
            const float distance = Vector3Length(offset);
            if (distance > view.viewDistance || distance < 0.3f || Vector3DotProduct(offset, forward) < 0.0f)
            {
                continue;
            }
            // Fog dims it with distance (less than it hides surfaces: a lamp shows a long way), and spreads it.
            const float haze = distance * lighting.fogDensity * 0.45f;
            const float seen = std::exp(-haze * haze);
            if (seen < 0.02f)
            {
                continue;
            }
            const float flicker = Flicker(light, time);
            if (light.fire > 0.0f)
            {
                // A fire: its flames, and a low warm glow round them.
                if (distance < 160.0f)
                {
                    DrawFlames(camera, light, time, seen);
                }
                const Vector3 heart{ light.position.x, light.position.y + light.fire * 0.5f, light.position.z };
                DrawBillboard(camera, glowTexture, heart, light.fire * (5.0f + distance * 0.06f),
                              ColorAlpha(light.color, std::clamp(0.2f * seen * flicker, 0.0f, 1.0f)));
                continue;
            }
            const float size = light.glow * (1.1f + distance * (0.012f + lighting.fogDensity * 0.9f));
            // A little towards the camera, clear of the lamp's own housing.
            const Vector3 at = Vector3Subtract(light.position, Vector3Scale(offset, std::min(0.35f / distance, 0.5f)));
            const float strength = std::clamp(light.intensity / 3.0f, 0.4f, 1.6f) * flicker;
            const Color wide = ColorAlpha(light.color, std::clamp(0.34f * seen * strength, 0.0f, 1.0f));
            const Color core = ColorAlpha(ColorLerp(light.color, WHITE, 0.3f), std::clamp(0.95f * seen * flicker, 0.0f, 1.0f));
            DrawBillboard(camera, glowTexture, at, size * 3.2f, wide);
            DrawBillboard(camera, glowTexture, at, size * 0.55f, core);
        }
        rlDrawRenderBatchActive();
        rlEnableDepthMask();
        EndBlendMode();
    }

    Renderer::ItemIcons::~ItemIcons()
    {
        for (const auto& [item, texture] : textures)
        {
            UnloadRenderTexture(texture);
        }
    }

    void Renderer::MakeItemIcons(const ItemDefinitions& items)
    {
        // Drawn twice as big as shown, and shrunk with mipmaps, for smooth edges.
        constexpr int IconPixels = 192;
        constexpr float WeaponAspect = 2.5f; // A rifle's picture is wide
        constexpr float Margin = 1.12f;      // Room round the model
        if (!modelShader.IsValid())
        {
            return;
        }
        const Vector3 up{ 0.0f, 1.0f, 0.0f };
        for (const ItemDefinition& item : items.items)
        {
            const LodModel* model = item.model.empty() ? nullptr : models.Find(ModelIdFromName(item.model));
            if (model == nullptr || itemIcons.textures.contains(item.id))
            {
                continue;
            }
            // Seen across its longest side and from above: weapons nearly
            // side on, things lying flat (a notepad) from high up, the rest
            // turned a little to show their depth.
            const bool weapon = item.kind == ItemKind::Weapon;
            const Vector3 size = Vector3Subtract(item.bounds.max, item.bounds.min);
            const Vector3 centre = Vector3Scale(Vector3Add(item.bounds.min, item.bounds.max), 0.5f);
            const bool flat = size.y < 0.35f * std::max(size.x, size.z);
            const float around = weapon ? 0.0f : 0.55f;
            const float elevation = weapon ? 0.2f : (flat ? 0.95f : 0.45f);
            const Vector3 side = Vector3RotateByAxisAngle(size.z >= size.x ? Vector3{ 1.0f, 0.0f, 0.0f } : Vector3{ 0.0f, 0.0f, 1.0f },
                                                          up, around);
            const Vector3 toEye = Vector3Add(Vector3Scale(side, std::cos(elevation)), Vector3Scale(up, std::sin(elevation)));
            const Vector3 right = Vector3Normalize(Vector3CrossProduct(Vector3Negate(toEye), up));
            const Vector3 screenUp = Vector3CrossProduct(right, Vector3Negate(toEye));

            // Framed round the corners of its bounds as seen.
            float halfWidth = 0.0f;
            float halfHeight = 0.0f;
            for (int corner = 0; corner < 8; ++corner)
            {
                const Vector3 at{ (corner & 1) != 0 ? item.bounds.max.x : item.bounds.min.x,
                                  (corner & 2) != 0 ? item.bounds.max.y : item.bounds.min.y,
                                  (corner & 4) != 0 ? item.bounds.max.z : item.bounds.min.z };
                const Vector3 offset = Vector3Subtract(at, centre);
                halfWidth = std::max(halfWidth, std::fabs(Vector3DotProduct(offset, right)));
                halfHeight = std::max(halfHeight, std::fabs(Vector3DotProduct(offset, screenUp)));
            }
            const float aspect = weapon ? WeaponAspect : 1.0f;
            const float reach = std::max(Vector3Length(size), 0.05f);
            Camera3D camera{};
            camera.target = centre;
            camera.position = Vector3Add(centre, Vector3Scale(toEye, reach * 2.0f));
            camera.up = up;
            camera.fovy = std::max(2.0f * std::max(halfHeight, halfWidth / aspect) * Margin, 0.02f);
            camera.projection = CAMERA_ORTHOGRAPHIC;

            // Daylight from over the viewer's left shoulder, and no fog.
            Lighting studio; // Not the region's: it may be dusk there
            studio.sunDirection = Vector3Normalize(Vector3Add(Vector3Add(Vector3Scale(toEye, 0.7f), Vector3Scale(up, 0.9f)),
                                                              Vector3Scale(right, -0.5f)));
            studio.fogDensity = 0.0f;
            studio.mistDensity = 0.0f;
            studio.ambientIntensity = 0.8f;

            RenderTexture2D target = LoadRenderTexture(static_cast<int>(static_cast<float>(IconPixels) * aspect), IconPixels);
            BeginTextureMode(target);
            ClearBackground(Color{ 40, 44, 40, 0 }); // Clear, but near the slots' colour where edges blend
            rlSetClipPlanes(0.01, reach * 4.0);
            BeginMode3D(camera);
            modelShader.SetFrame(studio, camera.position, nullptr);
            const Matrix transform = MatrixIdentity();
            std::vector<ModelId> drawn{ ModelIdFromName(item.model) };
            for (const std::string& part : item.parts)
            {
                drawn.push_back(ModelIdFromName(part));
            }
            for (const ModelId id : drawn)
            {
                if (const LodModel* piece = models.Find(id))
                {
                    const Model& level = piece->levels.front();
                    for (int m = 0; m < level.meshCount; ++m)
                    {
                        const Material& material = level.materials[level.meshMaterial[m]];
                        modelShader.SetMaterial(material);
                        DrawMeshInstanced(level.meshes[m], material, &transform, 1);
                    }
                }
            }
            EndMode3D();
            EndTextureMode();
            GenTextureMipmaps(&target.texture);
            SetTextureFilter(target.texture, TEXTURE_FILTER_TRILINEAR);
            itemIcons.textures.emplace(item.id, target);
        }
        Log::Info("Item pictures: {} drawn", itemIcons.textures.size());
    }

    const Texture2D* Renderer::ItemIcon(ItemID item) const
    {
        const auto found = itemIcons.textures.find(item);
        return found != itemIcons.textures.end() ? &found->second.texture : nullptr;
    }

    void Renderer::DrawHeldRifle(const ViewModelPose& pose)
    {
        std::vector<ViewModelPart> pieces{ { pose.model, pose.rifle }, { pose.boltModel, pose.bolt }, { pose.sleeveModel, pose.sleeve } };
        pieces.insert(pieces.end(), pose.parts.begin(), pose.parts.end());
        for (const auto& [id, transform] : pieces)
        {
            const LodModel* model = models.Find(id);
            if (model == nullptr)
            {
                continue;
            }
            const Model& level = model->levels.front();
            for (int m = 0; m < level.meshCount; ++m)
            {
                const Material& material = level.materials[level.meshMaterial[m]];
                modelShader.SetMaterial(material);
                DrawMeshInstanced(level.meshes[m], material, &transform, 1);
            }
        }
    }

    int Renderer::DrawHeldModels(std::span<const CharacterDraw> characters, const Frustum& frustum)
    {
        int drawCalls = 0;
        for (const CharacterDraw& draw : characters)
        {
            const LodModel* body = characterModels.Find(draw.character);
            if (draw.held.empty() || (draw.cull && body != nullptr && !frustum.ContainsSphere(draw.position, body->boundingRadius)))
            {
                continue;
            }
            for (const HeldModel& held : draw.held)
            {
                const LodModel* model = models.Find(held.model);
                if (model == nullptr)
                {
                    continue;
                }
                const Model& level = model->levels.front();
                for (int m = 0; m < level.meshCount; ++m)
                {
                    const Material& material = level.materials[level.meshMaterial[m]];
                    modelShader.SetMaterial(material);
                    DrawMeshInstanced(level.meshes[m], material, &held.transform, 1);
                    ++drawCalls;
                }
            }
        }
        return drawCalls;
    }

    void Renderer::DrawViewModel(const World& world, const Camera3D& camera, const ViewModelPose& pose,
                                 std::span<const CharacterDraw> characters, bool shadows)
    {
        // Start a fresh depth buffer (colour writes masked so the picture
        // stays) and a near plane close enough for a rifle at the eye.
        rlDrawRenderBatchActive();
        rlColorMask(false, false, false, false);
        rlClearScreenBuffers();
        rlColorMask(true, true, true, true);
        constexpr float ViewModelNear = 0.01f;
        constexpr float ViewModelFar = 4.0f;
        rlSetClipPlanes(ViewModelNear, ViewModelFar);

        Camera3D eye = camera;
        if (inspectHands)
        {
            // Development: circle round the weapon instead of looking from the player's eye.
            eye = HandInspectionCamera(camera, { pose.rifle.m12, pose.rifle.m13, pose.rifle.m14 }, handInspection);
        }
        BeginMode3D(eye);
        if (shadows)
        {
            BindShadowMap(shadowMap.DepthTextureId());
        }
        // Lit like everything else, in the same light and shadow as the player.
        DrawHeldRifle(pose);
        // The player's own arms, holding it.
        if (characterShader.IsValid())
        {
            for (const CharacterDraw& draw : characters)
            {
                if (!draw.overlayHidden.empty())
                {
                    DrawCharacter(draw, draw.overlayHidden);
                }
            }
        }
        // Spent cases right beside the rifle are drawn again with it, so the
        // rifle covers them only where it is really in front: a case leaving
        // the port is seen coming out of it, not appearing from behind it.
        // Only while still in the air: one lying on the ground would be drawn
        // over the player's feet.
        constexpr float BesideTheRifle = 0.5f;
        for (const SpentCase& spent : world.SpentCases())
        {
            const LodModel* model = models.Find(spent.model);
            if (model == nullptr || spent.rolling || spent.resting ||
                Vector3Distance(spent.position, pose.caseExit) > BesideTheRifle)
            {
                continue;
            }
            const Matrix transform = SpentCaseMatrix(spent);
            const Model& level = model->levels.front();
            for (int m = 0; m < level.meshCount; ++m)
            {
                const Material& material = level.materials[level.meshMaterial[m]];
                modelShader.SetMaterial(material);
                DrawMeshInstanced(level.meshes[m], material, &transform, 1);
            }
        }
        effects.DrawMuzzleFlash(camera, pose.muzzle, pose.flash, 0.16f);
        if (shadows)
        {
            UnbindShadowMap();
        }
        EndMode3D();
    }

    void Renderer::BuildScenery(const World& world)
    {
        constexpr float CellSize = 32.0f;
        scenery.clear();
        sceneryWorld = &world;
        std::unordered_map<std::int64_t, std::size_t> cellOf;
        world.ModelRenderables().ForEach([&](EntityID entity, const ModelRenderable& renderable) {
            const Transform* transform = world.Transforms().Get(entity);
            const LodModel* model = renderable.fixed ? models.Find(renderable.model) : nullptr;
            if (transform == nullptr || model == nullptr)
            {
                return;
            }
            const auto column = static_cast<std::int64_t>(std::floor(transform->position.x / CellSize));
            const auto row = static_cast<std::int64_t>(std::floor(transform->position.z / CellSize));
            const auto [found, added] = cellOf.try_emplace(column * 1000003 + row, scenery.size());
            if (added)
            {
                scenery.emplace_back();
            }
            SceneryInstance instance;
            instance.position = transform->position;
            instance.radius = model->boundingRadius * std::max({ transform->scale.x, transform->scale.y, transform->scale.z });
            instance.id = renderable.model;
            instance.model = model;
            instance.matrix = ToMatrix(*transform);
            instance.card = ToCardMatrix(*transform);
            scenery[found->second].instances.push_back(instance);
        });
        for (SceneryCell& cell : scenery)
        {
            Vector3 low = cell.instances.front().position;
            Vector3 high = low;
            for (const SceneryInstance& instance : cell.instances)
            {
                low = Vector3Min(low, instance.position);
                high = Vector3Max(high, instance.position);
            }
            cell.centre = Vector3Scale(Vector3Add(low, high), 0.5f);
            for (const SceneryInstance& instance : cell.instances)
            {
                cell.radius = std::max(cell.radius, Vector3Distance(cell.centre, instance.position) + instance.radius);
            }
        }
    }

    void Renderer::CollectInstances(const World& world, const Frustum& frustum, Vector3 cameraPosition, bool shadows,
                                    RenderStats& stats)
    {
        if (sceneryWorld != &world)
        {
            BuildScenery(world);
        }
        for (auto& [id, batch] : batches)
        {
            for (std::vector<Matrix>& transforms : batch.byLod)
            {
                transforms.clear();
            }
            batch.impostors.clear();
            batch.casterPositions.clear();
            batch.casterRadii.clear();
            batch.casterDistances.clear();
            batch.casterTransforms.clear();
        }

        // The shadow map covers a square around and ahead of the camera;
        // nothing further away than this can cast a shadow into it.
        const ShadowSettings& shadowSettings = shadowMap.Settings();
        const float shadowReach = shadowSettings.coverage * (0.75f + shadowSettings.forwardShift);

        // One copy of a model: into its batch if it is in view, and among the shadow casters if near enough.
        // `matrix` and `card` are only called for what is drawn.
        const auto collect = [&](ModelId id, const LodModel* model, Vector3 position, float radius, const auto& matrixOf, const auto& cardOf) {
            const float distance = Vector3Distance(position, cameraPosition);
            const auto ownLimit = drawDistances.find(id);
            const float drawDistance = ownLimit != drawDistances.end() ? std::min(ownLimit->second, view.viewDistance) : view.viewDistance;
            const bool visible = distance - radius <= drawDistance && frustum.ContainsSphere(position, radius);
            const bool caster = shadows && model->castsShadows && distance - radius <= std::min(shadowReach, drawDistance);
            if (!visible && !caster)
            {
                ++stats.culledInstances;
                return;
            }

            ModelBatch& batch = batches[id];
            batch.byLod.resize(model->levels.size());
            const Matrix matrix = matrixOf();

            if (visible)
            {
                const auto impostor = impostorDistances.find(id);
                if (impostor != impostorDistances.end() && lodMode == LodMode::Auto && distance > impostor->second)
                {
                    batch.impostors.push_back(cardOf());
                    ++stats.impostors;
                }
                else
                {
                    const int lod = std::min(SelectLod(distance, model->switchDistances, lodMode),
                                             static_cast<int>(model->levels.size()) - 1);
                    batch.byLod[static_cast<std::size_t>(lod)].push_back(matrix);
                    ++stats.instancesPerLod[static_cast<std::size_t>(std::min(lod, 2))];
                }
                ++stats.modelInstances;
            }
            else
            {
                ++stats.culledInstances;
            }

            if (caster)
            {
                batch.casterPositions.push_back(position);
                batch.casterRadii.push_back(radius);
                batch.casterDistances.push_back(distance);
                batch.casterTransforms.push_back(matrix);
            }
        };

        // What can move or go (doors, lids, things lying about): each one, every frame.
        world.ModelRenderables().ForEach([&](EntityID entity, const ModelRenderable& renderable) {
            if (renderable.fixed)
            {
                return;
            }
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
            const float scale = std::max({ transform->scale.x, transform->scale.y, transform->scale.z });
            collect(renderable.model, model, transform->position, model->boundingRadius * scale,
                    [&] { return ToMatrix(*transform); }, [&] { return ToCardMatrix(*transform); });
        });

        // The fixed scenery: only the cells within reach of the camera.
        const float reach = std::max(view.viewDistance, shadows ? shadowReach : 0.0f);
        for (const SceneryCell& cell : scenery)
        {
            const float distance = Vector3Distance(cell.centre, cameraPosition) - cell.radius;
            if (distance > reach || (!(shadows && distance <= shadowReach) && !frustum.ContainsSphere(cell.centre, cell.radius)))
            {
                stats.culledInstances += static_cast<int>(cell.instances.size());
                continue;
            }
            for (const SceneryInstance& instance : cell.instances)
            {
                collect(instance.id, instance.model, instance.position, instance.radius, [&] { return instance.matrix; },
                        [&] { return instance.card; });
            }
        }

        // Spent cases: too small to cast a shadow the shadow map could show.
        for (const SpentCase& spent : world.SpentCases())
        {
            const LodModel* model = spent.model != 0 ? models.Find(spent.model) : nullptr;
            if (model == nullptr)
            {
                if (spent.model != 0 && reportedMissing.insert(spent.model).second)
                {
                    Log::Warning("No model loaded for id {:#010x}; spent cases will not be drawn", spent.model);
                }
                continue;
            }
            const float distance = Vector3Distance(spent.position, cameraPosition);
            const auto ownLimit = drawDistances.find(spent.model);
            const float drawDistance = ownLimit != drawDistances.end() ? std::min(ownLimit->second, view.viewDistance) : view.viewDistance;
            if (distance - model->boundingRadius > drawDistance || !frustum.ContainsSphere(spent.position, model->boundingRadius))
            {
                ++stats.culledInstances;
                continue;
            }
            ModelBatch& batch = batches[spent.model];
            batch.byLod.resize(model->levels.size());
            const int lod = std::min(SelectLod(distance, model->switchDistances, lodMode), static_cast<int>(model->levels.size()) - 1);
            batch.byLod[static_cast<std::size_t>(lod)].push_back(SpentCaseMatrix(spent));
            ++stats.instancesPerLod[static_cast<std::size_t>(std::min(lod, 2))];
            ++stats.modelInstances;
        }
    }

    void Renderer::DrawShadowPass(const World& world, const Camera3D& camera, std::span<const CharacterDraw> characters,
                                  const ViewModelPose* held, RenderStats& stats)
    {
        shadowMap.Begin(camera, lighting.sunDirection);

        if (terrain.IsReady())
        {
            terrain.DrawShadowCasters(shadowMap, shadowMap.BatchDepthShader());
        }

        // Foliage cards must cast shadows from both sides.
        rlDisableBackfaceCulling();
        for (auto& [id, batch] : batches)
        {
            const LodModel* model = models.Find(id);
            if (model == nullptr || batch.casterTransforms.empty())
            {
                continue;
            }

            // Only copies that can throw a shadow into the covered area. Far
            // ones use impostor cards turned towards the sun.
            const bool hasImpostor = impostors.Has(id);
            batch.shadowMeshes.clear();
            batch.shadowCards.clear();
            for (std::size_t i = 0; i < batch.casterTransforms.size(); ++i)
            {
                if (!shadowMap.Covers(batch.casterPositions[i], batch.casterRadii[i]))
                {
                    continue;
                }
                if (hasImpostor && lodMode == LodMode::Auto && batch.casterDistances[i] > view.shadowDetailDistance)
                {
                    batch.shadowCards.push_back(batch.casterTransforms[i]);
                }
                else
                {
                    batch.shadowMeshes.push_back(batch.casterTransforms[i]);
                }
            }

            if (!batch.shadowMeshes.empty())
            {
                // Shadows are blurry anyway: always use the least detailed level.
                const std::size_t lowest = model->levels.size() - 1;
                const Model& level = model->levels[lowest];
                const int count = static_cast<int>(batch.shadowMeshes.size());
                for (int m = 0; m < level.meshCount; ++m)
                {
                    Material material = level.materials[level.meshMaterial[m]];
                    material.shader = shadowMap.InstancedDepthShader();
                    DrawMeshInstanced(level.meshes[m], material, batch.shadowMeshes.data(), count);
                    ++stats.shadowDrawCalls;
                }
                stats.shadowTriangles += static_cast<std::int64_t>(model->levelTriangles[lowest]) * count;
            }
            if (!batch.shadowCards.empty())
            {
                impostors.DrawShadowCasters(id, batch.shadowCards, lighting.sunDirection);
                ++stats.shadowDrawCalls;
                stats.shadowTriangles += static_cast<std::int64_t>(batch.shadowCards.size()) * 2;
            }
            stats.shadowCasters += static_cast<int>(batch.shadowMeshes.size() + batch.shadowCards.size());
        }
        rlEnableBackfaceCulling();

        const Shader skinnedDepth = shadowMap.SkinnedDepthShader();
        for (const CharacterDraw& draw : characters)
        {
            const LodModel* model = characterModels.Find(draw.character);
            if (model == nullptr || !model->castsShadows || !shadowMap.Covers(draw.position, model->boundingRadius))
            {
                continue;
            }
            rlEnableShader(skinnedDepth.id);
            rlSetUniformMatrices(skinnedDepth.locs[SHADER_LOC_MATRIX_BONETRANSFORMS], draw.bones.data(), static_cast<int>(draw.bones.size()));
            const Model& level = model->levels.front();
            for (int m = 0; m < level.meshCount; ++m)
            {
                Material material = level.materials[level.meshMaterial[m]];
                material.shader = skinnedDepth;
                DrawMesh(level.meshes[m], material, draw.transform);
                ++stats.shadowDrawCalls;
            }
            stats.shadowTriangles += model->levelTriangles.front();
            ++stats.shadowCasters;

            // What it carries.
            for (const HeldModel& item : draw.held)
            {
                const LodModel* carried = models.Find(item.model);
                if (carried == nullptr)
                {
                    continue;
                }
                const Model& lowest = carried->levels.back();
                for (int m = 0; m < lowest.meshCount; ++m)
                {
                    Material material = lowest.materials[lowest.meshMaterial[m]];
                    material.shader = shadowMap.InstancedDepthShader();
                    DrawMeshInstanced(lowest.meshes[m], material, &item.transform, 1);
                    ++stats.shadowDrawCalls;
                }
            }
        }

        // The rifle in the player's hands.
        if (held != nullptr)
        {
            std::vector<ViewModelPart> pieces{ { held->model, held->rifle }, { held->boltModel, held->bolt } };
            pieces.insert(pieces.end(), held->parts.begin(), held->parts.end());
            for (const auto& [id, transform] : pieces)
            {
                const LodModel* model = models.Find(id);
                if (model == nullptr)
                {
                    continue;
                }
                const Model& level = model->levels.back();
                for (int m = 0; m < level.meshCount; ++m)
                {
                    Material material = level.materials[level.meshMaterial[m]];
                    material.shader = shadowMap.InstancedDepthShader();
                    DrawMeshInstanced(level.meshes[m], material, &transform, 1);
                    ++stats.shadowDrawCalls;
                }
                ++stats.shadowCasters;
            }
        }

        BeginShaderMode(shadowMap.BatchDepthShader());
        DrawShapes(world);
        EndShaderMode();

        shadowMap.End();
    }

    void Renderer::DrawCharacters(std::span<const CharacterDraw> characters, const Frustum& frustum, RenderStats& stats)
    {
        for (const CharacterDraw& draw : characters)
        {
            const LodModel* model = characterModels.Find(draw.character);
            if (model == nullptr)
            {
                if (reportedMissing.insert(draw.character).second)
                {
                    Log::Warning("No character model loaded for id {:#010x}; it will not be drawn", draw.character);
                }
                continue;
            }
            if (draw.cull && !frustum.ContainsSphere(draw.position, model->boundingRadius))
            {
                ++stats.culledInstances;
                continue;
            }
            stats.drawCalls += DrawCharacter(draw, draw.hidden);
            stats.triangles += model->levelTriangles.front();
            ++stats.modelInstances;
        }
    }

    int Renderer::DrawCharacter(const CharacterDraw& draw, std::span<const float> hidden)
    {
        const LodModel* model = characterModels.Find(draw.character);
        if (model == nullptr)
        {
            return 0;
        }
        characterShader.SetBones(draw.bones.data(), static_cast<int>(draw.bones.size()));
        characterShader.SetHiddenBones(hidden);
        const Model& level = model->levels.front();
        for (int m = 0; m < level.meshCount; ++m)
        {
            const Material& material = level.materials[level.meshMaterial[m]];
            characterShader.SetMaterial(material);
            DrawMesh(level.meshes[m], material, draw.transform);
        }
        return level.meshCount;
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
            if (!batch.impostors.empty())
            {
                impostors.Draw(id, batch.impostors);
                ++stats.drawCalls;
                stats.triangles += static_cast<std::int64_t>(batch.impostors.size()) * 2;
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
