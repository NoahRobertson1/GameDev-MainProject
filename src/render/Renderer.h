#pragma once

#include "world/RegionBuilder.h"
#include "animation/CharacterAnimation.h"
#include "data/ItemData.h"
#include "data/RegionData.h"
#include "render/GrassRenderer.h"
#include "render/ImpactEffects.h"
#include "render/Impostors.h"
#include "render/LitShader.h"
#include "render/Lod.h"
#include "render/ModelLibrary.h"
#include "render/ShadowMap.h"
#include "render/TerrainRenderer.h"
#include "render/ViewModel.h"
#include "world/Components.h"
#include "world/Events.h"

#include <raylib.h>

#include <array>
#include <cstdint>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace game
{
    class Frustum;
    class Terrain;
    class World;

    struct RenderStats
    {
        int modelInstances = 0;               // Drawn (in view and in range)
        int culledInstances = 0;              // Skipped: out of view or too far away
        std::array<int, 3> instancesPerLod{}; // Meshes at detail level 0, 1, 2+
        int impostors = 0;                    // Drawn as flat cards
        std::int64_t triangles = 0;           // Model and terrain triangles in the main pass
        int drawCalls = 0;                    // Instanced model draw calls in the main pass
        int terrainChunks = 0;
        int terrainChunkCount = 0;
        int grassTufts = 0;

        bool shadows = false;
        int shadowCasters = 0;
        std::int64_t shadowTriangles = 0;
        int shadowDrawCalls = 0;
    };

    // Draws the world from a camera. Reads world state only; gameplay
    // decisions never happen here.
    //
    // Only what the camera can see, within the view distance, is drawn
    // (frustum culling); distant copies of a model switch to lower detail
    // levels and finally to impostor cards.
    //
    // Owns GPU resources (shaders, shadow map, models, textures): create after
    // the window opens and destroy before it closes.
    class Renderer
    {
    public:
        Renderer();
        ~Renderer();

        // Loads every model in the catalogue (baking impostors where asked
        // for) and builds the region's terrain. Returns false if the terrain
        // could not be built; models that fail to load are logged and skipped.
        bool LoadRegion(const AssetCatalogue& catalogue, const RegionDefinition& region, const Terrain& terrain);

        // Renders the shadow map, clears the frame and draws the terrain,
        // models, characters, placeholder shapes, water and bullet impacts,
        // then the rifle held in first person (if `viewModel` is given) and
        // the arms holding it over everything, so they never poke into walls.
        // With `viewModelInWorld` (seen from outside, by the fly camera) the
        // rifle is drawn with the world instead. Call between BeginDrawing()
        // and EndDrawing(). `time` (seconds) animates the water.
        RenderStats Render(const World& world, const Camera3D& camera, float time, const ViewModelPose* viewModel = nullptr,
                           std::span<const CharacterDraw> characters = {}, bool viewModelInWorld = false);

        // Bullet impacts to show (dust, debris, holes), and their animation.
        void AddImpacts(const std::vector<ImpactEvent>& impacts);
        void UpdateEffects(float frameSeconds);
        const ImpactEffects& Effects() const { return effects; }

        // Lets the grass keep clear of solid things (call after loading the region).
        void SetGrassBlocker(GrassBlocker blocker) { grass.SetBlocker(std::move(blocker)); }

        // Development: look at the held weapon and the hands on it from
        // somewhere else: turned `x` degrees round it to the right and `y`
        // degrees up from the player's own view, from `z` metres away.
        void InspectHands(Vector3 fromWhere) { handInspection = fromWhere; inspectHands = true; }

        // Pictures of the items for the inventory: each item's model (and its
        // parts) on its own, lit as in daylight, against nothing. Call after
        // LoadRegion (the models must be loaded) and MeasureItems (each is
        // framed by its bounds).
        void MakeItemIcons(const ItemDefinitions& items);
        const Texture2D* ItemIcon(ItemID item) const; // nullptr: none (no model)

        void CycleLodMode();
        LodMode GetLodMode() const { return lodMode; }

        void ToggleShadows();
        bool ShadowsEnabled() const { return shadowsEnabled; }

        Lighting lighting;
        ViewSettings view;

        // The region's lamps (its locations' "light" objects).
        std::size_t LightCount() const { return lights.size(); }

    private:
        // Picks the lamps nearest the camera for the shaders (into `lighting`), flickering as they do.
        void ChooseLights(Vector3 cameraPosition, float time);
        // The glow seen round each lamp, through the fog. Inside BeginMode3D.
        void DrawLightGlows(const Camera3D& camera, float time);
        // A fire's flames and sparks (`seen`: how much of them the fog leaves).
        void DrawFlames(const Camera3D& camera, const LightSource& light, float time, float seen);
        std::vector<LightSource> lights;
        Texture2D glowTexture{}; // A soft disc
        Texture2D flameTexture{}; // A disc with a solid heart

        Vector3 handInspection{ 0.0f, 0.0f, 0.5f };
        bool inspectHands = false;
        struct ModelBatch
        {
            std::vector<std::vector<Matrix>> byLod; // Main pass: transforms per level of detail
            std::vector<Matrix> impostors;          // Main pass: drawn as cards
            // Copies near enough to throw a shadow into the shadow map's area
            std::vector<Vector3> casterPositions;
            std::vector<float> casterRadii;
            std::vector<float> casterDistances;
            std::vector<Matrix> casterTransforms;
            std::vector<Matrix> shadowMeshes;       // Scratch for the shadow pass
            std::vector<Matrix> shadowCards;
        };

        // The region's fixed scenery (ModelRenderable::fixed), sorted into
        // square cells so that only the cells near the camera are looked at.
        struct SceneryInstance
        {
            Vector3 position{};
            float radius = 0.0f;
            ModelId id = 0;
            const LodModel* model = nullptr;
            Matrix matrix{};
            Matrix card{}; // Standing upright, for when it is drawn as an impostor
        };
        struct SceneryCell
        {
            Vector3 centre{};
            float radius = 0.0f; // Of a sphere holding everything in it
            std::vector<SceneryInstance> instances;
        };
        void BuildScenery(const World& world);

        void CollectInstances(const World& world, const Frustum& frustum, Vector3 cameraPosition, bool shadows, RenderStats& stats);
        void DrawShadowPass(const World& world, const Camera3D& camera, std::span<const CharacterDraw> characters,
                            const ViewModelPose* held, RenderStats& stats);
        void DrawModels(RenderStats& stats);
        void DrawCharacters(std::span<const CharacterDraw> characters, const Frustum& frustum, RenderStats& stats);
        int DrawCharacter(const CharacterDraw& draw, std::span<const float> hidden); // Returns the draw calls
        void DrawHeldRifle(const ViewModelPose& pose);
        int DrawHeldModels(std::span<const CharacterDraw> characters, const Frustum& frustum); // What characters carry; returns the draw calls
        void DrawShapes(const World& world) const;
        void DrawViewModel(const World& world, const Camera3D& camera, const ViewModelPose& pose,
                           std::span<const CharacterDraw> characters, bool shadows);
        static void DrawShape(const ShapeRenderable& renderable);

        // The item pictures; freed with the renderer.
        struct ItemIcons
        {
            std::unordered_map<ItemID, RenderTexture2D> textures;
            ItemIcons() = default;
            ~ItemIcons();
            ItemIcons(const ItemIcons&) = delete;
            ItemIcons& operator=(const ItemIcons&) = delete;
        };

        // Declaration order matters: shaders and the shadow map must exist
        // before the model library, and are destroyed after it.
        LitShader modelShader{ LitShader::Variant::InstancedModels };
        LitShader shapeShader{ LitShader::Variant::Batch };
        LitShader characterShader{ LitShader::Variant::Skinned };
        ShadowMap shadowMap;
        Impostors impostors;
        TerrainRenderer terrain;
        GrassRenderer grass;
        ImpactEffects effects;
        ModelLibrary models;
        ModelLibrary characterModels; // Skinned: drawn with characterShader
        ItemIcons itemIcons;

        std::unordered_map<ModelId, float> impostorDistances;
        std::unordered_map<ModelId, float> drawDistances; // Only models with their own, shorter limit

        LodMode lodMode = LodMode::Auto;
        bool shadowsEnabled = true;

        // Per-frame scratch space, kept between frames to avoid reallocating.
        std::unordered_map<ModelId, ModelBatch> batches;
        std::unordered_set<ModelId> reportedMissing;

        std::vector<SceneryCell> scenery;
        const World* sceneryWorld = nullptr; // Whose scenery it is; none until first drawn
    };
}
