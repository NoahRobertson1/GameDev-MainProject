#pragma once

// Everything that can be picked up and carried: ammunition, weapons,
// medical supplies, food and drink, documents. Data only: data/items.json
// is read into these structs by src/items/ItemLoader. Times are seconds.

#include "data/CombatData.h"

#include <raylib.h>

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace game
{
    using ItemID = std::uint32_t; // The hash of an item's key (see ItemIdFromName)

    enum class ItemKind : std::uint8_t
    {
        Ammunition, // Rounds for a weapon
        Weapon,     // A firearm (the Karabiner 98k for now)
        Medical,    // Stops bleeding, sets fractures, heals
        Food,       // Eaten or drunk: energy and water
        Document,   // Something to read
        Attachment  // Fitted to a weapon: a sight, a suppressor
    };

    struct ItemDefinition
    {
        std::string key;         // Stable name, used in data files and saves ("bandage")
        ItemID id = 0;           // Its hash
        std::string name;        // Shown to the player ("Bandage")
        std::string description;
        ItemKind kind = ItemKind::Document;
        int stackSize = 1;       // As many as fit in one inventory slot

        // Lying in the world: a model from the asset catalogue, drawn this
        // much bigger than modelled.
        std::string model;
        float modelScale = 1.0f;
        std::vector<std::string> parts; // Further models drawn with it (a rifle's bolt and sleeve)
        BoundingBox bounds{ { -0.05f, 0.0f, -0.05f }, { 0.05f, 0.1f, 0.05f } }; // Its model's (measured when loaded)

        float useTime = 0.0f;    // Seconds it takes (medical supplies, food): the hands are busy

        // Medical
        bool stopsLightBleeding = false;
        bool stopsHeavyBleeding = false;
        bool setsFracture = false;
        float heals = 0.0f;      // Health given back, spread over the hurt parts

        // Food and drink
        float energy = 0.0f;     // Percentage points of energy (0..100)...
        float hydration = 0.0f;  // ...and of water

        // Weapons: the ammunition they take (an item key), and how they
        // handle in the hands (weapons.json's, linked once both are loaded:
        // see LinkWeapons).
        std::string ammunition;
        std::optional<FirearmDefinition> firearm;

        // Attachments: which one it is (weapons.json's "attachments", linked
        // with the weapons).
        std::optional<AttachmentKind> attachment;

        // Documents
        std::string text;
    };

    // Something someone may be carrying: between `least` and `most` of an
    // item (its key), with this chance (0..1) of having any at all.
    struct CarriedItem
    {
        std::string item;
        int least = 1;
        int most = 1;
        float chance = 1.0f;
    };

    // What the player carries: how many inventory slots (each holds one
    // stack), and what they start with.
    struct InventoryDefinition
    {
        int slots = 10;
        std::string weapon;                                 // In their hands (an item key; its rifle loaded)
        std::vector<std::pair<std::string, int>> start;     // Item keys and how many
    };

    struct ItemDefinitions
    {
        std::vector<ItemDefinition> items;
        InventoryDefinition inventory;
        AttachmentSet attachments; // weapons.json's (see LinkCombat), so whoever has the items can fit them

        const ItemDefinition* Find(ItemID id) const
        {
            for (const ItemDefinition& item : items)
            {
                if (item.id == id)
                {
                    return &item;
                }
            }
            return nullptr;
        }
    };
}
