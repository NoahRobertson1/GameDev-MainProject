#include "TestFramework.h"
#include "SampleRegion.h"

#include "health/BodyHealth.h"
#include "health/HealthLoader.h"
#include "health/Needs.h"
#include "items/Inventory.h"
#include "items/ItemLoader.h"
#include "items/ItemUse.h"
#include "ui/InventoryScreen.h"
#include "world/EntityFactory.h"
#include "world/World.h"

#include <cmath>
#include <cstddef>
#include <optional>
#include <string>

namespace game
{
    namespace
    {
        bool Near(float a, float b, float tolerance = 1e-3f)
        {
            return std::fabs(a - b) <= tolerance;
        }

        // The game's own health and items, as data/ has them.
        HealthDefinitions GameHealth()
        {
            LoadMessages messages;
            const std::optional<HealthDefinitions> health = LoadHealthDefinitions(testdata::SampleRegion().dataRoot, "health.json", messages);
            CHECK(health.has_value());
            return health.value_or(HealthDefinitions{});
        }

        ItemDefinitions GameItems()
        {
            LoadMessages messages;
            const std::optional<ItemDefinitions> items = LoadItemDefinitions(testdata::SampleRegion().dataRoot, "items.json", messages);
            CHECK(items.has_value());
            return items.value_or(ItemDefinitions{});
        }

        const ItemDefinition& Item(const ItemDefinitions& items, const char* key)
        {
            static const ItemDefinition none;
            const ItemDefinition* item = items.Find(ItemIdFromName(key));
            CHECK(item != nullptr);
            return item != nullptr ? *item : none;
        }

        BodyHealth::Part& PartOf(BodyHealth& health, BodyPart part)
        {
            return health.parts[static_cast<std::size_t>(part)];
        }

        // Someone carrying these, healthy and fed.
        EntityID AddPerson(World& world, const HealthDefinitions& health, std::vector<ItemStack> slots)
        {
            const EntityID person = CreatePlayer(world, { 0.0f, 0.0f, 0.0f }, 0.0f);
            world.BodyHealths().Set(person, MakeBodyHealth(health));
            world.NeedsStore().Set(person, Needs{ 50.0f, 50.0f });
            world.Inventories().Set(person, Inventory{ std::move(slots) });
            return person;
        }

        void Run(World& world, EntityID user, const ItemDefinitions& items, float seconds)
        {
            for (float t = 0.0f; t < seconds; t += 0.1f)
            {
                UpdateItemUse(world, user, items, 0.1f);
            }
        }
    }

    TEST_CASE(HungerAndThirstRunDownAndHurtOnceOut)
    {
        const HealthDefinitions definitions = GameHealth();
        const NeedsDefinition& rules = definitions.needs;
        CHECK(rules.energyStart > rules.low && rules.hydrationStart > rules.low); // Not hungry to begin with
        BodyHealth health = MakeBodyHealth(definitions);
        Needs needs = MakeNeeds(rules);
        CHECK(Near(needs.energy, rules.energyStart) && Near(needs.hydration, rules.hydrationStart));

        // A minute walking about, then one running: twice as much used.
        UpdateNeeds(needs, health, 60.0f, false);
        CHECK(Near(needs.energy, rules.energyStart - rules.energyPerMinute, 0.01f));
        const float hydration = needs.hydration;
        UpdateNeeds(needs, health, 60.0f, true);
        CHECK(Near(hydration - needs.hydration, rules.hydrationPerMinute * rules.runningScale, 0.01f));
        CHECK(Near(TotalHealth(health), TotalMaximumHealth(health))); // Nothing lost yet

        // Low: shaky and slow; out: no running, and wasting away all over.
        CHECK(NeedsEffects(needs, rules).canRun && Near(NeedsEffects(needs, rules).swayScale, 1.0f));
        needs = { rules.low, 0.0f };
        const InjuryEffects effects = NeedsEffects(needs, rules);
        CHECK(Hungry(needs, rules) && !Starving(needs) && Dehydrated(needs));
        CHECK(!effects.canRun && Near(effects.swayScale, rules.thirstySwayScale) && Near(effects.handlingScale, rules.hungryHandlingScale));
        UpdateNeeds(needs, health, 100.0f, false);
        const float lost = TotalMaximumHealth(health) - TotalHealth(health);
        CHECK(Near(lost, rules.dehydratedDamage * 100.0f, 0.05f));
        const float headShare = 1.0f - CurrentHealth(health, BodyPart::Head) / MaximumHealth(health, BodyPart::Head);
        const float legShare = 1.0f - CurrentHealth(health, BodyPart::LeftLeg) / MaximumHealth(health, BodyPart::LeftLeg);
        CHECK(Near(headShare, legShare, 1e-3f)); // Evenly, for the part's size

        // Left long enough, it kills.
        for (int minute = 0; minute < 600 && !health.dead; ++minute)
        {
            needs.energy = 100.0f; // Fed, but nothing to drink
            UpdateNeeds(needs, health, 60.0f, false);
        }
        CHECK(health.dead && health.causeOfDeath == DamageKind::Thirst);

        // Combined with injuries: scales multiply.
        const InjuryEffects both = Combine({ 0.75f, false, 2.0f, 1.3f }, { 1.0f, true, 1.5f, 1.0f });
        CHECK(Near(both.moveSpeedScale, 0.75f) && !both.canRun && Near(both.swayScale, 3.0f) && Near(both.handlingScale, 1.3f));
        Nourish(needs, 150.0f, -10.0f);
        CHECK(Near(needs.energy, 100.0f) && Near(needs.hydration, 0.0f)); // Kept in 0..100
    }

    TEST_CASE(HealthFileReadsNeeds)
    {
        std::string parts;
        for (std::size_t i = 0; i < BodyPartCount; ++i)
        {
            parts += std::string(i > 0 ? "," : "") + "\"" + std::string(ToString(static_cast<BodyPart>(i))) +
                     "\": { \"health\": 50, \"vital\": " + (i < 2 ? "true" : "false") + ", \"hitRadius\": 0.1 }";
        }
        LoadMessages good;
        const std::optional<HealthDefinitions> loaded =
            ParseHealthDefinitions("{ \"parts\": {" + parts + "}, \"needs\": { \"energyStart\": 40, \"low\": 10 } }", "health.json", good);
        CHECK(loaded && Near(loaded->needs.energyStart, 40.0f) && Near(loaded->needs.low, 10.0f));
        LoadMessages tooMuch;
        CHECK(!ParseHealthDefinitions("{ \"parts\": {" + parts + "}, \"needs\": { \"hydrationStart\": 120 } }", "health.json", tooMuch));
        LoadMessages negative;
        CHECK(!ParseHealthDefinitions("{ \"parts\": {" + parts + "}, \"needs\": { \"energyPerMinute\": -1 } }", "health.json", negative));
    }

    TEST_CASE(MedicalSuppliesTreatWhatTheyCan)
    {
        const HealthDefinitions definitions = GameHealth();
        const ItemDefinitions items = GameItems();
        const ItemDefinition& bandage = Item(items, "bandage");
        const ItemDefinition& splint = Item(items, "splint");
        const ItemDefinition& medkit = Item(items, "medkit");

        BodyHealth health = MakeBodyHealth(definitions);
        CHECK(!PartToTreat(health, bandage) && !PartToTreat(health, splint) && !PartToTreat(health, medkit)); // Nothing wrong

        // Worst first: a heavy bleed (the bandage can't), then a light one, then a break.
        PartOf(health, BodyPart::LeftArm).bleeding = Bleeding::Light;
        PartOf(health, BodyPart::RightLeg).bleeding = Bleeding::Heavy;
        PartOf(health, BodyPart::LeftLeg).fractured = true;
        PartOf(health, BodyPart::Stomach).current -= 30.0f;
        CHECK(PartToTreat(health, bandage) == BodyPart::LeftArm);
        CHECK(PartToTreat(health, medkit) == BodyPart::RightLeg);
        CHECK(PartToTreat(health, splint) == BodyPart::LeftLeg);
        CHECK(!Treats(health, bandage, BodyPart::RightLeg) && !Treats(health, splint, BodyPart::LeftArm));

        ApplyItem(&health, nullptr, bandage, BodyPart::LeftArm);
        CHECK(PartOf(health, BodyPart::LeftArm).bleeding == Bleeding::None && PartOf(health, BodyPart::RightLeg).bleeding == Bleeding::Heavy);
        ApplyItem(&health, nullptr, splint, BodyPart::LeftLeg);
        CHECK(!PartOf(health, BodyPart::LeftLeg).fractured);

        // The kit: every bleed stopped, and health back, the part it is put on first.
        DamageBodyPart(health, BodyPart::RightArm, 20.0f, DamageKind::Bullet);
        const float before = TotalHealth(health);
        ApplyItem(&health, nullptr, medkit, BodyPart::RightArm);
        CHECK(PartOf(health, BodyPart::RightLeg).bleeding == Bleeding::None);
        CHECK(Near(CurrentHealth(health, BodyPart::RightArm), MaximumHealth(health, BodyPart::RightArm)));
        CHECK(Near(TotalHealth(health), std::min(before + medkit.heals, TotalMaximumHealth(health))));

        // A destroyed part is not brought back.
        BodyHealth ruined = MakeBodyHealth(definitions);
        DamageBodyPart(ruined, BodyPart::LeftArm, 500.0f, DamageKind::Bullet);
        CHECK(IsDestroyed(ruined, BodyPart::LeftArm) && !Treats(ruined, medkit, BodyPart::LeftArm));
        ApplyItem(&ruined, nullptr, medkit, std::nullopt);
        CHECK(IsDestroyed(ruined, BodyPart::LeftArm));
    }

    TEST_CASE(UsingSomethingTakesTimeAndUsesOneUp)
    {
        const HealthDefinitions definitions = GameHealth();
        const ItemDefinitions items = GameItems();
        const ItemID bandage = ItemIdFromName("bandage");
        World world;
        const EntityID person = AddPerson(world, definitions, { { bandage, 2 }, { ItemIdFromName("water_jug"), 1 }, {}, { ItemIdFromName("medkit"), 1 } });
        BodyHealth& health = *world.BodyHealths().Get(person);

        // Nothing to treat: refused, with why.
        CHECK(StartUsing(world, person, items, 0) == "Nothing is bleeding.");
        CHECK(StartUsing(world, person, items, 3) == "You aren't hurt.");
        CHECK(StartUsing(world, person, items, 2) == "You can't use that."); // An empty slot
        PartOf(health, BodyPart::Thorax).bleeding = Bleeding::Heavy;
        CHECK(StartUsing(world, person, items, 0) == "A bandage won't stop heavy bleeding.");
        PartOf(health, BodyPart::Thorax).bleeding = Bleeding::None;
        PartOf(health, BodyPart::LeftArm).bleeding = Bleeding::Light;
        CHECK(StartUsing(world, person, items, 0, BodyPart::RightArm) == "Your right arm isn't bleeding.");

        // Wherever it is needed: it takes its time, then one is gone and the bleed stopped.
        CHECK(StartUsing(world, person, items, 0).empty());
        CHECK(world.ItemUses().Get(person)->part == BodyPart::LeftArm);
        CHECK(StartUsing(world, person, items, 1) == "Your hands are busy.");
        Run(world, person, items, Item(items, "bandage").useTime * 0.5f);
        CHECK(Near(*UseProgress(world, person), 0.5f, 0.05f) && PartOf(health, BodyPart::LeftArm).bleeding == Bleeding::Light);
        Run(world, person, items, Item(items, "bandage").useTime * 0.6f);
        CHECK(!UseProgress(world, person) && PartOf(health, BodyPart::LeftArm).bleeding == Bleeding::None);
        CHECK(CountItem(*world.Inventories().Get(person), bandage) == 1);

        // Moved to another slot while in use: still used; stopped part way, nothing is.
        PartOf(health, BodyPart::RightLeg).bleeding = Bleeding::Light;
        CHECK(StartUsing(world, person, items, 0, BodyPart::RightLeg).empty());
        CHECK(MoveInInventory(*world.Inventories().Get(person), items, 0, 2));
        Run(world, person, items, Item(items, "bandage").useTime + 0.2f);
        CHECK(PartOf(health, BodyPart::RightLeg).bleeding == Bleeding::None && CountItem(*world.Inventories().Get(person), bandage) == 0);
        CHECK(StartUsing(world, person, items, 1).empty()); // The water
        Run(world, person, items, 1.0f);
        StopUsing(world, person);
        CHECK(CountItem(*world.Inventories().Get(person), ItemIdFromName("water_jug")) == 1 && Near(world.NeedsStore().Get(person)->hydration, 50.0f));

        // Dropped while in use: it stops.
        CHECK(StartUsing(world, person, items, 1).empty());
        world.Inventories().Get(person)->slots[1] = {};
        CHECK(UpdateItemUse(world, person, items, 0.1f).stopped && !UseProgress(world, person));

        // Food and drink: more energy and water; not when there is no room for any.
        world.Inventories().Get(person)->slots[1] = { ItemIdFromName("canned_beans"), 1 };
        CHECK(StartUsing(world, person, items, 1).empty());
        const ItemUseStep eaten = [&] {
            ItemUseStep step;
            for (int i = 0; i < 200 && step.finished == InvalidItem; ++i)
            {
                step = UpdateItemUse(world, person, items, 0.1f);
            }
            return step;
        }();
        CHECK(eaten.finished == ItemIdFromName("canned_beans"));
        CHECK(Near(world.NeedsStore().Get(person)->energy, 50.0f + Item(items, "canned_beans").energy));
        world.NeedsStore().Set(person, Needs{ 100.0f, 100.0f });
        world.Inventories().Get(person)->slots[1] = { ItemIdFromName("water_jug"), 1 };
        CHECK(StartUsing(world, person, items, 1) == "You couldn't drink any more.");

        // Injured arms are slower at it.
        PartOf(health, BodyPart::LeftArm).fractured = true;
        world.Inventories().Get(person)->slots[0] = { bandage, 1 };
        PartOf(health, BodyPart::Head).bleeding = Bleeding::Light;
        CHECK(StartUsing(world, person, items, 0).empty());
        CHECK(Near(world.ItemUses().Get(person)->duration, Item(items, "bandage").useTime * definitions.effects.armHandlingScale));
    }

    TEST_CASE(InventoryScreenUsesThingsOnTheBody)
    {
        const ItemDefinitions items = GameItems();
        Inventory inventory{ { { ItemIdFromName("bandage"), 2 }, { ItemIdFromName("note_farmhouse"), 1 }, { ItemIdFromName("water_jug"), 1 } } };
        InventoryView view;
        view.inventory = &inventory;
        view.items = &items;
        view.hasBody = true;
        const Vector2 screen{ 1280.0f, 720.0f };
        const InventoryLayout layout = InventoryScreen::Arrange(3, 0, screen);
        const auto middle = [](Rectangle box) { return Vector2{ box.x + box.width * 0.5f, box.y + box.height * 0.5f }; };
        InventoryScreen inventoryScreen;
        inventoryScreen.Open();
        const auto click = [&](Vector2 at) {
            const InventoryRequest down = inventoryScreen.Update({ .mouse = at, .clicked = true, .held = true }, view, screen);
            inventoryScreen.Update({ .mouse = at, .released = true }, view, screen);
            return down;
        };

        // Chosen, then Use: wherever it is needed.
        click(middle(layout.slots[0]));
        const InventoryRequest use = click(middle(layout.use));
        CHECK(use.kind == InventoryRequest::Kind::Use && use.from == 0 && use.to == -1);
        click(middle(layout.slots[1])); // A note is read, not used
        CHECK(click(middle(layout.use)).kind == InventoryRequest::Kind::None && inventoryScreen.Reading());
        click(middle(layout.use)); // Put away

        // Dragged onto a part of the body: used there (drink just drunk).
        const Rectangle leg = BodyPartBounds(static_cast<std::size_t>(BodyPart::LeftLeg), layout.body.x, layout.body.y, layout.bodyScale);
        const auto drag = [&](int slot) {
            inventoryScreen.Update({ .mouse = middle(layout.slots[static_cast<std::size_t>(slot)]), .clicked = true, .held = true }, view, screen);
            inventoryScreen.Update({ .mouse = middle(leg), .held = true }, view, screen);
            return inventoryScreen.Update({ .mouse = middle(leg), .released = true }, view, screen);
        };
        const InventoryRequest onLeg = drag(0);
        CHECK(onLeg.kind == InventoryRequest::Kind::Use && onLeg.from == 0 && onLeg.to == static_cast<int>(BodyPart::LeftLeg));
        const InventoryRequest drink = drag(2);
        CHECK(drink.kind == InventoryRequest::Kind::Use && drink.from == 2 && drink.to == -1);
        CHECK(drag(1).kind == InventoryRequest::Kind::None); // A note on the body: nothing
    }
}
