#pragma once

#include "animation/CharacterRig.h"

#include <raylib.h>

#include <vector>

namespace game
{
    class World;
    class WorldQuery;

    // Moves the test-fixture walkers round their circles, keeping them on the
    // ground (limping when a leg is injured), makes characters flinch when
    // hit and fall when killed (getting back up later if they revive), and
    // advances every character's animation by one step (all but the player's
    // own body, which player/PlayerBody looks after).
    void UpdateCharacters(World& world, const CharacterRigLibrary& rigs, const WorldQuery& query, float deltaSeconds);

    // A model held by a character (a rifle and its bolt), placed in the world.
    struct HeldModel
    {
        ModelId model = 0;
        Matrix transform{};
    };

    // One character ready to draw: where it is and its skinning matrices.
    struct CharacterDraw
    {
        ModelId character = 0;
        Matrix transform{};          // Model to world
        Vector3 position{ 0.0f, 0.0f, 0.0f }; // Its feet
        std::vector<Matrix> bones;   // For the skinning shader
        std::vector<float> hidden;   // Per bone, 1 = left out of the world (the player's own head); empty = all drawn
        // Non-empty: drawn again over the world with the rifle held in first
        // person, leaving these bones out (so the player's arms stay with it).
        std::vector<float> overlayHidden;
        bool cull = true;            // Skipped when out of view (not the player's own body)
        std::vector<HeldModel> held; // What it carries, drawn (and casting shadows) with it
    };

    // Every character's pose `alpha` (0..1) of the way from the last step to
    // the next (`stepSeconds` long), so they move smoothly at any frame rate.
    // A character with a Firearm carries it as its animation holds it (see
    // CarriedFirearm()), its hands on the grips. Reuses `out`'s storage.
    // Leaves out the player's own body.
    void CollectCharacterDraws(const World& world, const CharacterRigLibrary& rigs, float alpha, float stepSeconds,
                               std::vector<CharacterDraw>& out);
}
