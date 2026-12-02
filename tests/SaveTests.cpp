#include "TestFramework.h"
#include "SampleRegion.h"

#include "ai/Behaviour.h"
#include "combat/Firearms.h"
#include "health/BodyHealth.h"
#include "health/HealthLoader.h"
#include "items/Inventory.h"
#include "items/ItemLoader.h"
#include "items/Items.h"
#include "save/SaveGame.h"
#include "world/RegionBuilder.h"
#include "world/RegionLoader.h"
#include "world/World.h"

#include <raymath.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <optional>
#include <string>
#include <tuple>
#include <unordered_map>

namespace game
{
    namespace
    {
        bool Near(float a, float b, float tolerance = 1e-4f)
        {
            return std::fabs(a - b) <= tolerance;
        }

        bool Near(Vector3 a, Vector3 b)
        {
            return Near(a.x, b.x) && Near(a.y, b.y) && Near(a.z, b.z);
        }

        struct GameData
        {
            ItemDefinitions items;
            HealthDefinitions health;
        };

        const GameData& Data()
        {
            static const GameData data = [] {
                GameData loaded;
                LoadMessages messages;
                const auto& region = testdata::SampleRegion();
                auto items = LoadItemDefinitions(region.dataRoot, "items.json", messages);
                auto health = LoadHealthDefinitions(region.dataRoot, "health.json", messages);
                CHECK(items && health);
                if (items && health)
                {
                    FirearmDefinition rifle;
                    rifle.item = "k98k";
                    LinkWeapons(*items, std::span<const FirearmDefinition>(&rifle, 1));
                    loaded.items = std::move(*items);
                    loaded.health = *health;
                }
                return loaded;
            }();
            return data;
        }

        // The sample region as the game builds it, near enough: everyone
        // with a body, the scavengers carrying their rounds and rifles.
        EntityID Build(World& world)
        {
            const auto& region = testdata::SampleRegion();
            BuildRegion(world, region.region, region.catalogue, region.terrain);
            const EntityID player = world.FindPlayer();
            world.Characters().Set(player, CharacterBody{});
            world.Characters().ForEach([&](EntityID entity, const CharacterBody&) {
                world.BodyHealths().Set(entity, MakeBodyHealth(Data().health));
            });
            world.Brains().ForEach([&](EntityID entity, const Brain&) {
                world.Firearms().Set(entity, MakeFirearm(*Data().items.Find(ItemIdFromName("k98k"))->firearm, 0));
                std::uint32_t random = 7u;
                world.Inventories().Set(entity, MakeCarried(Data().items, 6, ItemIdFromName("k98k"), 20, {}, random));
            });
            world.Inventories().Set(player, MakeStartingInventory(Data().items));
            world.Firearms().Set(player, MakeFirearm(*Data().items.Find(ItemIdFromName("k98k"))->firearm, 0));
            world.NeedsStore().Set(player, Needs{ 80.0f, 70.0f });
            return player;
        }

        std::unordered_map<std::string, EntityID> Named(const World& world)
        {
            std::unordered_map<std::string, EntityID> named;
            world.StableIds().ForEach([&](EntityID entity, const StableId& name) { named.emplace(name.id, entity); });
            return named;
        }

        int Lying(const World& world, const char* key)
        {
            int count = 0;
            world.ItemPickups().ForEach([&](EntityID, const ItemPickup& pickup) {
                count += pickup.stack.item == ItemIdFromName(key) ? pickup.stack.quantity : 0;
            });
            return count;
        }
    }

    TEST_CASE(SaveIsLaidOverTheWorldAsBuilt)
    {
        const ItemDefinitions& items = Data().items;
        World world;
        const EntityID player = Build(world);
        World built;
        built.ResetTo(world);
        auto named = Named(world);
        const EntityID chest = named.at("farmhouse/container1");
        const EntityID door = named.at("farmhouse/door1");
        const EntityID scavenger = named.at("forest_camp/character1");
        CHECK(chest != InvalidEntity && door != InvalidEntity && scavenger != InvalidEntity);

        // Play a while: the chest emptied into the inventory, the door left
        // open, a scavenger killed (his rifle dropped), the player hurt,
        // hungrier, the beans on the porch eaten, a tin dropped.
        Container& container = *world.Containers().Get(chest);
        Inventory& inventory = *world.Inventories().Get(player);
        TransferStack(container.contents, 0, inventory.slots, items);
        container.searched = true;
        world.Doors().Get(door)->open = true;
        world.Doors().Get(door)->angle = 1.2f;
        BodyHealth& dead = *world.BodyHealths().Get(scavenger);
        Wound(dead, BodyPart::Head, 200.0f, {}, DamageKind::Bullet);
        world.Ragdolls().Set(scavenger, Ragdoll{ { { 1.0f, 2.0f, 3.0f }, { 1.5f, 2.0f, 3.0f } }, {}, {}, { BoneTransform{} }, MatrixTranslate(4.0f, 5.0f, 6.0f) });
        const EntityID rifle = LayDownWeapon(world, scavenger, { 60.0f, 1.0f, -70.0f }, 0.3f);
        CHECK(rifle != InvalidEntity);
        BodyHealth& hurt = *world.BodyHealths().Get(player);
        Wound(hurt, BodyPart::LeftLeg, 30.0f, { 0.0f, 1.0f, 1.0f }, DamageKind::Bullet);
        hurt.parts[static_cast<std::size_t>(BodyPart::LeftArm)].bleeding = Bleeding::Light;
        *world.NeedsStore().Get(player) = Needs{ 41.0f, 12.5f };
        world.Transforms().Get(player)->position = { -36.0f, 3.0f, 74.0f };
        world.Players().Get(player)->yaw = 1.1f;
        world.Firearms().Get(player)->magazine = 2;
        world.ItemPickups().ForEach([&](EntityID entity, const ItemPickup& pickup) {
            if (pickup.stack.item == ItemIdFromName("canned_beans"))
            {
                world.Transforms().Get(entity)->position.y = -1000.0f; // Marked to go (removed below)
            }
        });
        std::vector<EntityID> eaten;
        world.ItemPickups().ForEach([&](EntityID entity, const ItemPickup&) {
            if (world.Transforms().Get(entity)->position.y < -999.0f)
            {
                eaten.push_back(entity);
            }
        });
        for (const EntityID entity : eaten)
        {
            RemovePickup(world, entity);
        }
        DropItem(world, { -35.0f, 3.0f, 75.0f }, { 0.0f, 0.5f, 0.0f }, { ItemIdFromName("canned_fish"), 1 });
        const int rounds = CountItem(inventory, ItemIdFromName("ammo_792"));
        const float legAtSave = CurrentHealth(hurt, BodyPart::LeftLeg);

        // Saved, and the save read back from its file.
        SaveGame save = CaptureSave(world, player, items);
        save.region = "regions/sample_region/region.json";
        const std::filesystem::path file = std::filesystem::temp_directory_path() / "gamedev_save_test" / "save.json";
        std::string error;
        CHECK(WriteSaveFile(file, save, error));
        CHECK(WriteSaveFile(file, save, error)); // Over the old one
        const std::optional<SaveGame> read = ReadSaveFile(file, error);
        CHECK(read.has_value());
        std::filesystem::remove_all(file.parent_path());
        if (!read)
        {
            return;
        }

        // Then more happens (the player dies, the door is shut, the body taken from)...
        Wound(hurt, BodyPart::Thorax, 500.0f, {}, DamageKind::Bullet);
        world.Doors().Get(door)->open = false;
        world.Inventories().Get(scavenger)->slots[0] = {};
        RemovePickup(world, rifle);

        // ...and the save puts it all back as it was when saved, nothing more.
        world.ResetTo(built);
        CHECK(ApplySave(world, player, *read, items).empty());
        CHECK(!world.BodyHealths().Get(player)->dead);
        CHECK(Near(CurrentHealth(*world.BodyHealths().Get(player), BodyPart::LeftLeg), legAtSave) && legAtSave < 65.0f);
        CHECK(world.BodyHealths().Get(player)->parts[static_cast<std::size_t>(BodyPart::LeftArm)].bleeding == Bleeding::Light);
        CHECK(Near(world.NeedsStore().Get(player)->energy, 41.0f) && Near(world.NeedsStore().Get(player)->hydration, 12.5f));
        CHECK(Near(world.Transforms().Get(player)->position, { -36.0f, 3.0f, 74.0f }) && Near(world.Players().Get(player)->yaw, 1.1f));
        CHECK(CountItem(*world.Inventories().Get(player), ItemIdFromName("ammo_792")) == rounds);
        CHECK(world.Firearms().Get(player)->magazine == 2);
        CHECK(world.Containers().Get(chest)->searched && world.Containers().Get(chest)->contents[0].item == InvalidItem);
        CHECK(world.Containers().Get(chest)->contents.size() >= 8);
        CHECK(world.Doors().Get(door)->open && Near(world.Doors().Get(door)->angle, 1.2f));
        CHECK(world.BodyHealths().Get(scavenger)->dead && world.Brains().Get(scavenger)->state == BrainState::Dead);
        CHECK(!world.Firearms().Has(scavenger) && world.Ragdolls().Has(scavenger) && world.Ragdolls().Get(scavenger)->asleep);
        CHECK(Near(world.Ragdolls().Get(scavenger)->points[1], { 1.5f, 2.0f, 3.0f }));
        CHECK(Near(world.Ragdolls().Get(scavenger)->modelToWorld.m12, 4.0f) && Near(world.Ragdolls().Get(scavenger)->modelToWorld.m14, 6.0f));
        CHECK(CountItem(*world.Inventories().Get(scavenger), ItemIdFromName("ammo_792")) == 20); // What he carried, still on him
        CHECK(Lying(world, "canned_beans") == 0 && Lying(world, "canned_fish") >= 2 && Lying(world, "k98k") == Lying(built, "k98k") + 1);
        CHECK(Lying(world, "water_jug") == Lying(built, "water_jug"));

        // Saved again straight away, it is the same save: nothing is lost or
        // changed by the way there and back (what lies about may come in
        // another order).
        SaveGame again = CaptureSave(world, player, items);
        again.region = read->region;
        again.playedSeconds = read->playedSeconds;
        SaveGame loaded = *read;
        const auto byPlace = [](const SavedPickup& a, const SavedPickup& b) {
            return std::tie(a.stack.item, a.position.x, a.position.z) < std::tie(b.stack.item, b.position.x, b.position.z);
        };
        std::sort(again.pickups.begin(), again.pickups.end(), byPlace);
        std::sort(loaded.pickups.begin(), loaded.pickups.end(), byPlace);
        CHECK(SaveToJson(again) == SaveToJson(loaded));
    }

    TEST_CASE(SaveKeepsWhatTheGroupsWereDoingAndWhatTheyKnew)
    {
        const ItemDefinitions& items = Data().items;
        World world;
        const EntityID player = Build(world);
        world.Brains().ForEach([&](EntityID entity, const Brain&) { world.Perceptions().Set(entity, Perception{}); });
        World built;
        built.ResetTo(world);
        auto named = Named(world);
        const EntityID leader = named.at("forest_camp/character1");
        const EntityID scout = named.at("forest_camp/character2");
        const EntityID rifleman = named.at("forest_camp/character3");
        const EntityID flanker = named.at("forest_camp/character4");
        const EntityID camp = named.at("forest_camp/group:all");
        world.Update(300.0f);

        // The camp's four out on their round, two of them dead: fallen back, the scout leading, on the way home.
        Group& group = *world.Groups().Get(camp);
        CHECK(group.route.size() == 4 && group.leader == leader);
        world.BodyHealths().Get(leader)->dead = true;
        world.BodyHealths().Get(rifleman)->dead = true;
        group.leader = scout;
        group.fallen = { leader, rifleman };
        group.fallenBack = true;
        group.state = GroupState::Traveling;
        group.routeIndex = 0;
        group.waitLeft = 12.5f;
        // The scout knows of both; the flanker of one, and half heard something a while ago.
        world.Perceptions().Get(scout)->bodies = { leader, rifleman };
        Perception& uneasy = *world.Perceptions().Get(flanker);
        uneasy.bodies = { rifleman };
        uneasy.level = Awareness::Suspicious;
        uneasy.awareness = 0.4f;
        uneasy.knowsWhere = true;
        uneasy.known.position = { 10.0f, 1.0f, -40.0f };
        uneasy.known.error = 6.0f;
        uneasy.known.time = 290.0;
        uneasy.known.kind = InformationSource::Told;
        // And the Director has the killing and the finding down.
        world.RecordEvent(WorldEventType::EnemyKilled, { 30.0f, 0.0f, -95.0f }, player, rifleman);
        world.Update(20.0f);
        world.RecordEvent(WorldEventType::BodyDiscovered, { 30.0f, 0.0f, -95.0f }, scout, rifleman);

        SaveGame save = CaptureSave(world, player, items);
        save.region = "r";
        std::string error;
        const std::optional<SaveGame> read = SaveFromJson(SaveToJson(save), error);
        CHECK(read.has_value());
        if (!read)
        {
            return;
        }
        CHECK(read->groups.size() == 5 && read->events.size() == 2);

        // Loaded some minutes later (the clock runs on): all as it was, and as long ago as it was.
        world.Update(500.0f);
        world.ResetTo(built);
        CHECK(world.Groups().Get(camp)->leader == leader && world.WorldEvents().empty());
        CHECK(ApplySave(world, player, *read, items).empty());
        const double now = world.GetSimulationTime();
        const Group& loaded = *world.Groups().Get(camp);
        CHECK(loaded.fallenBack && loaded.state == GroupState::Traveling && loaded.routeIndex == 0 && Near(loaded.waitLeft, 12.5f));
        CHECK(loaded.leader == scout && loaded.fallen.size() == 2 && loaded.fallen[1] == rifleman && !loaded.disturbed);
        CHECK(Near(loaded.objective, loaded.route[0]));
        CHECK(world.Perceptions().Get(scout)->bodies.size() == 2 && world.Perceptions().Get(scout)->level == Awareness::Unaware);
        const Perception& again = *world.Perceptions().Get(flanker);
        CHECK(again.level == Awareness::Suspicious && Near(again.awareness, 0.4f) && again.knowsWhere);
        CHECK(again.bodies.size() == 1 && again.bodies[0] == rifleman);
        CHECK(Near(again.known.position, { 10.0f, 1.0f, -40.0f }) && Near(again.known.error, 6.0f));
        CHECK(again.known.kind == InformationSource::Told && Near(static_cast<float>(now - again.known.time), 30.0f, 1e-3f));
        const std::vector<WorldEvent>& events = world.WorldEvents();
        CHECK(events.size() == 2 && events[0].type == WorldEventType::EnemyKilled && events[0].source == player &&
              events[0].subject == rifleman);
        CHECK(events[1].type == WorldEventType::BodyDiscovered && events[1].source == scout);
        CHECK(Near(static_cast<float>(now - events[0].time), 20.0f, 1e-3f) && Near(static_cast<float>(now - events[1].time), 0.0f, 1e-3f));
        // The dead are already on the Director's record: not killed again.
        CHECK(world.Director().dead.size() == 2);

        // A save from before any of this was kept: their dead are old news to them all the same.
        SaveGame old = *read;
        old.groups.clear();
        old.events.clear();
        for (SavedCharacter& character : old.characters)
        {
            character.knowledge.reset();
        }
        world.ResetTo(built);
        CHECK(ApplySave(world, player, old, items).empty());
        CHECK(world.Groups().Get(camp)->fallen.size() == 2 && world.Perceptions().Get(flanker)->bodies.size() == 2);
        CHECK(world.Perceptions().Get(flanker)->level == Awareness::Unaware);
    }

    TEST_CASE(SaveKeepsWhatTheStalkerRemembersAndPutsItAway)
    {
        const ItemDefinitions& items = Data().items;
        World world;
        const EntityID player = Build(world);
        World built;
        built.ResetTo(world);
        EntityID it = InvalidEntity;
        world.Stalkers().ForEach([&](EntityID entity, const Stalker&) { it = entity; });
        CHECK(it != InvalidEntity);
        if (it == InvalidEntity)
        {
            return;
        }
        world.Update(500.0f);

        // Caught watching, on its third visit, hit once, having attacked ten minutes ago.
        Stalker& stalker = *world.Stalkers().Get(it);
        stalker.definition.absenceMin = 90.0f;
        stalker.definition.absenceAfterAttack = 360.0f;
        stalker.state = StalkerState::Observing;
        stalker.sightings = 2;
        stalker.hurt = true;
        stalker.memory.timeSinceLastAttack = 600.0f;
        stalker.memory.timeSinceLastEncounter = 3.0f;
        stalker.randomState = 99u;
        world.BodyHealths().Get(it)->hits = 1;
        world.Transforms().Get(it)->position = { 12.0f, 3.0f, -40.0f };

        std::string error;
        const std::optional<SaveGame> read = SaveFromJson(SaveToJson(CaptureSave(world, player, items)), error);
        CHECK(read && read->stalker);
        if (!read || !read->stalker)
        {
            return;
        }
        world.ResetTo(built);
        world.Stalkers().Get(it)->definition.absenceMin = 90.0f;
        CHECK(ApplySave(world, player, *read, items).empty());
        const Stalker& after = *world.Stalkers().Get(it);
        // Away again, due after an ordinary absence; what it remembers is kept, and the old wound is not news.
        CHECK(after.state == StalkerState::Dormant && Near(after.pause, 90.0f));
        CHECK(after.sightings == 2 && after.hurt && !after.attacked && after.randomState == 99u);
        CHECK(Near(after.memory.timeSinceLastAttack, 600.0f) && Near(after.memory.timeSinceLastEncounter, 3.0f));
        CHECK(after.hitsTaken == 1 && std::abs(after.eventsUpTo - world.GetSimulationTime()) < 1e-6);
        CHECK(Near(world.Transforms().Get(it)->position, { 12.0f, 3.0f, -40.0f }));

        // Saved while it was away: due exactly when it was. A save without one (an older save): as a new game has it.
        world.Stalkers().Get(it)->pause = 47.0f;
        SaveGame away = CaptureSave(world, player, items);
        CHECK(away.stalker && Near(away.stalker->pause, 47.0f));
        away.stalker.reset();
        world.Stalkers().Get(it)->definition.firstAppearance = 61.0f;
        CHECK(ApplySave(world, player, away, items).empty());
        CHECK(Near(world.Stalkers().Get(it)->pause, 61.0f) && world.Stalkers().Get(it)->sightings == 0);
    }

    TEST_CASE(SaveFileIsReadBackTheSame)
    {
        SaveGame save;
        save.region = "regions/x.json";
        save.place = "hut/cot";
        save.player.position = { 1.0f, 2.0f, 3.0f };
        save.player.yaw = 0.25f;
        save.player.crouched = true;
        save.player.body.parts[2] = { 12.5f, Bleeding::Heavy, 4.0f, true };
        save.player.body.hits = 3;
        save.player.needs = { 33.0f, 0.0f };
        save.player.inventory = { { { "bandage", 2 }, {}, { "ammo_792", 17 } }, "k98k" };
        save.player.firearm = { true, 4, true };
        SavedCharacter dead;
        dead.id = "camp/character2";
        dead.body.dead = true;
        dead.body.causeOfDeath = DamageKind::Thirst;
        dead.body.fatalPart = BodyPart::Head;
        dead.inventory = SavedInventory{ { { "splint", 1 } }, "" };
        dead.ragdoll = SavedRagdoll{ { { 0.5f, 0.0f, -1.0f } }, { BoneTransform{ { 1.0f, 0.0f, 0.0f }, { 0.0f, 0.7071f, 0.0f, 0.7071f }, { 1.0f, 1.0f, 1.0f } } },
                                     MatrixTranslate(1.0f, 2.0f, 3.0f) };
        save.characters.push_back(dead);
        save.doors.push_back({ "farm/door1", true, 1.5f });
        save.containers.push_back({ "farm/container1", true, { {}, { "medkit", 1 } } });
        save.pickups.push_back({ { "k98k", 1 }, 3, { 4.0f, 5.0f, 6.0f }, { 0.0f, 1.0f, 1.5707f } });

        std::string error;
        const std::optional<SaveGame> read = SaveFromJson(SaveToJson(save), error);
        CHECK(read.has_value());
        if (!read)
        {
            return;
        }
        CHECK(read->region == save.region && read->place == save.place);
        CHECK(Near(read->player.position, save.player.position) && read->player.crouched);
        CHECK(Near(read->player.body.parts[2].current, 12.5f) && read->player.body.parts[2].bleeding == Bleeding::Heavy &&
              read->player.body.parts[2].fractured && read->player.body.hits == 3);
        CHECK(Near(read->player.needs.energy, 33.0f) && Near(read->player.needs.hydration, 0.0f));
        CHECK(read->player.inventory.slots.size() == 3 && read->player.inventory.slots[1].item.empty() &&
              read->player.inventory.slots[2].quantity == 17 && read->player.inventory.weapon == "k98k");
        CHECK(read->player.firearm.held && read->player.firearm.magazine == 4 && read->player.firearm.chambered);
        CHECK(read->characters.size() == 1 && read->characters[0].body.causeOfDeath == DamageKind::Thirst &&
              read->characters[0].body.fatalPart == BodyPart::Head && read->characters[0].inventory->slots[0].item == "splint");
        CHECK(read->characters[0].ragdoll && Near(read->characters[0].ragdoll->pose[0].rotation.y, 0.7071f) &&
              Near(read->characters[0].ragdoll->modelToWorld.m13, 2.0f));
        CHECK(read->doors[0].open && Near(read->doors[0].angle, 1.5f));
        CHECK(read->containers[0].contents[0].item.empty() && read->containers[0].contents[1].item == "medkit");
        CHECK(read->pickups[0].loadedRounds == 3 && Near(read->pickups[0].rotation.z, 1.5707f));
        CHECK(read->groups.empty() && read->events.empty() && !read->characters[0].knowledge);
    }

    TEST_CASE(SaveFromAnotherVersionOrNotASaveIsRefused)
    {
        std::string error;
        CHECK(!SaveFromJson("not json", error) && !error.empty());
        error.clear();
        CHECK(!SaveFromJson(R"({ "version": 99, "region": "r" })", error) && error.find("version") != std::string::npos);
        error.clear();
        CHECK(!SaveFromJson(R"({ "version": 1, "region": "r" })", error) && !error.empty()); // No player
        error.clear();
        CHECK(!ReadSaveFile(std::filesystem::temp_directory_path() / "gamedev_no_such_save.json", error) && !error.empty());

        // Things the save names that the world no longer has are reported, not fatal.
        World world;
        const EntityID player = world.CreateEntity();
        SaveGame save;
        save.doors.push_back({ "gone/door9", true, 1.0f });
        save.pickups.push_back({ { "no_such_item", 1 } });
        CHECK(ApplySave(world, player, save, Data().items).size() == 2);
        CHECK(world.ItemPickups().Size() == 0);
    }

    TEST_CASE(LocationsNameWhatSavesKeepTrackOf)
    {
        LoadMessages good;
        const std::optional<LocationDefinition> hut = ParseLocation(R"({ "name": "Hut", "objects": [
            { "type": "rest", "id": "cot", "position": [ 0, 0, 0 ], "size": [ 1.9, 0.4, 0.7 ], "radius": 2.5 },
            { "type": "door", "position": [ 1, 0, 0 ], "size": [ 1, 2, 0.1 ] } ] })", "hut.json", good);
        CHECK(hut && hut->objects[0].type == LocationObjectType::Rest && hut->objects[0].id == "cot" && Near(hut->objects[0].radius, 2.5f));
        CHECK(hut && hut->objects[1].id.empty());
        LoadMessages twice;
        CHECK(!ParseLocation(R"({ "name": "Hut", "objects": [
            { "type": "door", "id": "a", "position": [ 0, 0, 0 ], "size": [ 1, 2, 0.1 ] },
            { "type": "door", "id": "a", "position": [ 2, 0, 0 ], "size": [ 1, 2, 0.1 ] } ] })", "hut.json", twice));
        LoadMessages nowhere;
        CHECK(!ParseLocation(R"({ "name": "Hut", "objects": [
            { "type": "rest", "position": [ 0, 0, 0 ], "size": [ 1, 1, 1 ], "radius": 0 } ] })", "hut.json", nowhere));
    }

    TEST_CASE(RestingIsRefusedWhileHunted)
    {
        World world;
        const EntityID scavenger = world.CreateEntity();
        world.Brains().Set(scavenger, Brain{});
        world.Perceptions().Set(scavenger, Perception{});
        world.BodyHealths().Set(scavenger, MakeBodyHealth(Data().health));
        CHECK(!PlayerHunted(world)); // Going about its business
        world.Perceptions().Get(scavenger)->level = Awareness::Suspicious;
        CHECK(!PlayerHunted(world)); // Only wondering, still where it was
        world.Brains().Get(scavenger)->state = BrainState::Investigate;
        CHECK(PlayerHunted(world));
        world.Brains().Get(scavenger)->state = BrainState::Calm;
        world.Perceptions().Get(scavenger)->level = Awareness::Alert;
        CHECK(PlayerHunted(world));
        world.BodyHealths().Get(scavenger)->dead = true;
        CHECK(!PlayerHunted(world)); // The dead hunt no one
    }

    TEST_CASE(WorldResetsToACopyKeepingItsClock)
    {
        World world;
        const EntityID kept = world.CreateEntity();
        world.Transforms().Set(kept, Transform{ { 1.0f, 0.0f, 0.0f } });
        World built;
        built.ResetTo(world);
        world.Update(5.0f);
        world.Transforms().Get(kept)->position.x = 9.0f;
        const EntityID added = world.CreateEntity();
        world.EmitSound("item_pickup", { 0.0f, 0.0f, 0.0f });
        world.ResetTo(built);
        CHECK(Near(world.Transforms().Get(kept)->position.x, 1.0f) && !world.IsAlive(added));
        CHECK(Near(static_cast<float>(world.GetSimulationTime()), 5.0f)); // Time goes on
        CHECK(world.TakeSoundCues().empty());
    }
}
