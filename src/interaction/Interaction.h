#pragma once

#include "data/ItemData.h"
#include "world/Components.h"
#include "world/Entity.h"

#include <raylib.h>

#include <string>
#include <vector>

namespace game
{
    class World;
    class WorldQuery;

    // The interactable the player is looking at: the first solid thing along
    // the view ray must be an Interactable within its range. Walls, trees and
    // closed doors therefore block interaction with whatever is behind them.
    // Items lying about and the dead are aimed at as spheres round them (see
    // ItemPickup, SearchPoint), in front of whatever solid thing is behind. Returns InvalidEntity if
    // there is nothing to use.
    EntityID FindInteractionTarget(const World& world, const WorldQuery& query, Vector3 eye, Vector3 lookDirection);

    // Short verb phrase for the on-screen prompt, e.g. "Open door", "Take
    // Bandage (2)" (`items` names what is lying there).
    std::string InteractionPrompt(const World& world, EntityID target, const ItemDefinitions* items = nullptr);

    // Uses the target: opens or closes a door, opens a container to be
    // searched (a body needs nothing: it is searched as it lies), picks up
    // something lying there (`items` says what it is); `user` is who (for
    // the noise it makes, so others know who to blame). Returns feedback for
    // the player, or an empty string if there is nothing to say.
    std::string Interact(World& world, EntityID target, EntityID user = InvalidEntity, const ItemDefinitions* items = nullptr);

    // Where something to search is, for aiming at it and walking away from
    // it: a body's middle, as it lies; anything else's position.
    Vector3 SearchPoint(const World& world, EntityID entity);

    // The slots of something being searched: a container's, or a body's
    // inventory (nullptr: it is neither).
    std::vector<ItemStack>* SearchedSlots(World& world, EntityID target);
    const std::vector<ItemStack>* SearchedSlots(const World& world, EntityID target);

    // Done searching it: a container's lid is shut.
    void StopSearching(World& world, EntityID target);

    // Animates doors swinging and container lids opening; call every simulation step.
    void UpdateInteractables(World& world, float deltaSeconds);
}
