#pragma once

#include "world/Components.h"

#include <raylib.h>

#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace game
{
    // A model with one or more levels of detail. levels[0] is the most detailed.
    struct LodModel
    {
        std::string name;
        std::vector<Model> levels;
        std::vector<float> switchDistances; // levels.size() - 1 ascending distances
        std::vector<int> levelTriangles;     // Triangle count of each level, for stats
        float boundingRadius = 0.0f;         // Conservative radius around the model origin (unscaled)
        bool castsShadows = true;
    };

    // Loads and owns every renderable model and its textures.
    // Owns GPU resources: create after the window opens, destroy before it closes.
    class ModelLibrary
    {
    public:
        explicit ModelLibrary(Shader shader);
        ~ModelLibrary();
        ModelLibrary(const ModelLibrary&) = delete;
        ModelLibrary& operator=(const ModelLibrary&) = delete;

        // Loads one glTF file per level (paths relative to assets/). Returns
        // false and logs an error if any level fails to load.
        bool LoadGltf(std::string_view name, std::span<const std::string_view> levelFiles,
                      std::vector<float> switchDistances, bool castsShadows = true);

        const LodModel* Find(ModelId id) const;
        std::size_t Count() const { return models.size(); }

    private:
        void PrepareModel(Model& model);
        void TrackTexture(Texture2D& texture);
        // Models that use the same picture file share one texture: where a
        // material's texture comes from a file already loaded for another
        // model (or level), the new copy is freed and the first one used.
        void ShareTextures(Model& model, const std::string& gltfPath);

        Shader shader;
        std::unordered_map<ModelId, LodModel> models;
        std::unordered_set<unsigned int> ownedTextures; // raylib's UnloadModel() does not free textures
        std::unordered_map<std::string, Texture2D> texturesByFile; // The picture file each came from
        std::size_t texturesShared = 0;
    };
}
