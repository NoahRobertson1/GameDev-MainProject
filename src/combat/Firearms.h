#pragma once

#include "world/Components.h"
#include "world/Entity.h"

#include <raylib.h>

namespace game
{
    class World;

    // What the holder wants this simulation step (built from input).
    struct FirearmCommand
    {
        bool fire = false;   // Pressed since the last step
        bool reload = false; // Pressed since the last step
        bool aim = false;    // Held: sights raised to the eye
        bool lower = false;  // Running: the rifle is carried low, and can't be aimed or fired until it is back up
    };

    // Where the holder is and how it is moving, for this step.
    struct FirearmHolder
    {
        Vector3 eye{ 0.0f, 1.65f, 0.0f };      // Shots leave from here (the sights are in line with the eye)
        Vector3 look{ 0.0f, 0.0f, -1.0f };     // Unit view direction
        Vector3 right{ 1.0f, 0.0f, 0.0f };     // Unit, horizontal
        Vector3 feet{ 0.0f, 0.0f, 0.0f };
        Vector3 velocity{ 0.0f, 0.0f, 0.0f };  // Metres per second (a thrown-out case carries it)
        Vector3 caseExit{ 0.05f, 1.58f, -0.30f }; // Where a spent case leaves the rifle: its ejection port, with the bolt open
        float movement = 0.0f;                 // Speed relative to walking (0 = still, 1 = walking, 2 = running)
        bool attached = true;                  // Its sounds are heard from the listener's own place (the player's); false: from `eye`
    };

    // What the step did to the holder's view: the muzzle climbs when a shot
    // goes off and is pulled most of the way back down over the next moments.
    struct FirearmStep
    {
        float pitch = 0.0f; // Radians to add to the view pitch (up is positive)
        float yaw = 0.0f;   // Radians to add to the view yaw
        bool fired = false;
    };

    // A firearm ready to use: a full magazine, a round in the chamber, and
    // `reserve` loose rounds.
    Firearm MakeFirearm(const FirearmDefinition& definition, int reserve);

    // Advances one simulation step: aiming, recoil recovery, the bolt and
    // loading, and the command. Firing queues a bullet, the shot sound and a
    // gunshot noise; working the bolt throws out the spent case (see
    // combat/SpentCases, which moves it from then on).
    //
    //   Ready -fire-> Recovering -> OpeningBolt -> ClosingBolt -> Ready
    //   Ready -reload-> OpeningBolt -> Loading (one round each, repeated) -> ClosingBolt -> Ready
    //
    // Firing while loading stops after the current round. Firing with an
    // empty chamber only clicks. Carried low to run, it neither aims nor
    // fires until it is most of the way back up.
    FirearmStep UpdateFirearm(World& world, EntityID holder, const FirearmCommand& command, const FirearmHolder& pose,
                              float deltaSeconds);

    // Seconds the current action takes in total, and how far through it the firearm is (0..1).
    float ActionDuration(const Firearm& firearm);
    float ActionProgress(const Firearm& firearm);

    // Rounds that can still be loaded into the magazine.
    int RoomInMagazine(const Firearm& firearm);

    // The current spread (half-angle, radians) for a holder moving at `movement`.
    float CurrentSpread(const Firearm& firearm, float movement);

    // Where the sights drift while aiming (breathing, muscle tremor): pitch and yaw offsets in radians.
    Vector2 AimSway(const Firearm& firearm);
}
