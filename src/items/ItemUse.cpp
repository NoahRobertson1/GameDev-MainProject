#include "items/ItemUse.h"

#include "health/BodyHealth.h"
#include "health/Needs.h"
#include "items/Inventory.h"
#include "world/World.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <format>
#include <vector>

namespace game
{
    namespace
    {
        constexpr float Full = 100.0f;

        std::size_t Index(BodyPart part)
        {
            return static_cast<std::size_t>(part);
        }

        // Medical supplies that heal look after the whole body; others, one part.
        bool WholeBody(const ItemDefinition& item)
        {
            return item.heals > 0.0f;
        }

        bool StopsBleeding(const ItemDefinition& item)
        {
            return item.stopsLightBleeding || item.stopsHeavyBleeding;
        }

        std::string Lower(std::string text)
        {
            if (!text.empty())
            {
                text[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(text[0])));
            }
            return text;
        }

        // A light-bleed dressing, with only heavy bleeding to stop (on `part`, or anywhere).
        bool OnlyHeavyBleedingLeft(const BodyHealth& health, const ItemDefinition& item, std::optional<BodyPart> part)
        {
            if (!item.stopsLightBleeding || item.stopsHeavyBleeding)
            {
                return false;
            }
            for (std::size_t i = 0; i < BodyPartCount; ++i)
            {
                if ((!part || *part == static_cast<BodyPart>(i)) && health.parts[i].bleeding == Bleeding::Heavy)
                {
                    return true;
                }
            }
            return false;
        }

        // Gives `amount` of health back to the hurt parts that are not
        // destroyed: `first` filled first, then the rest evenly.
        void Heal(BodyHealth& health, float amount, std::optional<BodyPart> first)
        {
            const auto missing = [&](std::size_t i) {
                return health.parts[i].current > 0.0f ? MaximumHealth(health, static_cast<BodyPart>(i)) - health.parts[i].current : 0.0f;
            };
            if (first)
            {
                const float given = std::min(amount, std::max(missing(Index(*first)), 0.0f));
                health.parts[Index(*first)].current += given;
                amount -= given;
            }
            while (amount > 1e-4f)
            {
                std::vector<std::size_t> hurt;
                for (std::size_t i = 0; i < BodyPartCount; ++i)
                {
                    if (missing(i) > 1e-4f)
                    {
                        hurt.push_back(i);
                    }
                }
                if (hurt.empty())
                {
                    return;
                }
                const float share = amount / static_cast<float>(hurt.size());
                for (const std::size_t i : hurt)
                {
                    const float given = std::min(share, missing(i));
                    health.parts[i].current += given;
                    amount -= given;
                }
            }
        }

        void Treat(BodyHealth::Part& part, const ItemDefinition& item)
        {
            if ((part.bleeding == Bleeding::Light && item.stopsLightBleeding) ||
                (part.bleeding == Bleeding::Heavy && item.stopsHeavyBleeding))
            {
                part.bleeding = Bleeding::None;
                part.bleedingTime = 0.0f;
            }
            if (item.setsFracture)
            {
                part.fractured = false;
            }
        }
    }

    bool IsUsable(const ItemDefinition& item)
    {
        return item.kind == ItemKind::Medical || item.kind == ItemKind::Food;
    }

    bool Treats(const BodyHealth& health, const ItemDefinition& item, BodyPart part)
    {
        const BodyHealth::Part& state = health.parts[Index(part)];
        return (state.bleeding == Bleeding::Light && item.stopsLightBleeding) ||
               (state.bleeding == Bleeding::Heavy && item.stopsHeavyBleeding) || (state.fractured && item.setsFracture) ||
               (item.heals > 0.0f && state.current > 0.0f && state.current < MaximumHealth(health, part));
    }

    std::optional<BodyPart> PartToTreat(const BodyHealth& health, const ItemDefinition& item)
    {
        const auto first = [&](auto&& wanted) -> std::optional<BodyPart> {
            for (std::size_t i = 0; i < BodyPartCount; ++i)
            {
                if (wanted(health.parts[i]) && Treats(health, item, static_cast<BodyPart>(i)))
                {
                    return static_cast<BodyPart>(i);
                }
            }
            return std::nullopt;
        };
        if (const auto part = first([](const BodyHealth::Part& p) { return p.bleeding == Bleeding::Heavy; }))
        {
            return part;
        }
        if (const auto part = first([](const BodyHealth::Part& p) { return p.bleeding == Bleeding::Light; }))
        {
            return part;
        }
        if (const auto part = first([](const BodyHealth::Part& p) { return p.fractured; }))
        {
            return part;
        }
        // The most hurt, by the share of its health it has lost.
        std::optional<BodyPart> worst;
        float worstFraction = 2.0f;
        for (std::size_t i = 0; i < BodyPartCount; ++i)
        {
            const BodyPart part = static_cast<BodyPart>(i);
            const float fraction = CurrentHealth(health, part) / MaximumHealth(health, part);
            if (Treats(health, item, part) && fraction < worstFraction)
            {
                worst = part;
                worstFraction = fraction;
            }
        }
        return worst;
    }

    std::string WhyNotUse(const World& world, EntityID user, const ItemDefinition& item, std::optional<BodyPart> part)
    {
        if (!IsUsable(item))
        {
            return "You can't use that.";
        }
        if (world.ItemUses().Has(user))
        {
            return "Your hands are busy.";
        }
        if (item.kind == ItemKind::Food)
        {
            const Needs* needs = world.NeedsStore().Get(user);
            if (needs == nullptr)
            {
                return "You can't use that.";
            }
            const bool wantsEnergy = item.energy > 0.0f && needs->energy < Full;
            const bool wantsWater = item.hydration > 0.0f && needs->hydration < Full;
            if (!wantsEnergy && !wantsWater)
            {
                return item.energy > 0.0f ? "You couldn't eat any more." : "You couldn't drink any more.";
            }
            return {};
        }

        const BodyHealth* health = world.BodyHealths().Get(user);
        if (health == nullptr || health->dead)
        {
            return "You can't use that.";
        }
        const std::string name = Lower(item.name);
        if (part)
        {
            if (WholeBody(item) ? PartToTreat(*health, item).has_value() : Treats(*health, item, *part))
            {
                return {};
            }
            if (OnlyHeavyBleedingLeft(*health, item, part))
            {
                return std::format("A {} won't stop heavy bleeding.", name);
            }
            const std::string where = std::format("Your {}", DisplayName(*part));
            if (item.setsFracture && !StopsBleeding(item))
            {
                return IsArm(*part) || IsLeg(*part) ? where + " isn't broken." : std::format("A {} won't help there.", name);
            }
            return where + (StopsBleeding(item) && !WholeBody(item) ? " isn't bleeding." : " isn't hurt.");
        }
        if (PartToTreat(*health, item))
        {
            return {};
        }
        if (OnlyHeavyBleedingLeft(*health, item, std::nullopt))
        {
            return std::format("A {} won't stop heavy bleeding.", name);
        }
        if (WholeBody(item))
        {
            return "You aren't hurt.";
        }
        return item.setsFracture && !StopsBleeding(item) ? "Nothing is broken." : "Nothing is bleeding.";
    }

    std::string StartUsing(World& world, EntityID user, const ItemDefinitions& items, int slot, std::optional<BodyPart> part)
    {
        const Inventory* inventory = world.Inventories().Get(user);
        if (inventory == nullptr || slot < 0 || slot >= static_cast<int>(inventory->slots.size()))
        {
            return "You can't use that.";
        }
        const ItemDefinition* item = items.Find(inventory->slots[static_cast<std::size_t>(slot)].item);
        if (item == nullptr)
        {
            return "You can't use that.";
        }
        if (std::string why = WhyNotUse(world, user, *item, part); !why.empty())
        {
            return why;
        }
        // Single-part supplies go where they are needed, unless put somewhere.
        if (item->kind == ItemKind::Medical && !WholeBody(*item) && !part)
        {
            part = PartToTreat(*world.BodyHealths().Get(user), *item);
        }
        const BodyHealth* health = world.BodyHealths().Get(user);
        const float handling = health != nullptr ? Effects(*health).handlingScale : 1.0f; // Injured arms are slower
        world.ItemUses().Set(user, ItemUse{ item->id, slot, part, 0.0f, item->useTime * handling });
        return {};
    }

    void StopUsing(World& world, EntityID user)
    {
        world.ItemUses().Remove(user);
    }

    ItemUseStep UpdateItemUse(World& world, EntityID user, const ItemDefinitions& items, float deltaSeconds)
    {
        ItemUse* use = world.ItemUses().Get(user);
        if (use == nullptr)
        {
            return {};
        }
        // Still carried? (It may have been moved to another slot, or dropped.)
        Inventory* inventory = world.Inventories().Get(user);
        const BodyHealth* health = world.BodyHealths().Get(user);
        const auto holds = [&](int slot) {
            return inventory != nullptr && slot >= 0 && slot < static_cast<int>(inventory->slots.size()) &&
                   inventory->slots[static_cast<std::size_t>(slot)].item == use->item;
        };
        if (inventory != nullptr && !holds(use->slot))
        {
            for (int slot = 0; slot < static_cast<int>(inventory->slots.size()); ++slot)
            {
                if (holds(slot))
                {
                    use->slot = slot;
                    break;
                }
            }
        }
        const ItemDefinition* item = items.Find(use->item);
        if (item == nullptr || !holds(use->slot) || (health != nullptr && health->dead))
        {
            StopUsing(world, user);
            return { InvalidItem, true };
        }

        use->elapsed += deltaSeconds;
        if (use->elapsed < use->duration)
        {
            return {};
        }
        const std::optional<BodyPart> part = use->part;
        ItemStack& stack = inventory->slots[static_cast<std::size_t>(use->slot)];
        if (--stack.quantity <= 0)
        {
            stack = ItemStack{};
        }
        StopUsing(world, user);
        ApplyItem(world.BodyHealths().Get(user), world.NeedsStore().Get(user), *item, part);
        return { item->id, false };
    }

    std::optional<float> UseProgress(const World& world, EntityID user)
    {
        const ItemUse* use = world.ItemUses().Get(user);
        if (use == nullptr)
        {
            return std::nullopt;
        }
        return use->duration > 0.0f ? std::clamp(use->elapsed / use->duration, 0.0f, 1.0f) : 1.0f;
    }

    void ApplyItem(BodyHealth* health, Needs* needs, const ItemDefinition& item, std::optional<BodyPart> part)
    {
        if (item.kind == ItemKind::Food)
        {
            if (needs != nullptr)
            {
                Nourish(*needs, item.energy, item.hydration);
            }
            return;
        }
        if (item.kind != ItemKind::Medical || health == nullptr || health->dead)
        {
            return;
        }
        if (WholeBody(item))
        {
            for (BodyHealth::Part& each : health->parts)
            {
                Treat(each, item);
            }
            Heal(*health, item.heals, part);
        }
        else if (part)
        {
            Treat(health->parts[Index(*part)], item);
        }
    }
}
