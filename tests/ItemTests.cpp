#include "TestFramework.h"
#include "SampleRegion.h"

#include "ai/EnemyLoader.h"
#include "interaction/Interaction.h"
#include "combat/Firearms.h"
#include "items/Inventory.h"
#include "items/ItemLoader.h"
#include "items/Items.h"
#include "ui/InventoryScreen.h"
#include "world/CollisionWorld.h"
#include "world/EntityFactory.h"
#include "world/World.h"

#include <raymath.h>

#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace game
{
    TEST_CASE(ItemFileIsReadAndEveryItemHasAModel)
    {
        const auto& data = testdata::SampleRegion();
        LoadMessages messages;
        const std::optional<ItemDefinitions> items = LoadItemDefinitions(data.dataRoot, "items.json", messages);
        CHECK(items.has_value());
        CHECK(messages.warnings.empty());
        if (!items)
        {
            return;
        }
        for (const ItemDefinition& item : items->items)
        {
            CHECK(item.id == ItemIdFromName(item.key) && item.id != InvalidItem);
            CHECK(!item.name.empty() && item.stackSize >= 1);
            bool modelled = false;
            for (const ModelDefinition& model : data.catalogue.models)
            {
                if (model.name == item.model)
                {
                    modelled = true;
                    for (const std::string& level : model.levels)
                    {
                        CHECK(std::filesystem::exists(data.dataRoot.parent_path() / "assets" / level)); // Built where the catalogue says
                    }
                }
            }
            CHECK(modelled);
        }
        const ItemDefinition* rifle = items->Find(ItemIdFromName("k98k"));
        const ItemDefinition* bandage = items->Find(ItemIdFromName("bandage"));
        CHECK(rifle != nullptr && rifle->kind == ItemKind::Weapon && rifle->ammunition == "ammo_792");
        CHECK(items->inventory.slots >= 6 && items->inventory.weapon == "k98k"); // What the player carries
        CHECK(bandage != nullptr && bandage->kind == ItemKind::Medical && bandage->stopsLightBleeding && bandage->useTime > 0.0f);
        CHECK(StackName(*items, { ItemIdFromName("bandage"), 1 }) == "Bandage");
        CHECK(StackName(*items, { ItemIdFromName("bandage"), 3 }) == "Bandage (3)");
        CHECK(StacksText(*items, { { ItemIdFromName("bandage"), 2 }, { ItemIdFromName("splint"), 1 } }) == "Bandage (2), Splint");
    }

    TEST_CASE(ItemFileIsChecked)
    {
        LoadMessages twice;
        CHECK(!ParseItemDefinitions(R"({ "items": [ { "key": "a", "name": "A", "kind": "food" }, { "key": "a", "name": "B", "kind": "food" } ] })",
                                    "items.json", twice));
        LoadMessages kind;
        CHECK(!ParseItemDefinitions(R"({ "items": [ { "key": "a", "name": "A", "kind": "hat" } ] })", "items.json", kind));
        LoadMessages stack;
        CHECK(!ParseItemDefinitions(R"({ "items": [ { "key": "a", "name": "A", "kind": "food", "stackSize": 0 } ] })", "items.json", stack));
        LoadMessages ammunition;
        CHECK(!ParseItemDefinitions(R"({ "items": [ { "key": "gun", "name": "Gun", "kind": "weapon", "ammunition": "none" } ] })",
                                    "items.json", ammunition));
        LoadMessages unknownStart;
        CHECK(!ParseItemDefinitions(R"({ "inventory": { "start": [ [ "x", 1 ] ] }, "items": [ { "key": "a", "name": "A", "kind": "food" } ] })",
                                    "items.json", unknownStart));
        LoadMessages tooMuch;
        CHECK(!ParseItemDefinitions(R"({ "inventory": { "slots": 1, "start": [ [ "a", 2 ] ] },
                                         "items": [ { "key": "a", "name": "A", "kind": "food" } ] })", "items.json", tooMuch));
        LoadMessages notAWeapon;
        CHECK(!ParseItemDefinitions(R"({ "inventory": { "weapon": "a" }, "items": [ { "key": "a", "name": "A", "kind": "food" } ] })",
                                    "items.json", notAWeapon));
        LoadMessages fine;
        CHECK(ParseItemDefinitions(R"({ "items": [ { "key": "r", "name": "R", "kind": "ammunition", "stackSize": 30 },
                                                   { "key": "gun", "name": "Gun", "kind": "weapon", "ammunition": "r" } ] })",
                                   "items.json", fine).has_value());
    }

    TEST_CASE(ItemsLyingAboutAreAimedAtButNotThroughWallsOrFromAfar)
    {
        ItemDefinitions items;
        items.items.push_back({ .key = "bandage", .id = ItemIdFromName("bandage"), .name = "Bandage", .kind = ItemKind::Medical });
        World world;
        const EntityID bandage = CreateItemPickup(world, { 0.0f, 0.0f, -1.0f }, { ItemIdFromName("bandage"), 2 });
        CollisionWorld collision;
        collision.SetGround([](float, float) { return 0.0f; });
        collision.Rebuild(world);

        // Standing over it, looking down at it: within reach.
        const Vector3 eye{ 0.0f, 1.6f, 0.0f };
        const Vector3 down = Vector3Normalize({ 0.0f, -1.5f, -1.0f });
        CHECK(FindInteractionTarget(world, collision, eye, down) == bandage);
        CHECK(InteractionPrompt(world, bandage, &items) == "Take Bandage (2)");

        // Looking past it, or from too far off.
        CHECK(FindInteractionTarget(world, collision, eye, { 0.0f, 0.0f, -1.0f }) == InvalidEntity);
        CHECK(FindInteractionTarget(world, collision, { 0.0f, 1.6f, 1.5f }, Vector3Normalize({ 0.0f, -1.6f, -2.5f })) == InvalidEntity);

        // Behind a wall.
        const EntityID wall = world.CreateEntity();
        world.Transforms().Set(wall, Transform{ { 0.0f, 1.0f, -0.4f } });
        world.Colliders().Set(wall, Collider{ ColliderShape::Box, { 2.0f, 2.0f, 0.1f } });
        collision.Rebuild(world);
        CHECK(FindInteractionTarget(world, collision, eye, down) != bandage);
    }

    namespace
    {
        // A small set of items, and someone with five slots and a rifle in their hands.
        ItemDefinitions TestItems()
        {
            ItemDefinitions items;
            items.items.push_back({ .key = "rounds", .id = ItemIdFromName("rounds"), .name = "Rounds", .kind = ItemKind::Ammunition,
                                    .stackSize = 30 });
            items.items.push_back({ .key = "rifle", .id = ItemIdFromName("rifle"), .name = "Rifle", .kind = ItemKind::Weapon,
                                    .model = "k98k", .parts = { "k98k_bolt", "k98k_sleeve" }, .ammunition = "rounds" });
            items.items.push_back({ .key = "bandage", .id = ItemIdFromName("bandage"), .name = "Bandage", .kind = ItemKind::Medical,
                                    .stackSize = 4 });
            items.inventory.slots = 5;
            items.inventory.weapon = "rifle";
            items.inventory.start = { { "rounds", 45 } };
            FirearmDefinition rifle;
            rifle.item = "rifle";
            CHECK(LinkWeapons(items, std::span<const FirearmDefinition>(&rifle, 1)).empty());
            return items;
        }

        EntityID AddCarrier(World& world, const ItemDefinitions& items)
        {
            const EntityID carrier = CreatePlayer(world, { 0.0f, 0.0f, 0.0f }, 0.0f);
            world.Inventories().Set(carrier, MakeStartingInventory(items));
            world.Firearms().Set(carrier, MakeFirearm(*items.Find(ItemIdFromName("rifle"))->firearm, 0));
            return carrier;
        }
    }

    TEST_CASE(InventoriesStackFillSlotsAndGiveBack)
    {
        const ItemDefinitions items = TestItems();
        Inventory inventory = MakeStartingInventory(items);
        const ItemID rounds = ItemIdFromName("rounds");
        const ItemID bandage = ItemIdFromName("bandage");
        CHECK(inventory.slots.size() == 5 && inventory.weapon == ItemIdFromName("rifle"));
        CHECK(CountItem(inventory, rounds) == 45 && EmptySlots(inventory) == 3); // 30 + 15

        // Topped up before a new slot is used; the rest that does not fit is handed back.
        CHECK(AddToInventory(inventory, items, { rounds, 10 }) == 0);
        CHECK(EmptySlots(inventory) == 3 && CountItem(inventory, rounds) == 55);
        CHECK(AddToInventory(inventory, items, { bandage, 13 }) == 1); // 4 + 4 + 4 in the three free slots
        CHECK(EmptySlots(inventory) == 0 && CountItem(inventory, bandage) == 12);
        CHECK(AddToInventory(inventory, items, { ItemIdFromName("nothing"), 2 }) == 2);

        // Taken from the smallest stack first; an emptied slot is free again.
        CHECK(TakeFromInventory(inventory, rounds, 25) == 25);
        CHECK(CountItem(inventory, rounds) == 30 && EmptySlots(inventory) == 1);
        CHECK(TakeFromInventory(inventory, rounds, 100) == 30 && EmptySlots(inventory) == 2);
    }

    TEST_CASE(PickingUpTakesWhatFitsAndSwapsRifles)
    {
        const ItemDefinitions items = TestItems();
        World world;
        const EntityID carrier = AddCarrier(world, items);
        Inventory& inventory = *world.Inventories().Get(carrier);

        // Bandages: all of them, into the inventory, and gone from the ground.
        const EntityID bandages = DropItem(world, { 1.0f, 0.0f, 0.0f }, {}, { ItemIdFromName("bandage"), 3 });
        CHECK(PickUp(world, carrier, bandages, items) == "Took Bandage (3).");
        CHECK(!world.ItemPickups().Has(bandages) && CountItem(inventory, ItemIdFromName("bandage")) == 3);

        // More than fits: the rest stays lying there.
        const EntityID many = DropItem(world, { 1.0f, 0.0f, 0.0f }, {}, { ItemIdFromName("bandage"), 10 });
        CHECK(PickUp(world, carrier, many, items) == "Took Bandage (9): no room for the rest."); // 1 topping up, then 4 + 4
        CHECK(world.ItemPickups().Has(many) && world.ItemPickups().Get(many)->stack.quantity == 1);
        CHECK(EmptySlots(inventory) == 0 && CountItem(inventory, ItemIdFromName("bandage")) == 12);
        const EntityID more = DropItem(world, { 1.0f, 0.0f, 0.0f }, {}, { ItemIdFromName("bandage"), 1 });
        CHECK(PickUp(world, carrier, more, items) == "No room for the Bandage.");
        CHECK(world.ItemPickups().Get(more)->stack.quantity == 1);

        // A rifle on the ground (drawn with its bolt and sleeve) with two rounds in it: into the hands,
        // and the one held (full) laid down in its place.
        const EntityID found = DropItem(world, { 2.0f, 0.0f, 0.0f }, {}, { ItemIdFromName("rifle"), 1 }, 2);
        PrepareItems(world, items);
        CHECK(world.ItemPickups().Get(found)->parts.size() == 2);
        const std::vector<EntityID> parts = world.ItemPickups().Get(found)->parts;
        const Firearm before = *world.Firearms().Get(carrier);
        PickUp(world, carrier, found, items);
        const Firearm& after = *world.Firearms().Get(carrier);
        CHECK(after.chambered && after.magazine == 1);
        CHECK(!world.ItemPickups().Has(found) && !world.Transforms().Has(parts[0]) && !world.Transforms().Has(parts[1]));
        int left = 0;
        world.ItemPickups().ForEach([&](EntityID, const ItemPickup& pickup) {
            if (pickup.stack.item == ItemIdFromName("rifle"))
            {
                ++left;
                CHECK(pickup.loadedRounds == before.magazine + 1);
            }
        });
        CHECK(left == 1);
    }

    TEST_CASE(WeaponsAreLinkedToTheirFirearms)
    {
        ItemDefinitions items = TestItems();
        CHECK(items.Find(ItemIdFromName("rifle"))->firearm.has_value());
        CHECK(!items.Find(ItemIdFromName("bandage"))->firearm.has_value());
        CHECK(LinkWeapons(items, {}) == std::vector<std::string>{ "rifle" }); // None to link it to
    }

    TEST_CASE(StacksMoveBetweenSlots)
    {
        const ItemDefinitions items = TestItems();
        Inventory inventory = MakeStartingInventory(items); // 30 and 15 rounds, then three empty slots
        const ItemID rounds = ItemIdFromName("rounds");
        const ItemID bandage = ItemIdFromName("bandage");

        // Into an empty slot, and onto something else: they change places.
        CHECK(MoveInInventory(inventory, items, 1, 4));
        CHECK(inventory.slots[1].item == InvalidItem && inventory.slots[4].quantity == 15);
        inventory.slots[2] = { bandage, 3 };
        CHECK(MoveInInventory(inventory, items, 2, 4));
        CHECK(inventory.slots[2].quantity == 15 && inventory.slots[4].item == bandage);

        // Onto the same item: topped up, the rest left behind; a full stack takes no more.
        inventory.slots[3] = { rounds, 20 };
        CHECK(MoveInInventory(inventory, items, 2, 3)); // 15 onto 20: 30, and 5 left
        CHECK(inventory.slots[3].quantity == 30 && inventory.slots[2].quantity == 5);
        CHECK(MoveInInventory(inventory, items, 2, 0) == false); // Onto 30 of 30
        CHECK(inventory.slots[2].quantity == 5 && inventory.slots[0].quantity == 30);
        inventory.slots[1] = { bandage, 1 };
        CHECK(MoveInInventory(inventory, items, 1, 4)); // 1 onto 3: all of it
        CHECK(inventory.slots[1].item == InvalidItem && inventory.slots[4].quantity == 4);
        CHECK(CountItem(inventory, rounds) == 65);

        // Nothing to move, or nowhere to move it.
        CHECK(MoveInInventory(inventory, items, 1, 2) == false);
        CHECK(MoveInInventory(inventory, items, 0, 0) == false);
        CHECK(MoveInInventory(inventory, items, 0, 9) == false);
    }

    TEST_CASE(DroppingLaysThingsDownToPickUpAgain)
    {
        const ItemDefinitions items = TestItems();
        World world;
        const EntityID carrier = AddCarrier(world, items);
        Inventory& inventory = *world.Inventories().Get(carrier);

        // A stack: out of its slot, onto the ground where asked.
        const ItemStack dropped = DropFromInventory(world, carrier, 1, { 1.0f, 0.5f, 2.0f }, 0.3f);
        CHECK(dropped.item == ItemIdFromName("rounds") && dropped.quantity == 15);
        CHECK(inventory.slots[1].item == InvalidItem && CountItem(inventory, ItemIdFromName("rounds")) == 30);
        EntityID lying = InvalidEntity;
        world.ItemPickups().ForEach([&](EntityID entity, const ItemPickup& pickup) {
            if (pickup.stack.item == ItemIdFromName("rounds"))
            {
                lying = entity;
            }
        });
        CHECK(lying != InvalidEntity && world.ItemPickups().Get(lying)->stack.quantity == 15);
        CHECK(Vector3Distance(world.Transforms().Get(lying)->position, { 1.0f, 0.5f, 2.0f }) < 1e-4f);
        CHECK(DropFromInventory(world, carrier, 1, {}, 0.0f).item == InvalidItem); // Already empty
        CHECK(PickUp(world, carrier, lying, items) == "Took Rounds (15).");

        // The weapon: put down with its rounds in it, and the hands empty...
        Firearm& firearm = *world.Firearms().Get(carrier);
        firearm.magazine = 3;
        firearm.chambered = false;
        const EntityID rifle = LayDownWeapon(world, carrier, { 0.0f, 0.0f, 1.0f }, 0.0f);
        CHECK(rifle != InvalidEntity && world.ItemPickups().Get(rifle)->loadedRounds == 3);
        CHECK(!world.Firearms().Has(carrier) && inventory.weapon == InvalidItem);
        CHECK(world.Transforms().Get(rifle)->position.y > 0.0f); // On its side, above the ground
        CHECK(LayDownWeapon(world, carrier, {}, 0.0f) == InvalidEntity); // Nothing left to put down

        // ...and picked up again into them, nothing left behind.
        CHECK(PickUp(world, carrier, rifle, items) == "Took the Rifle (3 rounds in it).");
        CHECK(world.Firearms().Has(carrier) && inventory.weapon == ItemIdFromName("rifle"));
        CHECK(world.Firearms().Get(carrier)->chambered && world.Firearms().Get(carrier)->magazine == 2);
        CHECK(world.ItemPickups().Size() == 0);
    }

    TEST_CASE(InventoryScreenMovesDropsAndReads)
    {
        ItemDefinitions items = TestItems();
        items.items.push_back({ .key = "note", .id = ItemIdFromName("note"), .name = "Note", .kind = ItemKind::Document, .text = "Hello" });
        Inventory inventory = MakeStartingInventory(items); // Rounds in slots 0 and 1
        inventory.slots[3] = { ItemIdFromName("note"), 1 };
        InventoryView view;
        view.inventory = &inventory;
        view.items = &items;
        const Vector2 screen{ 1280.0f, 720.0f };
        const InventoryLayout layout = InventoryScreen::Arrange(5, 0, screen);
        const auto middle = [](Rectangle box) { return Vector2{ box.x + box.width * 0.5f, box.y + box.height * 0.5f }; };
        CHECK(layout.slots.size() == 5);
        for (const Rectangle& column : layout.columns) // All on the screen
        {
            CHECK(column.x >= 0.0f && column.x + column.width <= screen.x && column.y >= 0.0f && column.y + column.height <= screen.y);
        }

        InventoryScreen inventoryScreen;
        CHECK(inventoryScreen.Update({}, view, screen).kind == InventoryRequest::Kind::None); // Closed: nothing
        inventoryScreen.Open();

        // A click chooses; a drag onto another slot moves.
        const auto press = [&](Vector2 at) { return inventoryScreen.Update({ .mouse = at, .clicked = true, .held = true }, view, screen); };
        const auto hold = [&](Vector2 at) { return inventoryScreen.Update({ .mouse = at, .held = true }, view, screen); };
        const auto release = [&](Vector2 at) { return inventoryScreen.Update({ .mouse = at, .released = true }, view, screen); };
        press(middle(layout.slots[1]));
        CHECK(release(middle(layout.slots[1])).kind == InventoryRequest::Kind::None);
        CHECK(inventoryScreen.Selected() == 1);
        press(middle(layout.slots[1]));
        hold(middle(layout.slots[4]));
        const InventoryRequest move = release(middle(layout.slots[4]));
        CHECK(move.kind == InventoryRequest::Kind::Move && move.from == 1 && move.to == 4);
        CHECK(inventoryScreen.Selected() == 4);

        // Dragged out into the clear, or the button: dropped. Let go between two slots, nothing happens.
        press(middle(layout.slots[0]));
        hold({ layout.slots[0].x + layout.slots[0].width + 2.0f, middle(layout.slots[0]).y });
        CHECK(release({ layout.slots[0].x + layout.slots[0].width + 2.0f, middle(layout.slots[0]).y }).kind == InventoryRequest::Kind::None);
        press(middle(layout.slots[0]));
        hold({ 5.0f, 5.0f });
        const InventoryRequest off = release({ 5.0f, 5.0f });
        CHECK(off.kind == InventoryRequest::Kind::Drop && off.from == 0);
        press(middle(layout.slots[0]));
        release(middle(layout.slots[0]));
        const InventoryRequest button = press(middle(layout.drop));
        CHECK(button.kind == InventoryRequest::Kind::Drop && button.from == 0);
        release(middle(layout.drop));
        press(middle(layout.weapon));
        release(middle(layout.weapon));
        CHECK(press(middle(layout.drop)).kind == InventoryRequest::Kind::DropWeapon);
        release(middle(layout.drop));

        // An empty slot chooses nothing; a document can be read, and put away.
        press(middle(layout.slots[2]));
        release(middle(layout.slots[2]));
        CHECK(inventoryScreen.Selected() == InventoryScreen::NoSlot);
        press(middle(layout.slots[3]));
        release(middle(layout.slots[3]));
        press(middle(layout.read));
        CHECK(inventoryScreen.Reading());
        release(middle(layout.read));
        CHECK(inventoryScreen.Update({ .back = true }, view, screen).kind == InventoryRequest::Kind::None);
        CHECK(!inventoryScreen.Reading() && inventoryScreen.IsOpen());

        // The help button shows what to do, and hides it again.
        press(middle(layout.help));
        release(middle(layout.help));
        CHECK(inventoryScreen.ShowingHelp());
        press(middle(layout.help));
        release(middle(layout.help));
        CHECK(!inventoryScreen.ShowingHelp());

        // Esc or the key asks to close.
        CHECK(inventoryScreen.Update({ .back = true }, view, screen).kind == InventoryRequest::Kind::Close);
        CHECK(inventoryScreen.Update({ .toggle = true }, view, screen).kind == InventoryRequest::Kind::Close);
    }

    TEST_CASE(InventorySlotsAreFiveAcrossAndScroll)
    {
        const Vector2 screen{ 1280.0f, 720.0f };
        const InventoryLayout top = InventoryScreen::Arrange(50, 6, screen);
        // Five across, ten rows, some of them seen; all of it on the screen, with something searched beside it.
        CHECK(top.rows == 10 && top.visibleRows >= 3 && top.visibleRows < 10 && top.scroll == 0);
        CHECK(top.slots.size() == 50 && top.slots[4].y == top.slots[0].y && top.slots[5].y > top.slots[0].y && top.slots[5].x == top.slots[0].x);
        for (const Rectangle& column : top.columns)
        {
            CHECK(column.x >= 0.0f && column.x + column.width <= screen.x && column.y >= 0.0f && column.y + column.height <= screen.y);
        }
        const int seen = top.visibleRows * 5;
        CHECK(top.slots[static_cast<std::size_t>(seen - 1)].width > 0.0f && top.slots[static_cast<std::size_t>(seen)].width == 0.0f);
        CHECK(top.slots[static_cast<std::size_t>(seen - 1)].y + top.slots[static_cast<std::size_t>(seen - 1)].height <= top.grid.y + top.grid.height + 0.5f);

        // A row down: the first row is gone and the next one is where it was. No further than the last row.
        const InventoryLayout down = InventoryScreen::Arrange(50, 0, screen, 1);
        CHECK(down.scroll == 1 && down.slots[0].width == 0.0f && down.slots[5].y == top.slots[0].y && down.slots[static_cast<std::size_t>(seen)].width > 0.0f);
        const InventoryLayout end = InventoryScreen::Arrange(50, 0, screen, 99);
        CHECK(end.scroll == 10 - end.visibleRows && end.slots[49].width > 0.0f);
        CHECK(InventoryScreen::Arrange(50, 0, screen, -3).scroll == 0);
        // Few enough to see them all: nothing to scroll.
        CHECK(InventoryScreen::Arrange(10, 0, screen, 2).scroll == 0);

        // The wheel scrolls, and a click then lands on the slot that is shown there.
        ItemDefinitions items;
        items.inventory.slots = 50;
        items.items.push_back({ .key = "note", .id = ItemIdFromName("note"), .name = "Note", .kind = ItemKind::Document, .text = "Hello" });
        Inventory inventory = MakeStartingInventory(items);
        inventory.slots[7] = { ItemIdFromName("note"), 1 };
        InventoryView view;
        view.inventory = &inventory;
        view.items = &items;
        InventoryScreen inventoryScreen;
        inventoryScreen.Open();
        inventoryScreen.Update({ .wheel = -1.0f }, view, screen);
        CHECK(inventoryScreen.Scroll() == 1);
        const Rectangle where = InventoryScreen::Arrange(50, 0, screen, 1).slots[7]; // Where slot 2 was
        inventoryScreen.Update({ .mouse = { where.x + 5.0f, where.y + 5.0f }, .clicked = true, .held = true }, view, screen);
        CHECK(inventoryScreen.Selected() == 7);
        inventoryScreen.Update({ .wheel = 5.0f }, view, screen);
        CHECK(inventoryScreen.Scroll() == 0);
    }

    TEST_CASE(StacksMoveBetweenInventoryAndContainer)
    {
        const ItemDefinitions items = TestItems();
        Inventory inventory = MakeStartingInventory(items); // 30 and 15 rounds, three empty slots
        std::vector<ItemStack> crate{ { ItemIdFromName("bandage"), 3 }, { ItemIdFromName("rounds"), 20 }, {} };

        // Dragged across: onto an empty slot, or swapped with something else.
        CHECK(MoveStack(crate, 0, inventory.slots, 2, items));
        CHECK(inventory.slots[2].item == ItemIdFromName("bandage") && crate[0].item == InvalidItem);
        CHECK(MoveStack(inventory.slots, 2, crate, 1, items));
        CHECK(crate[1].item == ItemIdFromName("bandage") && inventory.slots[2].quantity == 20);

        // Straight across: topping up first, the rest left where it was if it does not all fit.
        CHECK(TransferStack(inventory.slots, 2, crate, items) == 20); // Into the empty slots
        CHECK(inventory.slots[2].item == InvalidItem && CountItem(Inventory{ crate }, ItemIdFromName("rounds")) == 20);
        std::vector<ItemStack> full{ { ItemIdFromName("rounds"), 25 } };
        CHECK(TransferStack(inventory.slots, 1, full, items) == 5); // Tops up 25 to 30
        CHECK(inventory.slots[1].quantity == 10 && full[0].quantity == 30);
        CHECK(TransferStack(inventory.slots, 1, full, items) == 0);
        CHECK(TransferStack(inventory.slots, 4, crate, items) == 0); // An empty slot
    }

    TEST_CASE(ScavengersCarryRoundsAndThingsByChance)
    {
        const ItemDefinitions items = TestItems();
        const std::vector<CarriedItem> carried{ { .item = "bandage", .least = 1, .most = 3, .chance = 0.5f },
                                                { .item = "rounds", .least = 5, .most = 5, .chance = 1.0f } };
        std::uint32_t random = 12345u;
        int withBandages = 0;
        for (int i = 0; i < 200; ++i)
        {
            const Inventory inventory = MakeCarried(items, 4, ItemIdFromName("rifle"), 20, carried, random);
            CHECK(inventory.slots.size() == 4 && inventory.weapon == ItemIdFromName("rifle"));
            CHECK(CountItem(inventory, ItemIdFromName("rounds")) == 25); // Spare rounds and the five always carried
            const int bandages = CountItem(inventory, ItemIdFromName("bandage"));
            CHECK(bandages >= 0 && bandages <= 3);
            withBandages += bandages > 0 ? 1 : 0;
        }
        CHECK(withBandages > 70 && withBandages < 130); // About half

        // The rounds a holder's firearm uses come out of their inventory.
        World world;
        const EntityID holder = world.CreateEntity();
        world.Inventories().Set(holder, MakeCarried(items, 4, ItemIdFromName("rifle"), 12, {}, random));
        world.Firearms().Set(holder, MakeFirearm(*items.Find(ItemIdFromName("rifle"))->firearm, 0));
        LoadReserve(world, holder, items);
        CHECK(world.Firearms().Get(holder)->reserve == 12);
        world.Firearms().Get(holder)->reserve -= 5; // Loaded five
        SpendReserve(world, holder, items);
        CHECK(CountItem(*world.Inventories().Get(holder), ItemIdFromName("rounds")) == 7);
    }

    TEST_CASE(InventoryScreenSearchesBesideTheInventory)
    {
        const ItemDefinitions items = TestItems();
        Inventory inventory = MakeStartingInventory(items);
        std::vector<ItemStack> crate{ { ItemIdFromName("bandage"), 2 }, {}, {} };
        InventoryView view;
        view.inventory = &inventory;
        view.items = &items;
        view.loot = &crate;
        const Vector2 screen{ 1280.0f, 720.0f };
        const InventoryLayout layout = InventoryScreen::Arrange(5, 3, screen);
        CHECK(layout.loot.size() == 3 && layout.columns.size() == 4);
        for (const Rectangle& column : layout.columns)
        {
            CHECK(column.x >= 0.0f && column.x + column.width <= screen.x);
        }
        const auto middle = [](Rectangle box) { return Vector2{ box.x + box.width * 0.5f, box.y + box.height * 0.5f }; };
        InventoryScreen inventoryScreen;
        inventoryScreen.Open();
        const auto click = [&](Vector2 at, double time) {
            const InventoryRequest down = inventoryScreen.Update({ .mouse = at, .clicked = true, .held = true, .time = time }, view, screen);
            inventoryScreen.Update({ .mouse = at, .released = true, .time = time }, view, screen);
            return down;
        };

        // A drag from what is searched onto a slot; a double click, straight across.
        inventoryScreen.Update({ .mouse = middle(layout.loot[0]), .clicked = true, .held = true }, view, screen);
        inventoryScreen.Update({ .mouse = middle(layout.slots[3]), .held = true }, view, screen);
        const InventoryRequest move = inventoryScreen.Update({ .mouse = middle(layout.slots[3]), .released = true }, view, screen);
        CHECK(move.kind == InventoryRequest::Kind::Move && move.from == InventoryScreen::LootSlot && move.to == 3);
        CHECK(click(middle(layout.loot[0]), 10.0).kind == InventoryRequest::Kind::None);
        CHECK(inventoryScreen.Selected() == InventoryScreen::LootSlot);
        const InventoryRequest across = click(middle(layout.loot[0]), 10.2);
        CHECK(across.kind == InventoryRequest::Kind::Transfer && across.from == InventoryScreen::LootSlot);
        CHECK(click(middle(layout.slots[0]), 20.0).kind == InventoryRequest::Kind::None);
        CHECK(click(middle(layout.slots[0]), 21.0).kind == InventoryRequest::Kind::None); // Too slow for a double click

        // Not searching anything: no double clicks, and no fourth column.
        view.loot = nullptr;
        click(middle(layout.slots[0]), 30.0);
        CHECK(click(middle(layout.slots[0]), 30.1).kind == InventoryRequest::Kind::None);
        CHECK(InventoryScreen::Arrange(5, 0, screen).loot.empty());
    }

    TEST_CASE(WhatScavengersCarryIsRead)
    {
        // The game's: every item is one items.json knows.
        const auto& data = testdata::SampleRegion();
        LoadMessages messages;
        const std::optional<EnemyDefinitions> enemies = LoadEnemyDefinitions(data.dataRoot, "enemies.json", messages);
        const std::optional<ItemDefinitions> items = LoadItemDefinitions(data.dataRoot, "items.json", messages);
        CHECK(enemies && items && enemies->carried.slots >= 1 && !enemies->carried.items.empty());
        for (const CarriedItem& carried : enemies ? enemies->carried.items : std::vector<CarriedItem>{})
        {
            CHECK(items && items->Find(ItemIdFromName(carried.item)) != nullptr);
        }

        // A count or [least, most]; nonsense refused.
        const auto parse = [](const char* carried) {
            LoadMessages parsed;
            return ParseEnemyDefinitions(std::string(R"({ "perception": {}, "behaviour": {}, "carried": )") + carried + "}", "enemies.json",
                                         parsed);
        };
        const auto loaded = parse(R"({ "slots": 4, "items": [ { "item": "a", "count": 3 }, { "item": "b", "count": [ 1, 2 ], "chance": 0.5 } ] })");
        CHECK(loaded && loaded->carried.slots == 4 && loaded->carried.items.size() == 2);
        CHECK(loaded && loaded->carried.items[0].least == 3 && loaded->carried.items[0].most == 3 && loaded->carried.items[0].chance == 1.0f);
        CHECK(loaded && loaded->carried.items[1].least == 1 && loaded->carried.items[1].most == 2);
        CHECK(!parse(R"({ "items": [ { "item": "a", "count": [ 3, 1 ] } ] })"));
        CHECK(!parse(R"({ "items": [ { "item": "a", "chance": 2 } ] })"));
        CHECK(!parse(R"({ "items": [ { "count": 1 } ] })"));
        CHECK(!parse(R"({ "slots": 0 })"));
    }
}
