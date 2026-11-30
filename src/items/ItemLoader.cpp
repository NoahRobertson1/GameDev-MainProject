#include "items/ItemLoader.h"

#include "core/JsonReader.h"
#include "world/Components.h"

#include <unordered_set>

namespace game
{
    namespace
    {
        using namespace datafile;

        std::optional<ItemKind> KindFromName(std::string_view name)
        {
            if (name == "ammunition") return ItemKind::Ammunition;
            if (name == "weapon") return ItemKind::Weapon;
            if (name == "medical") return ItemKind::Medical;
            if (name == "food") return ItemKind::Food;
            if (name == "document") return ItemKind::Document;
            if (name == "attachment") return ItemKind::Attachment;
            return std::nullopt;
        }

        ItemDefinition ReadItem(const Json& value, const std::string& path, Context& context)
        {
            ObjectReader reader(value, path, context);
            ItemDefinition item;
            item.key = reader.String("key", {}, true);
            item.id = ItemIdFromName(item.key);
            item.name = reader.String("name", {}, true);
            item.description = reader.String("description");
            const std::string kind = reader.String("kind", {}, true);
            if (const std::optional<ItemKind> known = KindFromName(kind))
            {
                item.kind = *known;
            }
            else if (!context.Failed())
            {
                context.Fail(Join(path, "kind"), "expected \"ammunition\", \"weapon\", \"medical\", \"food\", \"document\" or \"attachment\"");
            }
            item.stackSize = reader.Integer("stackSize", item.stackSize);
            item.model = reader.String("model");
            item.modelScale = reader.Number("modelScale", item.modelScale);
            item.parts = reader.Strings("parts");
            item.useTime = reader.Number("useTime", item.useTime);
            item.stopsLightBleeding = reader.Boolean("stopsLightBleeding", item.stopsLightBleeding);
            item.stopsHeavyBleeding = reader.Boolean("stopsHeavyBleeding", item.stopsHeavyBleeding);
            item.setsFracture = reader.Boolean("setsFracture", item.setsFracture);
            item.heals = reader.Number("heals", item.heals);
            item.energy = reader.Number("energy", item.energy);
            item.hydration = reader.Number("hydration", item.hydration);
            item.ammunition = reader.String("ammunition");
            item.text = reader.String("text");
            if (!context.Failed() && item.key.empty())
            {
                context.Fail(Join(path, "key"), "must not be empty");
            }
            if (!context.Failed() && item.stackSize < 1)
            {
                context.Fail(Join(path, "stackSize"), "must be at least 1");
            }
            if (!context.Failed() && (item.useTime < 0.0f || item.heals < 0.0f || item.modelScale <= 0.0f))
            {
                context.Fail(path, "useTime and heals must not be negative, and modelScale must be positive");
            }
            return item;
        }
    }

    std::optional<ItemDefinitions> ParseItemDefinitions(std::string_view json, std::string_view fileName, LoadMessages& messages)
    {
        Context context{ messages, std::string(fileName) };
        const std::optional<Json> document = Parse(json, context);
        if (!document)
        {
            return std::nullopt;
        }
        ItemDefinitions definitions;
        {
            ObjectReader reader(*document, "", context);
            reader.ForEach("items", [&](const Json& element, const std::string& elementPath) {
                definitions.items.push_back(ReadItem(element, elementPath, context));
            }, true);
            if (const Json* inventory = reader.Find("inventory"))
            {
                ObjectReader carried(*inventory, "inventory", context);
                definitions.inventory.slots = carried.Integer("slots", definitions.inventory.slots);
                definitions.inventory.weapon = carried.String("weapon");
                carried.ForEach("start", [&](const Json& element, const std::string& elementPath) {
                    if (!element.is_array() || element.size() != 2 || !element[0].is_string() || !element[1].is_number_integer() ||
                        element[1].get<int>() < 1)
                    {
                        context.Fail(elementPath, "expected [\"item key\", quantity]");
                        return;
                    }
                    definitions.inventory.start.emplace_back(element[0].get<std::string>(), element[1].get<int>());
                });
            }
        }
        std::unordered_set<ItemID> ids;
        for (std::size_t i = 0; i < definitions.items.size() && !context.Failed(); ++i)
        {
            const ItemDefinition& item = definitions.items[i];
            if (!ids.insert(item.id).second)
            {
                context.Fail(Index("items", i) + ".key", "\"" + item.key + "\" is used twice");
            }
        }
        for (std::size_t i = 0; i < definitions.items.size() && !context.Failed(); ++i)
        {
            const ItemDefinition& item = definitions.items[i];
            // (A weapon that takes no rounds, a knife, names none.)
            if (item.kind == ItemKind::Weapon && !item.ammunition.empty() &&
                definitions.Find(ItemIdFromName(item.ammunition)) == nullptr)
            {
                context.Fail(Index("items", i) + ".ammunition", "expected the key of an ammunition item");
            }
        }

        // What the player starts with: things there are, in the slots there are.
        const InventoryDefinition& inventory = definitions.inventory;
        if (!context.Failed() && inventory.slots < 1)
        {
            context.Fail("inventory.slots", "must be at least 1");
        }
        if (!context.Failed() && !inventory.weapon.empty())
        {
            const ItemDefinition* weapon = definitions.Find(ItemIdFromName(inventory.weapon));
            if (weapon == nullptr || weapon->kind != ItemKind::Weapon)
            {
                context.Fail("inventory.weapon", "expected the key of a weapon item");
            }
        }
        int slotsNeeded = 0;
        for (std::size_t i = 0; i < inventory.start.size() && !context.Failed(); ++i)
        {
            const ItemDefinition* item = definitions.Find(ItemIdFromName(inventory.start[i].first));
            if (item == nullptr)
            {
                context.Fail(Index("inventory.start", i), "no item \"" + inventory.start[i].first + "\"");
                break;
            }
            slotsNeeded += (inventory.start[i].second + item->stackSize - 1) / item->stackSize;
        }
        if (!context.Failed() && slotsNeeded > inventory.slots)
        {
            context.Fail("inventory.start", "does not fit in the slots");
        }
        if (context.Failed())
        {
            return std::nullopt;
        }
        return definitions;
    }

    std::optional<ItemDefinitions> LoadItemDefinitions(const std::filesystem::path& dataRoot, std::string_view file,
                                                       LoadMessages& messages)
    {
        const std::optional<std::string> text = ReadFile(dataRoot / file);
        if (!text)
        {
            messages.error = std::string(file) + ": could not be read";
            return std::nullopt;
        }
        return ParseItemDefinitions(*text, file, messages);
    }
}
