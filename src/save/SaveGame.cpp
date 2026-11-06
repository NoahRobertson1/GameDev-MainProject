#include "save/SaveGame.h"

#include "combat/Firearms.h"
#include "health/BodyHealth.h"
#include "items/Items.h"
#include "world/World.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <format>
#include <fstream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace game
{
    namespace
    {
        using Json = nlohmann::json;

        // ------------------------------------------------------------ to and from the world

        SavedStack Save(const ItemDefinitions& items, ItemStack stack)
        {
            const ItemDefinition* item = items.Find(stack.item);
            return item != nullptr && stack.quantity > 0 ? SavedStack{ item->key, stack.quantity } : SavedStack{};
        }

        std::string KeyOf(const ItemDefinitions& items, ItemID id)
        {
            const ItemDefinition* item = items.Find(id);
            return item != nullptr ? item->key : std::string();
        }

        // An item key back to its item (InvalidItem, with a warning, if there is no such item now).
        ItemID IdOf(const ItemDefinitions& items, const std::string& key, std::vector<std::string>& warnings)
        {
            if (key.empty())
            {
                return InvalidItem;
            }
            if (items.Find(ItemIdFromName(key)) == nullptr)
            {
                warnings.push_back(std::format("no item \"{}\" in items.json (left out)", key));
                return InvalidItem;
            }
            return ItemIdFromName(key);
        }

        ItemStack Load(const ItemDefinitions& items, const SavedStack& saved, std::vector<std::string>& warnings)
        {
            const ItemID id = IdOf(items, saved.item, warnings);
            return id != InvalidItem && saved.quantity > 0 ? ItemStack{ id, saved.quantity } : ItemStack{};
        }

        std::vector<SavedStack> Save(const ItemDefinitions& items, const std::vector<ItemStack>& slots)
        {
            std::vector<SavedStack> saved;
            for (const ItemStack& stack : slots)
            {
                saved.push_back(Save(items, stack));
            }
            return saved;
        }

        // Saved slots into slots there are at least `least` of.
        std::vector<ItemStack> Load(const ItemDefinitions& items, const std::vector<SavedStack>& saved, std::size_t least,
                                    std::vector<std::string>& warnings)
        {
            std::vector<ItemStack> slots;
            for (const SavedStack& stack : saved)
            {
                slots.push_back(Load(items, stack, warnings));
            }
            slots.resize(std::max(slots.size(), least));
            return slots;
        }

        SavedInventory Save(const ItemDefinitions& items, const Inventory& inventory)
        {
            return { Save(items, inventory.slots), KeyOf(items, inventory.weapon) };
        }

        Inventory Load(const ItemDefinitions& items, const SavedInventory& saved, std::size_t least, std::vector<std::string>& warnings)
        {
            return { Load(items, saved.slots, least, warnings), IdOf(items, saved.weapon, warnings) };
        }

        SavedBody Save(const BodyHealth& health)
        {
            SavedBody saved;
            for (std::size_t i = 0; i < BodyPartCount; ++i)
            {
                const BodyHealth::Part& part = health.parts[i];
                saved.parts[i] = { part.current, part.bleeding, part.bleedingTime, part.fractured };
            }
            saved.dead = health.dead;
            saved.causeOfDeath = health.causeOfDeath;
            saved.fatalPart = health.fatalPart;
            saved.hits = health.hits;
            saved.lastHitPart = health.lastHitPart;
            saved.randomState = health.randomState;
            return saved;
        }

        // Onto a body as built (it keeps its definition).
        void Load(const SavedBody& saved, BodyHealth& health)
        {
            for (std::size_t i = 0; i < BodyPartCount; ++i)
            {
                const SavedBody::Part& part = saved.parts[i];
                health.parts[i].current = std::clamp(part.current, 0.0f, MaximumHealth(health, static_cast<BodyPart>(i)));
                health.parts[i].bleeding = part.bleeding;
                health.parts[i].bleedingTime = part.bleedingTime;
                health.parts[i].fractured = part.fractured;
            }
            health.dead = saved.dead;
            health.causeOfDeath = saved.causeOfDeath;
            health.fatalPart = saved.fatalPart;
            health.hits = saved.hits;
            health.lastHitPart = saved.lastHitPart;
            health.randomState = saved.randomState != 0 ? saved.randomState : health.randomState;
        }

        SavedFirearm Save(const Firearm* firearm)
        {
            return firearm != nullptr ? SavedFirearm{ true, firearm->magazine, firearm->chambered } : SavedFirearm{};
        }

        // The weapon in someone's hands, from what their inventory says it is.
        void LoadFirearm(World& world, EntityID holder, const ItemDefinitions& items, ItemID weapon, const SavedFirearm& saved)
        {
            const ItemDefinition* item = items.Find(weapon);
            if (!saved.held || item == nullptr || !item->firearm)
            {
                world.Firearms().Remove(holder);
                if (Inventory* inventory = world.Inventories().Get(holder))
                {
                    inventory->weapon = InvalidItem;
                }
                return;
            }
            Firearm firearm = world.Firearms().Has(holder) ? *world.Firearms().Get(holder) : MakeFirearm(*item->firearm, 0);
            if (firearm.definition.item != item->key)
            {
                firearm = MakeFirearm(*item->firearm, 0);
            }
            firearm.magazine = std::clamp(saved.magazine, 0, firearm.definition.magazineCapacity);
            firearm.chambered = saved.chambered;
            firearm.caseInChamber = false;
            firearm.action = FirearmAction::Ready;
            firearm.actionTime = 0.0f;
            firearm.reloading = false;
            world.Firearms().Set(holder, firearm);
        }

        // ---------------------------------------------------------------- JSON

        Json Vec(Vector3 v)
        {
            return Json::array({ v.x, v.y, v.z });
        }

        Vector3 ToVec(const Json& json)
        {
            return { json.at(0).get<float>(), json.at(1).get<float>(), json.at(2).get<float>() };
        }

        const char* BleedingName(Bleeding bleeding)
        {
            switch (bleeding)
            {
            case Bleeding::Light: return "light";
            case Bleeding::Heavy: return "heavy";
            case Bleeding::None: break;
            }
            return "none";
        }

        Bleeding ToBleeding(const std::string& name)
        {
            return name == "light" ? Bleeding::Light : name == "heavy" ? Bleeding::Heavy : Bleeding::None;
        }

        const char* DamageName(DamageKind kind)
        {
            switch (kind)
            {
            case DamageKind::Bullet: return "bullet";
            case DamageKind::Bleeding: return "bleeding";
            case DamageKind::Fall: return "fall";
            case DamageKind::Hunger: return "hunger";
            case DamageKind::Thirst: return "thirst";
            }
            return "bullet";
        }

        DamageKind ToDamage(const std::string& name)
        {
            for (const DamageKind kind : { DamageKind::Bullet, DamageKind::Bleeding, DamageKind::Fall, DamageKind::Hunger, DamageKind::Thirst })
            {
                if (name == DamageName(kind))
                {
                    return kind;
                }
            }
            throw std::runtime_error("unknown cause of death \"" + name + "\"");
        }

        BodyPart ToPart(const std::string& name)
        {
            BodyPart part = BodyPart::Thorax;
            if (!BodyPartFromString(name, part))
            {
                throw std::runtime_error("unknown body part \"" + name + "\"");
            }
            return part;
        }

        Json StacksJson(const std::vector<SavedStack>& stacks)
        {
            Json slots = Json::array();
            for (const SavedStack& stack : stacks)
            {
                slots.push_back(stack.item.empty() ? Json(nullptr) : Json::array({ stack.item, stack.quantity }));
            }
            return slots;
        }

        std::vector<SavedStack> ToStacks(const Json& json)
        {
            std::vector<SavedStack> stacks;
            for (const Json& slot : json)
            {
                stacks.push_back(slot.is_null() ? SavedStack{} : SavedStack{ slot.at(0).get<std::string>(), slot.at(1).get<int>() });
            }
            return stacks;
        }

        Json InventoryJson(const SavedInventory& inventory)
        {
            return { { "slots", StacksJson(inventory.slots) }, { "weapon", inventory.weapon } };
        }

        SavedInventory ToInventory(const Json& json)
        {
            return { ToStacks(json.at("slots")), json.value("weapon", std::string()) };
        }

        Json BodyJson(const SavedBody& body)
        {
            Json parts = Json::object();
            for (std::size_t i = 0; i < BodyPartCount; ++i)
            {
                const SavedBody::Part& part = body.parts[i];
                parts[std::string(ToString(static_cast<BodyPart>(i)))] = {
                    { "health", part.current }, { "bleeding", BleedingName(part.bleeding) },
                    { "bleedingTime", part.bleedingTime }, { "fractured", part.fractured } };
            }
            return { { "parts", parts },
                     { "dead", body.dead },
                     { "causeOfDeath", DamageName(body.causeOfDeath) },
                     { "fatalPart", std::string(ToString(body.fatalPart)) },
                     { "hits", body.hits },
                     { "lastHitPart", std::string(ToString(body.lastHitPart)) },
                     { "random", body.randomState } };
        }

        SavedBody ToBody(const Json& json)
        {
            SavedBody body;
            const Json& parts = json.at("parts");
            for (std::size_t i = 0; i < BodyPartCount; ++i)
            {
                const Json& part = parts.at(std::string(ToString(static_cast<BodyPart>(i))));
                body.parts[i] = { part.at("health").get<float>(), ToBleeding(part.value("bleeding", std::string("none"))),
                                  part.value("bleedingTime", 0.0f), part.value("fractured", false) };
            }
            body.dead = json.value("dead", false);
            body.causeOfDeath = ToDamage(json.value("causeOfDeath", std::string("bullet")));
            body.fatalPart = ToPart(json.value("fatalPart", std::string("thorax")));
            body.hits = json.value("hits", 0u);
            body.lastHitPart = ToPart(json.value("lastHitPart", std::string("thorax")));
            body.randomState = json.value("random", 0u);
            return body;
        }

        Json FirearmJson(const SavedFirearm& firearm)
        {
            return { { "held", firearm.held }, { "magazine", firearm.magazine }, { "chambered", firearm.chambered } };
        }

        SavedFirearm ToFirearm(const Json& json)
        {
            return { json.value("held", false), json.value("magazine", 0), json.value("chambered", false) };
        }

        Json RagdollJson(const SavedRagdoll& ragdoll)
        {
            Json points = Json::array();
            for (const Vector3& point : ragdoll.points)
            {
                points.push_back(Vec(point));
            }
            Json pose = Json::array();
            for (const BoneTransform& bone : ragdoll.pose)
            {
                pose.push_back({ Vec(bone.translation), Json::array({ bone.rotation.x, bone.rotation.y, bone.rotation.z, bone.rotation.w }),
                                 Vec(bone.scale) });
            }
            const Matrix& m = ragdoll.modelToWorld;
            return { { "points", points },
                     { "pose", pose },
                     { "modelToWorld", Json::array({ m.m0, m.m1, m.m2, m.m3, m.m4, m.m5, m.m6, m.m7, m.m8, m.m9, m.m10, m.m11, m.m12,
                                                     m.m13, m.m14, m.m15 }) } };
        }

        SavedRagdoll ToRagdoll(const Json& json)
        {
            SavedRagdoll ragdoll;
            for (const Json& point : json.at("points"))
            {
                ragdoll.points.push_back(ToVec(point));
            }
            for (const Json& bone : json.at("pose"))
            {
                const Json& q = bone.at(1);
                ragdoll.pose.push_back({ ToVec(bone.at(0)), { q.at(0).get<float>(), q.at(1).get<float>(), q.at(2).get<float>(), q.at(3).get<float>() },
                                         ToVec(bone.at(2)) });
            }
            const Json& m = json.at("modelToWorld");
            if (m.size() != 16)
            {
                throw std::runtime_error("a body's modelToWorld needs 16 numbers");
            }
            float values[16];
            for (std::size_t i = 0; i < 16; ++i)
            {
                values[i] = m.at(i).get<float>();
            }
            ragdoll.modelToWorld = { values[0], values[4], values[8],  values[12], values[1], values[5], values[9],  values[13],
                                     values[2], values[6], values[10], values[14], values[3], values[7], values[11], values[15] };
            return ragdoll;
        }
    }

    SaveGame CaptureSave(const World& world, EntityID player, const ItemDefinitions& items)
    {
        SaveGame save;
        save.playedSeconds = world.GetSimulationTime();

        // The player.
        if (const Transform* transform = world.Transforms().Get(player))
        {
            save.player.position = transform->position;
        }
        if (const PlayerController* controller = world.Players().Get(player))
        {
            save.player.yaw = controller->yaw;
            save.player.pitch = controller->pitch;
            save.player.crouched = controller->crouchBlend > 0.5f;
        }
        if (const BodyHealth* health = world.BodyHealths().Get(player))
        {
            save.player.body = Save(*health);
        }
        if (const Needs* needs = world.NeedsStore().Get(player))
        {
            save.player.needs = *needs;
        }
        if (const Inventory* inventory = world.Inventories().Get(player))
        {
            save.player.inventory = Save(items, *inventory);
        }
        save.player.firearm = Save(world.Firearms().Get(player));

        // Everyone else, the doors and the containers, by name.
        world.StableIds().ForEach([&](EntityID entity, const StableId& name) {
            if (const Door* door = world.Doors().Get(entity))
            {
                save.doors.push_back({ name.id, door->open, door->angle });
            }
            if (const Container* container = world.Containers().Get(entity))
            {
                save.containers.push_back({ name.id, container->searched, Save(items, container->contents) });
            }
            if (world.Characters().Has(entity) && entity != player)
            {
                SavedCharacter character;
                character.id = name.id;
                character.position = world.Transforms().Get(entity)->position;
                character.yaw = world.Characters().Get(entity)->yaw;
                if (const BodyHealth* health = world.BodyHealths().Get(entity))
                {
                    character.body = Save(*health);
                }
                if (const Inventory* inventory = world.Inventories().Get(entity))
                {
                    character.inventory = Save(items, *inventory);
                }
                character.firearm = Save(world.Firearms().Get(entity));
                if (const Ragdoll* ragdoll = world.Ragdolls().Get(entity))
                {
                    character.ragdoll = SavedRagdoll{ ragdoll->points, ragdoll->pose, ragdoll->modelToWorld };
                }
                save.characters.push_back(std::move(character));
            }
        });

        // Everything lying about.
        world.ItemPickups().ForEach([&](EntityID entity, const ItemPickup& pickup) {
            const Transform* transform = world.Transforms().Get(entity);
            const SavedStack stack = Save(items, pickup.stack);
            if (transform != nullptr && !stack.item.empty())
            {
                save.pickups.push_back({ stack, pickup.loadedRounds, transform->position, transform->rotation });
            }
        });
        return save;
    }

    std::vector<std::string> ApplySave(World& world, EntityID player, const SaveGame& save, const ItemDefinitions& items)
    {
        std::vector<std::string> warnings;

        // The player, as they were (and nothing in hand, nothing under way).
        if (Transform* transform = world.Transforms().Get(player))
        {
            transform->position = save.player.position;
        }
        if (PlayerController* controller = world.Players().Get(player))
        {
            PlayerController fresh;
            fresh.yaw = save.player.yaw;
            fresh.pitch = save.player.pitch;
            fresh.previousPosition = save.player.position;
            fresh.crouchBlend = save.player.crouched ? 1.0f : 0.0f;
            fresh.previousCrouchBlend = fresh.crouchBlend;
            *controller = fresh;
        }
        if (CharacterBody* body = world.Characters().Get(player))
        {
            body->yaw = save.player.yaw + PI;
            body->previousYaw = body->yaw;
            body->previousPosition = save.player.position;
        }
        if (BodyHealth* health = world.BodyHealths().Get(player))
        {
            Load(save.player.body, *health);
            health->dead = false; // Saves are made alive
        }
        world.NeedsStore().Set(player, save.player.needs);
        if (Inventory* inventory = world.Inventories().Get(player))
        {
            *inventory = Load(items, save.player.inventory, inventory->slots.size(), warnings);
        }
        LoadFirearm(world, player, items, world.Inventories().Has(player) ? world.Inventories().Get(player)->weapon : InvalidItem,
                    save.player.firearm);
        world.ItemUses().Remove(player);
        world.Ragdolls().Remove(player);

        // Everything named, found by its name.
        std::unordered_map<std::string, EntityID> named;
        world.StableIds().ForEach([&](EntityID entity, const StableId& name) { named.emplace(name.id, entity); });
        const auto find = [&](const std::string& id, const char* what) {
            const auto found = named.find(id);
            if (found == named.end())
            {
                warnings.push_back(std::format("no {} \"{}\" in the region now (left as it is)", what, id));
                return InvalidEntity;
            }
            return found->second;
        };

        for (const SavedDoor& saved : save.doors)
        {
            const EntityID entity = find(saved.id, "door");
            Door* door = world.Doors().Get(entity);
            if (door == nullptr)
            {
                continue;
            }
            door->open = saved.open;
            door->angle = saved.angle;
            door->user = InvalidEntity;
            if (Transform* transform = world.Transforms().Get(entity))
            {
                transform->rotation.y = door->closedYaw + door->angle;
            }
        }
        for (const SavedContainer& saved : save.containers)
        {
            Container* container = world.Containers().Get(find(saved.id, "container"));
            if (container == nullptr)
            {
                continue;
            }
            container->searched = saved.searched;
            container->contents = Load(items, saved.contents, container->contents.size(), warnings);
        }
        for (const SavedCharacter& saved : save.characters)
        {
            const EntityID entity = find(saved.id, "character");
            CharacterBody* body = world.Characters().Get(entity);
            Transform* transform = world.Transforms().Get(entity);
            if (body == nullptr || transform == nullptr)
            {
                continue;
            }
            transform->position = saved.position;
            body->yaw = saved.yaw;
            body->previousYaw = saved.yaw;
            body->previousPosition = saved.position;
            body->hitsSeen = saved.body.hits; // Old wounds are not flinched at again
            if (BodyHealth* health = world.BodyHealths().Get(entity))
            {
                Load(saved.body, *health);
            }
            if (saved.inventory)
            {
                const Inventory* built = world.Inventories().Get(entity);
                world.Inventories().Set(entity, Load(items, *saved.inventory, built != nullptr ? built->slots.size() : 0, warnings));
            }
            const Inventory* inventory = world.Inventories().Get(entity);
            const ItemID weapon = inventory != nullptr ? inventory->weapon
                                  : world.Firearms().Has(entity) ? ItemIdFromName(world.Firearms().Get(entity)->definition.item)
                                                                 : InvalidItem;
            LoadFirearm(world, entity, items, weapon, saved.firearm);

            // What they had noticed of being hurt, so old wounds are not news.
            if (Brain* brain = world.Brains().Get(entity))
            {
                brain->hitsTaken = saved.body.hits;
                brain->home = brain->route.empty() ? saved.position : brain->home;
            }
            if (Perception* perception = world.Perceptions().Get(entity))
            {
                perception->hitsSeen = saved.body.hits;
            }
            if (NavAgent* agent = world.NavAgents().Get(entity))
            {
                agent->hasDestination = false;
                agent->path.clear();
                agent->velocity = { 0.0f, 0.0f, 0.0f };
            }
            if (saved.body.dead)
            {
                // Lying where they fell: still, already let go of their rifle.
                if (Brain* brain = world.Brains().Get(entity))
                {
                    brain->state = BrainState::Dead;
                }
                if (saved.ragdoll && !saved.ragdoll->points.empty())
                {
                    Ragdoll ragdoll;
                    ragdoll.points = saved.ragdoll->points;
                    ragdoll.previous = ragdoll.points;
                    ragdoll.drawFrom = ragdoll.points;
                    ragdoll.pose = saved.ragdoll->pose;
                    ragdoll.modelToWorld = saved.ragdoll->modelToWorld;
                    ragdoll.asleep = true;
                    ragdoll.thuds = 1000; // Long since quiet
                    world.Ragdolls().Set(entity, std::move(ragdoll));
                }
            }
        }

        // What lies about: as the save has it, and only that.
        std::vector<EntityID> lying;
        world.ItemPickups().ForEach([&](EntityID entity, const ItemPickup&) { lying.push_back(entity); });
        for (const EntityID entity : lying)
        {
            RemovePickup(world, entity);
        }
        for (const SavedPickup& saved : save.pickups)
        {
            const ItemStack stack = Load(items, saved.stack, warnings);
            if (stack.item != InvalidItem)
            {
                DropItem(world, saved.position, saved.rotation, stack, saved.loadedRounds);
            }
        }
        return warnings;
    }

    std::string SaveToJson(const SaveGame& save)
    {
        Json json;
        json["version"] = save.version;
        json["region"] = save.region;
        json["place"] = save.place;
        json["playedSeconds"] = save.playedSeconds;

        const SavedPlayer& player = save.player;
        json["player"] = { { "position", Vec(player.position) },
                           { "yaw", player.yaw },
                           { "pitch", player.pitch },
                           { "crouched", player.crouched },
                           { "body", BodyJson(player.body) },
                           { "energy", player.needs.energy },
                           { "hydration", player.needs.hydration },
                           { "inventory", InventoryJson(player.inventory) },
                           { "firearm", FirearmJson(player.firearm) } };

        Json characters = Json::array();
        for (const SavedCharacter& character : save.characters)
        {
            Json entry = { { "id", character.id },
                           { "position", Vec(character.position) },
                           { "yaw", character.yaw },
                           { "body", BodyJson(character.body) },
                           { "firearm", FirearmJson(character.firearm) } };
            if (character.inventory)
            {
                entry["inventory"] = InventoryJson(*character.inventory);
            }
            if (character.ragdoll)
            {
                entry["ragdoll"] = RagdollJson(*character.ragdoll);
            }
            characters.push_back(std::move(entry));
        }
        json["characters"] = std::move(characters);

        Json doors = Json::array();
        for (const SavedDoor& door : save.doors)
        {
            doors.push_back({ { "id", door.id }, { "open", door.open }, { "angle", door.angle } });
        }
        json["doors"] = std::move(doors);

        Json containers = Json::array();
        for (const SavedContainer& container : save.containers)
        {
            containers.push_back({ { "id", container.id }, { "searched", container.searched }, { "contents", StacksJson(container.contents) } });
        }
        json["containers"] = std::move(containers);

        Json pickups = Json::array();
        for (const SavedPickup& pickup : save.pickups)
        {
            pickups.push_back({ { "item", pickup.stack.item },
                                { "quantity", pickup.stack.quantity },
                                { "loadedRounds", pickup.loadedRounds },
                                { "position", Vec(pickup.position) },
                                { "rotation", Vec(pickup.rotation) } });
        }
        json["pickups"] = std::move(pickups);
        return json.dump(1, '\t');
    }

    std::optional<SaveGame> SaveFromJson(std::string_view text, std::string& error)
    {
        const Json json = Json::parse(text, nullptr, false);
        if (json.is_discarded() || !json.is_object())
        {
            error = "not a save (it is not JSON)";
            return std::nullopt;
        }
        try
        {
            SaveGame save;
            save.version = json.at("version").get<int>();
            if (save.version != SaveVersion)
            {
                error = std::format("made by another version of the game (save version {}, this game reads {})", save.version, SaveVersion);
                return std::nullopt;
            }
            save.region = json.at("region").get<std::string>();
            save.place = json.value("place", std::string());
            save.playedSeconds = json.value("playedSeconds", 0.0);

            const Json& player = json.at("player");
            save.player.position = ToVec(player.at("position"));
            save.player.yaw = player.at("yaw").get<float>();
            save.player.pitch = player.value("pitch", 0.0f);
            save.player.crouched = player.value("crouched", false);
            save.player.body = ToBody(player.at("body"));
            save.player.needs = { player.value("energy", 100.0f), player.value("hydration", 100.0f) };
            save.player.inventory = ToInventory(player.at("inventory"));
            save.player.firearm = ToFirearm(player.at("firearm"));

            for (const Json& entry : json.value("characters", Json::array()))
            {
                SavedCharacter character;
                character.id = entry.at("id").get<std::string>();
                character.position = ToVec(entry.at("position"));
                character.yaw = entry.value("yaw", 0.0f);
                character.body = ToBody(entry.at("body"));
                character.firearm = ToFirearm(entry.at("firearm"));
                if (entry.contains("inventory"))
                {
                    character.inventory = ToInventory(entry.at("inventory"));
                }
                if (entry.contains("ragdoll"))
                {
                    character.ragdoll = ToRagdoll(entry.at("ragdoll"));
                }
                save.characters.push_back(std::move(character));
            }
            for (const Json& entry : json.value("doors", Json::array()))
            {
                save.doors.push_back({ entry.at("id").get<std::string>(), entry.value("open", false), entry.value("angle", 0.0f) });
            }
            for (const Json& entry : json.value("containers", Json::array()))
            {
                save.containers.push_back({ entry.at("id").get<std::string>(), entry.value("searched", false), ToStacks(entry.at("contents")) });
            }
            for (const Json& entry : json.value("pickups", Json::array()))
            {
                save.pickups.push_back({ { entry.at("item").get<std::string>(), entry.value("quantity", 1) },
                                         entry.value("loadedRounds", 0),
                                         ToVec(entry.at("position")),
                                         ToVec(entry.at("rotation")) });
            }
            return save;
        }
        catch (const std::exception& problem)
        {
            error = std::string("not a save this game can read: ") + problem.what();
            return std::nullopt;
        }
    }

    bool WriteSaveFile(const std::filesystem::path& file, const SaveGame& save, std::string& error)
    {
        std::error_code code;
        if (file.has_parent_path())
        {
            std::filesystem::create_directories(file.parent_path(), code);
        }
        std::filesystem::path temporary = file;
        temporary += ".tmp";
        {
            std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
            out << SaveToJson(save);
            out.flush();
            if (!out)
            {
                error = "could not write " + temporary.string();
                return false;
            }
        }
        std::filesystem::rename(temporary, file, code); // Replaces the old save in one step
        if (code)
        {
            error = std::format("could not replace {}: {}", file.string(), code.message());
            return false;
        }
        return true;
    }

    std::optional<SaveGame> ReadSaveFile(const std::filesystem::path& file, std::string& error)
    {
        std::ifstream in(file, std::ios::binary);
        if (!in)
        {
            error = "no save at " + file.string();
            return std::nullopt;
        }
        const std::string text{ std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
        return SaveFromJson(text, error);
    }
}
