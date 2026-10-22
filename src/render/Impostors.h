#pragma once

#include "data/RenderTuning.h"
#include "render/LightingUniforms.h"
#include "world/Components.h"

#include <raylib.h>

#include <unordered_map>
#include <vector>

namespace game
{
    class ShadowMap;

    // Pictures of a model from several directions, taken once at load time.
    struct Impostor
    {
        RenderTexture2D albedo{};
        RenderTexture2D normals{};
        int views = 0;
        float width = 0.0f;  // Card size in metres, before scaling
        float height = 0.0f;
        float bottom = 0.0f; // Card bottom relative to the model's origin
    };

    // Bakes and draws impostors: flat, alpha-tested cards that turn to face
    // the camera and show the baked picture from the nearest direction. Far
    // cheaper than a mesh, and in the fog at a distance, hard to tell apart.
    // Owns GPU resources: create after the window opens, destroy before it closes.
    class Impostors
    {
    public:
        explicit Impostors(ImpostorSettings settings = {});
        ~Impostors();
        Impostors(const Impostors&) = delete;
        Impostors& operator=(const Impostors&) = delete;

        // Renders `model` (its most detailed level) from settings.views directions.
        bool Bake(ModelId id, const Model& model);
        bool Has(ModelId id) const { return impostors.contains(id); }
        std::size_t Count() const { return impostors.size(); }

        void SetFrame(const Lighting& lighting, Vector3 cameraPosition, const ShadowMap* shadows) const;
        // `transforms` are the copies' model matrices (position, yaw, uniform scale).
        void Draw(ModelId id, const std::vector<Matrix>& transforms);
        // Cards facing the sun, for the shadow map (call between ShadowMap Begin/End).
        void DrawShadowCasters(ModelId id, const std::vector<Matrix>& transforms, Vector3 sunDirection);

    private:
        void SetCardUniforms(Shader shader, const Impostor& impostor) const;

        ImpostorSettings settings;
        Shader captureShader{};
        Shader drawShader{};
        Shader shadowShader{};
        LightingUniforms lighting;
        Mesh card{};
        Material drawMaterial{};
        Material shadowMaterial{};
        std::unordered_map<ModelId, Impostor> impostors;
    };
}
