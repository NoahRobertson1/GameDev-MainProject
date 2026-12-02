#include "world/RegionLoader.h"

#include "core/JsonReader.h"

namespace game
{
    namespace
    {
        using namespace datafile;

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
            collider.material = reader.Material("material", collider.material);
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
            else if (type == "target")
            {
                object.type = LocationObjectType::Target;
            }
            else if (type == "character")
            {
                object.type = LocationObjectType::Character;
            }
            else if (type == "item")
            {
                object.type = LocationObjectType::Item;
            }
            else if (type == "rest")
            {
                object.type = LocationObjectType::Rest;
            }
            else if (type == "interior")
            {
                object.type = LocationObjectType::Interior;
            }
            else if (type == "light")
            {
                object.type = LocationObjectType::Light;
            }
            else if (!context.Failed())
            {
                context.Fail(Join(path, "type"),
                             "expected \"box\", \"model\", \"door\", \"container\", \"target\", \"character\", \"item\", \"rest\", \"interior\" or \"light\"");
                return;
            }
            object.id = reader.String("id", {});

            object.position = reader.Vec3("position", object.position, true);
            const Vector3 degrees = reader.Vec3("rotation", { 0.0f, 0.0f, 0.0f });
            object.rotation = { degrees.x * DegreesToRadians, degrees.y * DegreesToRadians, degrees.z * DegreesToRadians };
            object.rotation.y = reader.Angle("yaw", object.rotation.y); // Shorthand for rotation [0, yaw, 0]
            const bool needsSize = object.type != LocationObjectType::Model && object.type != LocationObjectType::Target &&
                                   object.type != LocationObjectType::Light &&
                                   object.type != LocationObjectType::Character && object.type != LocationObjectType::Item;
            object.size = reader.Vec3("size", object.size, needsSize);
            object.scale = reader.Number("scale", object.scale);
            object.color = reader.Colour("color", object.color);
            object.solid = reader.Boolean("solid", object.solid);
            object.visible = reader.Boolean("visible", object.visible);
            object.model = reader.String("model", {}, object.type == LocationObjectType::Model || object.type == LocationObjectType::Character);
            object.openAngle = reader.Angle("openAngle", object.openAngle);
            if (reader.Find("hinge") != nullptr)
            {
                object.hinge = reader.Vec3("hinge", {});
            }
            object.onGround = reader.Boolean("onGround", object.type == LocationObjectType::Target || object.type == LocationObjectType::Character);
            object.item = reader.String("item", {}, object.type == LocationObjectType::Item);
            object.quantity = reader.Integer("quantity", object.quantity);
            if (!context.Failed() && object.quantity < 1)
            {
                context.Fail(Join(path, "quantity"), "must be at least 1");
            }
            object.walkRadius = reader.Number("walkRadius", object.walkRadius);
            object.walkSpeed = reader.Number("walkSpeed", object.walkSpeed);
            object.crouched = reader.Boolean("crouched", object.crouched);
            object.dead = reader.Boolean("dead", object.dead);
            object.lock = reader.String("lock", {});
            object.lightRange = reader.Number("range", object.lightRange);
            object.lightIntensity = reader.Number("intensity", object.lightIntensity);
            if (reader.Find("direction") != nullptr)
            {
                object.lightDirection = reader.Vec3("direction", { 0.0f, -1.0f, 0.0f });
            }
            object.lightCone = reader.Angle("cone", object.lightCone);
            object.lightFlicker = reader.Number("flicker", object.lightFlicker);
            object.lightGlow = reader.Number("glow", object.lightGlow);
            object.lightFire = reader.Number("fire", object.lightFire);
            object.armed = reader.Boolean("armed", object.armed);
            object.patrol = reader.Points("patrol");
            object.run = reader.Boolean("run", object.run);
            object.enemy = reader.Boolean("enemy", object.enemy);
            object.armed = object.armed || object.enemy;
            object.group = reader.String("group", {});
            object.role = reader.String("role", {});
            if (GroupRole role; !context.Failed() && !object.role.empty() && !GroupRoleFromString(object.role, role))
            {
                context.Fail(Join(path, "role"), "expected \"leader\", \"scout\", \"flanker\" or \"rifleman\"");
            }
            if (reader.Find("material") != nullptr)
            {
                object.material = reader.Material("material", SurfaceMaterial::Wood);
            }
            reader.ForEach("contents", [&](const Json& element, const std::string& elementPath) {
                if (!element.is_array() || element.size() != 2 || !element[0].is_string() || !element[1].is_number_integer() ||
                    element[1].get<int>() < 1)
                {
                    context.Fail(elementPath, "expected [\"item key\", quantity]");
                    return;
                }
                object.contents.emplace_back(element[0].get<std::string>(), element[1].get<int>());
            });
            object.slots = reader.Integer("slots", object.slots);
            if (object.slots < 0)
            {
                context.Fail(Join(path, "slots"), "must not be negative");
            }
            object.radius = reader.Number("radius", object.radius);
            if (!context.Failed() && object.type == LocationObjectType::Rest && object.radius <= 0.0f)
            {
                context.Fail(Join(path, "radius"), "must be more than 0");
            }
            if (!object.id.empty())
            {
                for (const LocationObject& other : location.objects)
                {
                    if (other.id == object.id && !context.Failed())
                    {
                        context.Fail(Join(path, "id"), "\"" + object.id + "\" is already another object's");
                    }
                }
            }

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
                if (const Json* screen = reader.Find("screen"))
                {
                    ObjectReader hides(*screen, Join(path, "screen"), context);
                    model.screenRadius = hides.Number("radius", 0.0f, true);
                    model.screenHeight = hides.Number("height", 0.0f, true);
                }
                if (!context.Failed() && model.switchDistances.size() + 1 != model.levels.size())
                {
                    context.Fail(Join(path, "switchDistances"), "needs one distance fewer than there are levels");
                }
                catalogue.models.push_back(std::move(model));
            });
            root.ForEach("characters", [&](const Json& value, const std::string& path) {
                ObjectReader reader(value, path, context);
                CharacterDefinition character;
                character.name = reader.String("name", {}, true);
                character.file = reader.String("file", {}, true);
                character.leftAnkle = reader.String("leftAnkle", {}, true);
                character.leftToe = reader.String("leftToe", {}, true);
                character.rightAnkle = reader.String("rightAnkle", {}, true);
                character.rightToe = reader.String("rightToe", {}, true);
                character.castsShadows = reader.Boolean("castsShadows", character.castsShadows);
                character.spine = reader.Strings("spine");
                character.neck = reader.String("neck");
                character.head = reader.String("head");
                character.leftArm = reader.Strings("leftArm");
                character.rightArm = reader.Strings("rightArm");
                character.eye = reader.Vec3("eye", character.eye);
                for (const auto* arm : { &character.leftArm, &character.rightArm })
                {
                    if (!arm->empty() && arm->size() != 4)
                    {
                        context.Fail(Join(path, arm == &character.leftArm ? "leftArm" : "rightArm"),
                                     "expected 4 bones: collarbone, upper arm, forearm, hand");
                    }
                }
                catalogue.characters.push_back(std::move(character));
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

    namespace
    {
        // "light" (the sun and the sky) and "fog", into `lighting`; what is left out stays as it was.
        void ReadLighting(ObjectReader& root, Context& context, Lighting& lighting)
        {
            if (const Json* lightValue = root.Find("light"))
            {
                ObjectReader light(*lightValue, "light", context);
                lighting.sunDirection = light.Vec3("sunDirection", lighting.sunDirection);
                lighting.sunColor = light.Colour("sunColor", lighting.sunColor);
                lighting.sunIntensity = light.Number("sunIntensity", lighting.sunIntensity);
                lighting.skyAmbient = light.Colour("skyAmbient", lighting.skyAmbient);
                lighting.groundAmbient = light.Colour("groundAmbient", lighting.groundAmbient);
                lighting.ambientIntensity = light.Number("ambientIntensity", lighting.ambientIntensity);
                lighting.exposure = light.Number("exposure", lighting.exposure);
            }
            if (const Json* fogValue = root.Find("fog"))
            {
                ObjectReader fog(*fogValue, "fog", context);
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
        }
    }

    bool LoadLighting(const std::filesystem::path& dataRoot, std::string_view file, Lighting& lighting, LoadMessages& messages)
    {
        const std::optional<std::string> text = ReadFile(dataRoot / file);
        if (!text)
        {
            messages.error = std::string(file) + ": could not open the file";
            return false;
        }
        Context context{ messages, std::string(file) };
        const std::optional<Json> document = Parse(*text, context);
        if (!document)
        {
            return false;
        }
        Lighting read = lighting;
        {
            ObjectReader root(*document, "", context);
            ReadLighting(root, context, read);
        }
        if (context.Failed())
        {
            return false;
        }
        lighting = read;
        return true;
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

            if (const Json* exitValue = root.Find("exit"))
            {
                ObjectReader exit(*exitValue, "exit", context);
                region.hasExit = true;
                region.exitPosition = exit.Vec2("position", region.exitPosition, true);
                region.exitRadius = exit.Number("radius", region.exitRadius);
                if (!context.Failed() && region.exitRadius <= 0.0f)
                {
                    context.Fail("exit.radius", "must be positive");
                }
            }

            if (const Json* stalkerValue = root.Find("stalker"))
            {
                ObjectReader stalker(*stalkerValue, "stalker", context);
                region.hasStalker = true;
                region.stalkerPosition = stalker.Vec2("position", region.stalkerPosition, true);
                region.stalkerModel = stalker.String("model", "", true);
            }

            root.ForEach("locations", [&](const Json& value, const std::string& path) {
                ObjectReader reader(value, path, context);
                LocationPlacement placement;
                placement.file = reader.String("file", {}, true);
                placement.position = reader.Vec2("position", placement.position, true);
                placement.yaw = reader.Angle("yaw", placement.yaw);
                placement.route = reader.Points("route");
                placement.routeWait = reader.Number("routeWait", placement.routeWait);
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

            root.ForEach("rivers", [&](const Json& value, const std::string& path) {
                ObjectReader reader(value, path, context);
                RiverDefinition river;
                reader.ForEach("points", [&](const Json& point, const std::string& pointPath) {
                    if (!point.is_array() || point.size() != 3 || !point[0].is_number() || !point[1].is_number() || !point[2].is_number())
                    {
                        context.Fail(pointPath, "expected [x, z, water level]");
                        return;
                    }
                    river.points.push_back({ { point[0].get<float>(), point[1].get<float>() }, point[2].get<float>() });
                }, true);
                river.width = reader.Number("width", river.width);
                river.depth = reader.Number("depth", river.depth);
                river.bank = reader.Number("bank", river.bank);
                if (!context.Failed() && river.points.size() < 2)
                {
                    context.Fail(Join(path, "points"), "a river needs at least 2 points");
                }
                for (std::size_t i = 1; i < river.points.size() && !context.Failed(); ++i)
                {
                    if (river.points[i].level > river.points[i - 1].level)
                    {
                        context.Fail(Join(path, "points"), "the water level must not rise downstream");
                    }
                }
                if (!context.Failed() && (river.width <= 0.0f || river.depth <= 0.0f || river.bank <= 0.0f))
                {
                    context.Fail(path, "width, depth and bank must be positive");
                }
                region.rivers.push_back(std::move(river));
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

            ReadLighting(root, context, region.lighting);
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
                    rule.minSlope = reader.Number("minSlope", rule.minSlope);
                    rule.faceDownhill = reader.Boolean("faceDownhill", rule.faceDownhill);
                    const Vector2 scale = reader.Vec2("scale", { rule.minScale, rule.maxScale });
                    rule.minScale = scale.x;
                    rule.maxScale = scale.y;
                    rule.sink = reader.Number("sink", rule.sink);
                    rule.baseRadius = reader.Number("baseRadius", rule.baseRadius);
                    rule.alignToGround = reader.Boolean("alignToGround", rule.alignToGround);
                    if (reader.Find("area") != nullptr)
                    {
                        const std::array<float, 3> area = reader.Numbers<3>("area", { 0.0f, 0.0f, 0.0f });
                        rule.areaCentre = { area[0], area[1] };
                        rule.areaRadius = area[2];
                        if (!context.Failed() && rule.areaRadius <= 0.0f)
                        {
                            context.Fail(Join(path, "area"), "is [x, z, radius], the radius more than 0");
                        }
                    }
                    rule.areaBlend = reader.Number("areaBlend", rule.areaBlend);
                    rule.first = reader.Boolean("first", rule.first);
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
            root.ForEach("cliffs", [&](const Json& value, const std::string& path) {
                ObjectReader reader(value, path, context);
                TerrainCliff cliff;
                cliff.points = reader.Points("points", true);
                cliff.height = reader.Number("height", cliff.height);
                cliff.width = reader.Number("width", cliff.width);
                cliff.taper = reader.Number("taper", cliff.taper);
                cliff.roughness = reader.Number("roughness", cliff.roughness);
                if (!context.Failed() && (cliff.points.size() < 2 || cliff.width <= 0.0f || cliff.taper <= 0.0f))
                {
                    context.Fail(path, "a cliff needs at least 2 points, and a positive width and taper");
                }
                generator.cliffs.push_back(std::move(cliff));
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
                painting.woodsBlend = reader.Number("woodsBlend", painting.woodsBlend);
                reader.ForEach("woods", [&](const Json& element, const std::string& elementPath) {
                    if (!element.is_array() || element.size() != 3 || !element[0].is_number() || !element[1].is_number() || !element[2].is_number())
                    {
                        context.Fail(elementPath, "expected [x, z, radius]");
                        return;
                    }
                    painting.woods.push_back({ element[0].get<float>(), element[1].get<float>(), element[2].get<float>() });
                });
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

    const CharacterDefinition* FindCharacter(const AssetCatalogue& catalogue, std::string_view name)
    {
        for (const CharacterDefinition& character : catalogue.characters)
        {
            if (character.name == name)
            {
                return &character;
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
