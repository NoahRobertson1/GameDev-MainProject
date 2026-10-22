#include "world/RegionLoader.h"

#include <nlohmann/json.hpp>

#include <fstream>
#include <iterator>
#include <numbers>
#include <set>
#include <sstream>

namespace game
{
    namespace
    {
        using Json = nlohmann::json;

        constexpr float DegreesToRadians = std::numbers::pi_v<float> / 180.0f;

        struct Context
        {
            LoadMessages& messages;
            std::string file;

            bool Failed() const { return !messages.error.empty(); }

            void Fail(const std::string& path, std::string_view what)
            {
                if (messages.error.empty())
                {
                    messages.error = file + ": " + (path.empty() ? "" : path + ": ") + std::string(what);
                }
            }

            void Warn(const std::string& path, std::string_view what)
            {
                messages.warnings.push_back(file + ": " + path + ": " + std::string(what));
            }
        };

        std::string Join(const std::string& path, std::string_view key)
        {
            return path.empty() ? std::string(key) : path + "." + std::string(key);
        }

        std::string Index(const std::string& path, std::size_t index)
        {
            return path + "[" + std::to_string(index) + "]";
        }

        // Reads the fields of one JSON object, remembering which keys were
        // used so the rest can be reported as probable typos.
        class ObjectReader
        {
        public:
            ObjectReader(const Json& value, std::string path, Context& context)
                : value(value), path(std::move(path)), context(context)
            {
                if (!value.is_object())
                {
                    context.Fail(this->path, "expected an object");
                }
            }

            ~ObjectReader()
            {
                if (!value.is_object() || context.Failed())
                {
                    return;
                }
                for (const auto& [key, unused] : value.items())
                {
                    if (!used.contains(key))
                    {
                        context.Warn(Join(path, key), "unknown key (ignored)");
                    }
                }
            }

            ObjectReader(const ObjectReader&) = delete;
            ObjectReader& operator=(const ObjectReader&) = delete;

            const std::string& Path() const { return path; }
            Context& GetContext() const { return context; }

            const Json* Find(std::string_view key, bool required = false)
            {
                used.insert(std::string(key));
                if (!value.is_object())
                {
                    return nullptr;
                }
                const auto found = value.find(key);
                if (found == value.end())
                {
                    if (required)
                    {
                        context.Fail(Join(path, key), "missing (required)");
                    }
                    return nullptr;
                }
                return &*found;
            }

            float Number(std::string_view key, float fallback, bool required = false)
            {
                const Json* field = Find(key, required);
                if (field == nullptr)
                {
                    return fallback;
                }
                if (!field->is_number())
                {
                    context.Fail(Join(path, key), "expected a number");
                    return fallback;
                }
                return field->get<float>();
            }

            float Angle(std::string_view key, float fallbackRadians, bool required = false)
            {
                return Number(key, fallbackRadians / DegreesToRadians, required) * DegreesToRadians;
            }

            int Integer(std::string_view key, int fallback, bool required = false)
            {
                const Json* field = Find(key, required);
                if (field == nullptr)
                {
                    return fallback;
                }
                if (!field->is_number_integer())
                {
                    context.Fail(Join(path, key), "expected a whole number");
                    return fallback;
                }
                return field->get<int>();
            }

            bool Boolean(std::string_view key, bool fallback)
            {
                const Json* field = Find(key);
                if (field == nullptr)
                {
                    return fallback;
                }
                if (!field->is_boolean())
                {
                    context.Fail(Join(path, key), "expected true or false");
                    return fallback;
                }
                return field->get<bool>();
            }

            std::string String(std::string_view key, std::string fallback = {}, bool required = false)
            {
                const Json* field = Find(key, required);
                if (field == nullptr)
                {
                    return fallback;
                }
                if (!field->is_string())
                {
                    context.Fail(Join(path, key), "expected a string");
                    return fallback;
                }
                return field->get<std::string>();
            }

            template <std::size_t N>
            std::array<float, N> Numbers(std::string_view key, std::array<float, N> fallback, bool required = false)
            {
                const Json* field = Find(key, required);
                if (field == nullptr)
                {
                    return fallback;
                }
                if (!field->is_array() || field->size() != N)
                {
                    context.Fail(Join(path, key), "expected " + std::to_string(N) + " numbers");
                    return fallback;
                }
                std::array<float, N> values{};
                for (std::size_t i = 0; i < N; ++i)
                {
                    if (!(*field)[i].is_number())
                    {
                        context.Fail(Join(path, key), "expected " + std::to_string(N) + " numbers");
                        return fallback;
                    }
                    values[i] = (*field)[i].get<float>();
                }
                return values;
            }

            Vector2 Vec2(std::string_view key, Vector2 fallback, bool required = false)
            {
                const auto v = Numbers<2>(key, { fallback.x, fallback.y }, required);
                return { v[0], v[1] };
            }

            Vector3 Vec3(std::string_view key, Vector3 fallback, bool required = false)
            {
                const auto v = Numbers<3>(key, { fallback.x, fallback.y, fallback.z }, required);
                return { v[0], v[1], v[2] };
            }

            // "#rrggbb" or [r, g, b] with 0-255 values.
            Color Colour(std::string_view key, Color fallback)
            {
                const Json* field = Find(key);
                if (field == nullptr)
                {
                    return fallback;
                }
                if (field->is_string())
                {
                    const std::string text = field->get<std::string>();
                    unsigned int rgb = 0;
                    if (text.size() == 7 && text[0] == '#' && (std::istringstream(text.substr(1)) >> std::hex >> rgb))
                    {
                        return { static_cast<unsigned char>(rgb >> 16), static_cast<unsigned char>(rgb >> 8),
                                 static_cast<unsigned char>(rgb), 255 };
                    }
                }
                else if (field->is_array() && field->size() == 3)
                {
                    const auto v = Numbers<3>(key, {});
                    return { static_cast<unsigned char>(v[0]), static_cast<unsigned char>(v[1]), static_cast<unsigned char>(v[2]), 255 };
                }
                context.Fail(Join(path, key), "expected a colour such as \"#7a6c5c\" or [122, 108, 92]");
                return fallback;
            }

            // Calls `each(element, elementPath)` for every element of an array field.
            template <typename Function>
            void ForEach(std::string_view key, Function each, bool required = false)
            {
                const Json* field = Find(key, required);
                if (field == nullptr)
                {
                    return;
                }
                if (!field->is_array())
                {
                    context.Fail(Join(path, key), "expected a list");
                    return;
                }
                for (std::size_t i = 0; i < field->size() && !context.Failed(); ++i)
                {
                    each((*field)[i], Index(Join(path, key), i));
                }
            }

            std::vector<std::string> Strings(std::string_view key, bool required = false)
            {
                std::vector<std::string> strings;
                ForEach(key, [&](const Json& element, const std::string& elementPath) {
                    if (!element.is_string())
                    {
                        context.Fail(elementPath, "expected a string");
                        return;
                    }
                    strings.push_back(element.get<std::string>());
                }, required);
                return strings;
            }

            std::vector<Vector2> Points(std::string_view key, bool required = false)
            {
                std::vector<Vector2> points;
                ForEach(key, [&](const Json& element, const std::string& elementPath) {
                    if (!element.is_array() || element.size() != 2 || !element[0].is_number() || !element[1].is_number())
                    {
                        context.Fail(elementPath, "expected [x, z]");
                        return;
                    }
                    points.push_back({ element[0].get<float>(), element[1].get<float>() });
                }, required);
                return points;
            }

        private:
            const Json& value;
            std::string path;
            Context& context;
            std::set<std::string, std::less<>> used;
        };

        std::optional<Json> Parse(std::string_view text, Context& context)
        {
            // Comments (// and /* */) are allowed, so data files can explain themselves.
            Json document = Json::parse(text.begin(), text.end(), nullptr, false, true);
            if (document.is_discarded())
            {
                context.Fail("", "not valid JSON");
                return std::nullopt;
            }
            return document;
        }

        std::optional<std::string> ReadFile(const std::filesystem::path& path)
        {
            std::ifstream file(path, std::ios::binary);
            if (!file)
            {
                return std::nullopt;
            }
            return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
        }

        Collider ReadCollider(const Json& value, const std::string& path, Context& context)
        {
            ObjectReader reader(value, path, context);
            Collider collider;
            const std::string shape = reader.String("shape", {}, true);
            if (shape == "box")
            {
                collider.shape = ColliderShape::Box;
            }
            else if (shape == "cylinder")
            {
                collider.shape = ColliderShape::Cylinder;
            }
            else if (!context.Failed())
            {
                context.Fail(Join(path, "shape"), "expected \"box\" or \"cylinder\"");
            }
            collider.size = reader.Vec3("size", collider.size, true);
            collider.offset = reader.Vec3("offset", collider.offset);
            return collider;
        }

        void ReadLocationObject(const Json& value, const std::string& path, Context& context, LocationDefinition& location)
        {
            ObjectReader reader(value, path, context);
            LocationObject object;
            const std::string type = reader.String("type", {}, true);
            if (type == "box")
            {
                object.type = LocationObjectType::Box;
            }
            else if (type == "model")
            {
                object.type = LocationObjectType::Model;
            }
            else if (type == "door")
            {
                object.type = LocationObjectType::Door;
            }
            else if (type == "container")
            {
                object.type = LocationObjectType::Container;
            }
            else if (!context.Failed())
            {
                context.Fail(Join(path, "type"), "expected \"box\", \"model\", \"door\" or \"container\"");
                return;
            }

            object.position = reader.Vec3("position", object.position, true);
            const Vector3 degrees = reader.Vec3("rotation", { 0.0f, 0.0f, 0.0f });
            object.rotation = { degrees.x * DegreesToRadians, degrees.y * DegreesToRadians, degrees.z * DegreesToRadians };
            object.rotation.y = reader.Angle("yaw", object.rotation.y); // Shorthand for rotation [0, yaw, 0]
            object.size = reader.Vec3("size", object.size, object.type != LocationObjectType::Model);
            object.scale = reader.Number("scale", object.scale);
            object.color = reader.Colour("color", object.color);
            object.solid = reader.Boolean("solid", object.solid);
            object.visible = reader.Boolean("visible", object.visible);
            object.model = reader.String("model", {}, object.type == LocationObjectType::Model);
            object.openAngle = reader.Angle("openAngle", object.openAngle);
            if (reader.Find("hinge") != nullptr)
            {
                object.hinge = reader.Vec3("hinge", {});
            }
            reader.ForEach("contents", [&](const Json& element, const std::string& elementPath) {
                if (!element.is_array() || element.size() != 2 || !element[0].is_number_integer() || !element[1].is_number_integer())
                {
                    context.Fail(elementPath, "expected [item, quantity]");
                    return;
                }
                object.contents.push_back({ element[0].get<ItemID>(), element[1].get<int>() });
            });

            if (object.solid && object.type == LocationObjectType::Box && (object.rotation.x != 0.0f || object.rotation.z != 0.0f))
            {
                context.Warn(path, "tilted boxes cannot be solid (colliders only turn about the vertical); treating it as not solid");
                object.solid = false;
            }
            location.objects.push_back(std::move(object));
        }
    }

    std::optional<AssetCatalogue> ParseAssetCatalogue(std::string_view text, std::string_view fileName, LoadMessages& messages)
    {
        Context context{ messages, std::string(fileName) };
        const std::optional<Json> document = Parse(text, context);
        if (!document)
        {
            return std::nullopt;
        }

        AssetCatalogue catalogue;
        {
            ObjectReader root(*document, "", context);
            root.ForEach("terrainMaterials", [&](const Json& value, const std::string& path) {
                ObjectReader reader(value, path, context);
                TerrainMaterialDefinition material;
                material.name = reader.String("name", {}, true);
                material.color = reader.String("color", {}, true);
                material.normal = reader.String("normal", {}, true);
                material.roughness = reader.String("roughness", {}, true);
                material.occlusion = reader.String("occlusion", {}, true);
                material.tileSize = reader.Number("tileSize", material.tileSize);
                catalogue.terrainMaterials.push_back(std::move(material));
            });
            root.ForEach("models", [&](const Json& value, const std::string& path) {
                ObjectReader reader(value, path, context);
                ModelDefinition model;
                model.name = reader.String("name", {}, true);
                model.levels = reader.Strings("levels", true);
                reader.ForEach("switchDistances", [&](const Json& element, const std::string& elementPath) {
                    if (!element.is_number())
                    {
                        context.Fail(elementPath, "expected a number");
                        return;
                    }
                    model.switchDistances.push_back(element.get<float>());
                });
                model.impostorDistance = reader.Number("impostorDistance", model.impostorDistance);
                model.drawDistance = reader.Number("drawDistance", model.drawDistance);
                model.castsShadows = reader.Boolean("castsShadows", model.castsShadows);
                if (const Json* collider = reader.Find("collider"))
                {
                    model.collider = ReadCollider(*collider, Join(path, "collider"), context);
                }
                if (!context.Failed() && model.switchDistances.size() + 1 != model.levels.size())
                {
                    context.Fail(Join(path, "switchDistances"), "needs one distance fewer than there are levels");
                }
                catalogue.models.push_back(std::move(model));
            });
        }
        if (context.Failed())
        {
            return std::nullopt;
        }
        return catalogue;
    }

    std::optional<LocationDefinition> ParseLocation(std::string_view text, std::string_view fileName, LoadMessages& messages)
    {
        Context context{ messages, std::string(fileName) };
        const std::optional<Json> document = Parse(text, context);
        if (!document)
        {
            return std::nullopt;
        }

        LocationDefinition location;
        {
            ObjectReader root(*document, "", context);
            location.name = root.String("name", {}, true);
            location.flattenRadius = root.Number("flattenRadius", location.flattenRadius);
            location.flattenBlend = root.Number("flattenBlend", location.flattenBlend);
            location.clearRadius = root.Number("clearRadius", location.clearRadius);
            root.ForEach("objects", [&](const Json& value, const std::string& path) {
                ReadLocationObject(value, path, context, location);
            }, true);
        }
        if (context.Failed())
        {
            return std::nullopt;
        }
        return location;
    }

    std::optional<RegionDefinition> ParseRegion(std::string_view text, std::string_view fileName, LoadMessages& messages)
    {
        Context context{ messages, std::string(fileName) };
        const std::optional<Json> document = Parse(text, context);
        if (!document)
        {
            return std::nullopt;
        }

        RegionDefinition region;
        {
            ObjectReader root(*document, "", context);
            region.name = root.String("name", {}, true);
            root.Find("generator"); // Read by tools/region_tool only

            if (const Json* terrainValue = root.Find("terrain", true))
            {
                ObjectReader terrain(*terrainValue, "terrain", context);
                region.terrain.size = terrain.Number("size", region.terrain.size, true);
                region.terrain.heightmap = terrain.String("heightmap", {}, true);
                region.terrain.splatmap = terrain.String("splatmap");
                region.terrain.minHeight = terrain.Number("minHeight", region.terrain.minHeight, true);
                region.terrain.maxHeight = terrain.Number("maxHeight", region.terrain.maxHeight, true);
                const std::vector<std::string> layers = terrain.Strings("layers", true);
                if (!context.Failed() && layers.size() != region.terrain.layers.size())
                {
                    context.Fail("terrain.layers", "expected 4 terrain materials (unpainted, red, green, blue)");
                }
                for (std::size_t i = 0; i < layers.size() && i < region.terrain.layers.size(); ++i)
                {
                    region.terrain.layers[i] = layers[i];
                }
            }

            if (const Json* playable = root.Find("playableArea"))
            {
                ObjectReader area(*playable, "playableArea", context);
                region.playableMin = area.Vec2("min", region.playableMin, true);
                region.playableMax = area.Vec2("max", region.playableMax, true);
            }

            if (const Json* spawnValue = root.Find("spawn", true))
            {
                ObjectReader spawn(*spawnValue, "spawn", context);
                region.spawnPosition = spawn.Vec2("position", region.spawnPosition, true);
                region.spawnYaw = spawn.Angle("yaw", region.spawnYaw);
            }

            root.ForEach("locations", [&](const Json& value, const std::string& path) {
                ObjectReader reader(value, path, context);
                LocationPlacement placement;
                placement.file = reader.String("file", {}, true);
                placement.position = reader.Vec2("position", placement.position, true);
                placement.yaw = reader.Angle("yaw", placement.yaw);
                region.locations.push_back(std::move(placement));
            });

            root.ForEach("roads", [&](const Json& value, const std::string& path) {
                ObjectReader reader(value, path, context);
                RoadDefinition road;
                road.points = reader.Points("points", true);
                road.width = reader.Number("width", road.width);
                road.shoulder = reader.Number("shoulder", road.shoulder);
                if (!context.Failed() && road.points.size() < 2)
                {
                    context.Fail(Join(path, "points"), "a road needs at least 2 points");
                }
                region.roads.push_back(std::move(road));
            });

            root.ForEach("wetlands", [&](const Json& value, const std::string& path) {
                ObjectReader reader(value, path, context);
                WetlandDefinition wetland;
                wetland.centre = reader.Vec2("centre", wetland.centre, true);
                wetland.radius = reader.Number("radius", wetland.radius);
                wetland.waterLevel = reader.Number("waterLevel", wetland.waterLevel, true);
                wetland.depth = reader.Number("depth", wetland.depth);
                region.wetlands.push_back(wetland);
            });

            // One entry per terrain layer (unpainted, red, green, blue).
            std::size_t grassLayers = 0;
            root.ForEach("grass", [&](const Json& value, const std::string& path) {
                const std::size_t layer = grassLayers++;
                ObjectReader reader(value, path, context);
                GrassLayer grass;
                grass.density = reader.Number("density", grass.density, true);
                grass.mix = reader.Numbers<4>("mix", grass.mix);
                if (layer < region.grass.size())
                {
                    region.grass[layer] = grass;
                }
            });
            if (!context.Failed() && grassLayers != 0 && grassLayers != region.grass.size())
            {
                context.Fail("grass", "expected 4 entries, one per terrain layer");
            }

            if (const Json* fogValue = root.Find("fog"))
            {
                ObjectReader fog(*fogValue, "fog", context);
                Lighting& lighting = region.lighting;
                lighting.fogColor = fog.Colour("color", lighting.fogColor);
                lighting.fogDensity = fog.Number("density", lighting.fogDensity);
                lighting.fogHeightFalloff = fog.Number("heightFalloff", lighting.fogHeightFalloff);
                lighting.mistDensity = fog.Number("mistDensity", lighting.mistDensity);
                lighting.mistHeight = fog.Number("mistHeight", lighting.mistHeight);
                lighting.mistFalloff = fog.Number("mistFalloff", lighting.mistFalloff);
                lighting.mistPatchSize = fog.Number("mistPatchSize", lighting.mistPatchSize);
                lighting.mistWindSpeed = fog.Number("mistWindSpeed", lighting.mistWindSpeed);
                lighting.mistWindDirection = fog.Number("mistWindDirection", lighting.mistWindDirection);
            }

            if (const Json* scatterValue = root.Find("scatter"))
            {
                ObjectReader scatter(*scatterValue, "scatter", context);
                region.scatter.seed = static_cast<std::uint32_t>(scatter.Integer("seed", static_cast<int>(region.scatter.seed)));
                scatter.ForEach("rules", [&](const Json& value, const std::string& path) {
                    ObjectReader reader(value, path, context);
                    ScatterRule rule;
                    rule.name = reader.String("name", {}, true);
                    rule.models = reader.Strings("models", true);
                    rule.density = reader.Number("density", rule.density);
                    rule.spacing = reader.Number("spacing", rule.spacing);
                    rule.footprint = reader.Number("footprint", rule.footprint);
                    const auto weights = reader.Numbers<4>("layerWeights", rule.layerWeights);
                    rule.layerWeights = weights;
                    rule.maxSlope = reader.Number("maxSlope", rule.maxSlope);
                    const Vector2 scale = reader.Vec2("scale", { rule.minScale, rule.maxScale });
                    rule.minScale = scale.x;
                    rule.maxScale = scale.y;
                    rule.sink = reader.Number("sink", rule.sink);
                    rule.baseRadius = reader.Number("baseRadius", rule.baseRadius);
                    rule.alignToGround = reader.Boolean("alignToGround", rule.alignToGround);
                    if (!context.Failed() && rule.models.empty())
                    {
                        context.Fail(Join(path, "models"), "needs at least one model");
                    }
                    region.scatter.rules.push_back(std::move(rule));
                });
            }
        }
        if (context.Failed())
        {
            return std::nullopt;
        }
        return region;
    }

    std::optional<TerrainGeneratorDefinition> ParseTerrainGenerator(std::string_view text, std::string_view fileName,
                                                                    LoadMessages& messages)
    {
        Context context{ messages, std::string(fileName) };
        const std::optional<Json> document = Parse(text, context);
        if (!document)
        {
            return std::nullopt;
        }

        TerrainGeneratorDefinition generator;
        if (!document->is_object() || !document->contains("generator"))
        {
            return generator;
        }

        {
            ObjectReader root(document->at("generator"), "generator", context);
            generator.seed = static_cast<std::uint32_t>(root.Integer("seed", static_cast<int>(generator.seed)));
            generator.sampleSpacing = root.Number("sampleSpacing", generator.sampleSpacing);
            generator.baseHeight = root.Number("baseHeight", generator.baseHeight);
            generator.edgeHeight = root.Number("edgeHeight", generator.edgeHeight);
            generator.edgeWidth = root.Number("edgeWidth", generator.edgeWidth);

            root.ForEach("noise", [&](const Json& value, const std::string& path) {
                ObjectReader reader(value, path, context);
                TerrainNoise noise;
                noise.amplitude = reader.Number("amplitude", noise.amplitude);
                noise.wavelength = reader.Number("wavelength", noise.wavelength);
                noise.octaves = reader.Integer("octaves", noise.octaves);
                noise.persistence = reader.Number("persistence", noise.persistence);
                generator.noise.push_back(noise);
            });
            root.ForEach("hills", [&](const Json& value, const std::string& path) {
                ObjectReader reader(value, path, context);
                TerrainHill hill;
                hill.centre = reader.Vec2("centre", hill.centre, true);
                hill.height = reader.Number("height", hill.height);
                hill.radius = reader.Number("radius", hill.radius);
                generator.hills.push_back(hill);
            });
            root.ForEach("ridges", [&](const Json& value, const std::string& path) {
                ObjectReader reader(value, path, context);
                TerrainRidge ridge;
                ridge.points = reader.Points("points", true);
                ridge.height = reader.Number("height", ridge.height);
                ridge.width = reader.Number("width", ridge.width);
                ridge.roughness = reader.Number("roughness", ridge.roughness);
                generator.ridges.push_back(std::move(ridge));
            });
            if (const Json* paintingValue = root.Find("painting"))
            {
                ObjectReader reader(*paintingValue, "generator.painting", context);
                TerrainPainting& painting = generator.painting;
                painting.rockSlopeStart = reader.Number("rockSlopeStart", painting.rockSlopeStart);
                painting.rockSlopeFull = reader.Number("rockSlopeFull", painting.rockSlopeFull);
                painting.meadowWavelength = reader.Number("meadowWavelength", painting.meadowWavelength);
                painting.meadowCoverage = reader.Number("meadowCoverage", painting.meadowCoverage);
                painting.roadVergeWidth = reader.Number("roadVergeWidth", painting.roadVergeWidth);
                painting.locationGrassBlend = reader.Number("locationGrassBlend", painting.locationGrassBlend);
            }
        }
        if (context.Failed())
        {
            return std::nullopt;
        }
        return generator;
    }

    std::optional<AssetCatalogue> LoadAssetCatalogue(const std::filesystem::path& dataRoot, std::string_view file,
                                                     LoadMessages& messages)
    {
        const std::optional<std::string> text = ReadFile(dataRoot / file);
        if (!text)
        {
            messages.error = std::string(file) + ": could not open the file";
            return std::nullopt;
        }
        return ParseAssetCatalogue(*text, file, messages);
    }

    std::optional<RegionDefinition> LoadRegion(const std::filesystem::path& dataRoot, std::string_view file,
                                               LoadMessages& messages)
    {
        const std::optional<std::string> text = ReadFile(dataRoot / file);
        if (!text)
        {
            messages.error = std::string(file) + ": could not open the file";
            return std::nullopt;
        }
        std::optional<RegionDefinition> region = ParseRegion(*text, file, messages);
        if (!region)
        {
            return std::nullopt;
        }
        region->directory = std::filesystem::path(file).parent_path().generic_string();

        for (LocationPlacement& placement : region->locations)
        {
            const std::optional<std::string> locationText = ReadFile(dataRoot / placement.file);
            if (!locationText)
            {
                messages.error = std::string(file) + ": location '" + placement.file + "' could not be opened";
                return std::nullopt;
            }
            std::optional<LocationDefinition> location = ParseLocation(*locationText, placement.file, messages);
            if (!location)
            {
                return std::nullopt;
            }
            placement.location = std::move(*location);
        }
        return region;
    }

    std::optional<TerrainGeneratorDefinition> LoadTerrainGenerator(const std::filesystem::path& dataRoot, std::string_view file,
                                                                   LoadMessages& messages)
    {
        const std::optional<std::string> text = ReadFile(dataRoot / file);
        if (!text)
        {
            messages.error = std::string(file) + ": could not open the file";
            return std::nullopt;
        }
        return ParseTerrainGenerator(*text, file, messages);
    }

    const ModelDefinition* FindModel(const AssetCatalogue& catalogue, std::string_view name)
    {
        for (const ModelDefinition& model : catalogue.models)
        {
            if (model.name == name)
            {
                return &model;
            }
        }
        return nullptr;
    }

    const TerrainMaterialDefinition* FindTerrainMaterial(const AssetCatalogue& catalogue, std::string_view name)
    {
        for (const TerrainMaterialDefinition& material : catalogue.terrainMaterials)
        {
            if (material.name == name)
            {
                return &material;
            }
        }
        return nullptr;
    }
}
