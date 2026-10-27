#pragma once

#include "world/Entity.h"

#include <raylib.h>

#include <string>

namespace game
{
    class World;
    class WorldQuery;

    // The interactable the player is looking at: the first solid thing along
    // the view ray must be an Interactable within its range. Walls, trees and
    // closed doors therefore block interaction with whatever is behind them.
    // Returns InvalidEntity if there is nothing to use.
    EntityID FindInteractionTarget(const World& world, const WorldQuery& query, Vector3 eye, Vector3 lookDirection);

    // Short verb phrase for the on-screen prompt, e.g. "Open door".
    std::string InteractionPrompt(const World& world, EntityID target);

    // Uses the target (opens or closes it); `user` is who (for the noise it
    // makes, so others know who to blame). Returns feedback for the player,
    // or an empty string if there is nothing to say.
    std::string Interact(World& world, EntityID target, EntityID user = InvalidEntity);

    // Animates doors swinging and container lids opening; call every simulation step.
    void UpdateInteractables(World& world, float deltaSeconds);
}
