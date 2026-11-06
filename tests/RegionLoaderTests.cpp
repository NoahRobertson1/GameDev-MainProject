#include "TestFramework.h"

#include "SampleRegion.h"
#include "world/RegionLoader.h"

#include <cmath>
#include <numbers>
#include <string>

// Inside namespace game (not `using namespace game`) so Transform does not
// clash with raylib's global ::Transform.
namespace game
{
    namespace
    {
        bool Near(float a, float b, float tolerance = 1e-4f)
        {
            return std::fabs(a - b) <= tolerance;
        }

        bool Contains(const std::string& text, const std::string& part)
        {
            return text.find(part) != std::string::npos;
        }

        constexpr float Degrees = std::numbers::pi_v<float> / 180.0f;
    }

    TEST_CASE(LocationFileIsRead)
    {
        const char* json = R"({
            // Comments are allowed
            "name": "Shed",
            "flattenRadius": 6,
            "clearRadius": 9,
            "objects": [
                { "type": "box", "position": [ 1, 2, 3 ], "size": [ 4, 5, 6 ], "yaw": 90, "color": "#ff8000" },
                { "type": "box", "position": [ 0, 3, 0 ], "size": [ 1, 1, 1 ], "rotation": [ 0, 0, 30 ], "solid": false },
                { "type": "model", "model": "rock", "position": [ 0, 0, 0 ], "scale": 2 },
                { "type": "door", "position": [ 0, 0, 1 ], "size": [ 1, 2, 0.1 ], "openAngle": -90 },
                { "type": "container", "position": [ 0, 0, -1 ], "size": [ 1, 1, 1 ], "contents": [ [ "bandage", 4 ] ] },
                { "type": "item", "item": "canned_fish", "quantity": 2, "position": [ 1, 0, 1 ] }
            ]
        })";
        LoadMessages messages;
        const std::optional<LocationDefinition> location = ParseLocation(json, "shed.json", messages);
        CHECK(location.has_value());
        CHECK(messages.warnings.empty());
        if (!location)
        {
            return;
        }
        CHECK(location->name == "Shed");
        CHECK(Near(location->flattenRadius, 6.0f) && Near(location->clearRadius, 9.0f));
        CHECK(location->objects.size() == 6);

        const LocationObject& box = location->objects[0];
        CHECK(box.type == LocationObjectType::Box && box.solid);
        CHECK(Near(box.position.z, 3.0f) && Near(box.size.y, 5.0f));
        CHECK(Near(box.rotation.y, 90.0f * Degrees)); // Degrees in the file, radians in memory
        CHECK(box.color.r == 255 && box.color.g == 128 && box.color.b == 0);
        CHECK(Near(location->objects[1].rotation.z, 30.0f * Degrees));
        CHECK(location->objects[2].model == "rock" && Near(location->objects[2].scale, 2.0f));
        CHECK(Near(location->objects[3].openAngle, -90.0f * Degrees));
        CHECK(location->objects[4].contents.size() == 1 && location->objects[4].contents[0].first == "bandage" &&
              location->objects[4].contents[0].second == 4);
        const LocationObject& tin = location->objects[5];
        CHECK(tin.type == LocationObjectType::Item && tin.item == "canned_fish" && tin.quantity == 2 && !tin.onGround);
    }

    TEST_CASE(LoaderErrorsSayWhatAndWhere)
    {
        LoadMessages wrongType;
        CHECK(!ParseLocation(R"({ "name": "A", "objects": [ { "type": "box", "position": [ 1, 2 ], "size": [ 1, 1, 1 ] } ] })",
                             "a.json", wrongType));
        CHECK(Contains(wrongType.error, "a.json"));
        CHECK(Contains(wrongType.error, "objects[0].position"));
        CHECK(Contains(wrongType.error, "3 numbers"));

        LoadMessages missing;
        CHECK(!ParseLocation(R"({ "objects": [] })", "b.json", missing));
        CHECK(Contains(missing.error, "name") && Contains(missing.error, "missing"));

        LoadMessages badType;
        CHECK(!ParseLocation(R"({ "name": "C", "objects": [ { "type": "tree", "position": [ 0, 0, 0 ] } ] })", "c.json", badType));
        CHECK(Contains(badType.error, "objects[0].type"));

        LoadMessages notJson;
        CHECK(!ParseLocation("{ this is not json", "d.json", notJson));
        CHECK(Contains(notJson.error, "not valid JSON"));
    }

    TEST_CASE(LoaderWarnsAboutUnknownKeys)
    {
        LoadMessages messages;
        const auto location = ParseLocation(R"({ "name": "A", "clearRaduis": 5, "objects": [] })", "a.json", messages);
        CHECK(location.has_value());
        CHECK(messages.warnings.size() == 1);
        CHECK(!messages.warnings.empty() && Contains(messages.warnings[0], "clearRaduis"));
    }

    TEST_CASE(TiltedBoxesAreNeverSolid)
    {
        LoadMessages messages;
        const auto location = ParseLocation(
            R"({ "name": "A", "objects": [ { "type": "box", "position": [ 0, 0, 0 ], "size": [ 1, 1, 1 ], "rotation": [ 10, 0, 0 ] } ] })",
            "a.json", messages);
        CHECK(location.has_value() && !location->objects[0].solid);
        CHECK(messages.warnings.size() == 1);
    }

    TEST_CASE(AssetCatalogueChecksLevelsAndDistances)
    {
        LoadMessages messages;
        CHECK(!ParseAssetCatalogue(R"({ "models": [ { "name": "m", "levels": [ "a.gltf", "b.gltf" ] } ] })", "assets.json", messages));
        CHECK(Contains(messages.error, "switchDistances"));
    }

    TEST_CASE(RegionFogAndGrassSectionsAreRead)
    {
        const char* json = R"({
            "name": "R",
            "terrain": { "size": 64, "heightmap": "h.png", "minHeight": 0, "maxHeight": 10,
                         "layers": [ "a", "b", "c", "d" ] },
            "spawn": { "position": [ 0, 0 ] },
            "fog": { "mistDensity": 0.05, "mistHeight": 7, "color": "#102030" },
            "grass": [
                { "density": 1 },
                { "density": 8, "mix": [ 0.5, 0.5, 0, 0 ] },
                { "density": 0 },
                { "density": 0.5 }
            ]
        })";
        LoadMessages messages;
        const std::optional<RegionDefinition> region = ParseRegion(json, "r.json", messages);
        CHECK(region.has_value());
        if (!region)
        {
            return;
        }
        CHECK(Near(region->lighting.mistDensity, 0.05f) && Near(region->lighting.mistHeight, 7.0f));
        CHECK(region->lighting.fogColor.r == 0x10 && region->lighting.fogColor.b == 0x30);
        CHECK(Near(region->lighting.fogDensity, Lighting{}.fogDensity)); // Left out: the default
        CHECK(Near(region->grass[1].density, 8.0f) && Near(region->grass[1].mix[1], 0.5f));
        CHECK(Near(region->grass[3].density, 0.5f));

        LoadMessages wrongCount;
        CHECK(!ParseRegion(R"({ "name": "R", "terrain": { "size": 64, "heightmap": "h.png", "minHeight": 0, "maxHeight": 10,
                                  "layers": [ "a", "b", "c", "d" ] }, "spawn": { "position": [ 0, 0 ] },
                                  "grass": [ { "density": 1 } ] })", "r.json", wrongCount));
        CHECK(Contains(wrongCount.error, "grass"));
    }

    TEST_CASE(SampleRegionFilesLoad)
    {
        const testdata::LoadedRegion& data = testdata::SampleRegion();
        CHECK(data.loaded);
        if (!data.loaded)
        {
            std::cerr << "    " << data.error << '\n';
            return;
        }

        // Everything the region refers to exists in the catalogue.
        for (const std::string& layer : data.region.terrain.layers)
        {
            CHECK(FindTerrainMaterial(data.catalogue, layer) != nullptr);
        }
        for (const ScatterRule& rule : data.region.scatter.rules)
        {
            for (const std::string& model : rule.models)
            {
                CHECK(FindModel(data.catalogue, model) != nullptr);
            }
        }
        for (const LocationPlacement& placement : data.region.locations)
        {
            CHECK(!placement.location.objects.empty());
            for (const LocationObject& object : placement.location.objects)
            {
                CHECK(object.type != LocationObjectType::Model || FindModel(data.catalogue, object.model) != nullptr);
            }
        }

        // The heightmap covers the region at one sample per metre.
        CHECK(data.terrain.SamplesPerSide() == static_cast<int>(data.region.terrain.size) + 1);
        CHECK(data.terrain.HasSplat());

        // The generator section loads too.
        LoadMessages messages;
        const auto generator = LoadTerrainGenerator(data.dataRoot, "regions/sample_region/region.json", messages);
        CHECK(generator.has_value() && !generator->ridges.empty());
    }
}
