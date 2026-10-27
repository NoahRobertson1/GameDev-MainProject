#pragma once

// How the characters' navigation grid is built and how they follow paths.
// Data only: the behaviour lives in src/navigation/.

namespace game
{
    struct NavigationSettings
    {
        // The grid over the playable area.
        float cellSize = 0.4f;       // Metres
        float agentRadius = 0.3f;    // Room a person needs round them (a little under their collision's 0.35, so a
                                     // 1.2 m doorway always leaves a lane of cells through it)...
        float agentHeight = 1.8f;
        float stepHeight = 0.35f;    // ...stepping up kerbs and stairs
        float stepAllowance = 1.25f; // Neighbouring cells may differ by this many step heights (a 0.4 m cell can span two 18 cm stairs)
        float maxSlope = 0.9f;       // Steepest ground walked up or down (rise per metre; ~42 degrees)
        float maxStandHeight = 1.0f; // A surface higher than this above the ground (a car roof) is never stood on
        float nearWallCost = 1.5f;   // Paths prefer open ground: a cell next to an obstacle costs this much more...
        float nearWallDistance = 1.0f; // ...fading out this far from it (metres)
        int maxSearchNodes = 400000; // A path search gives up after this many cells

        // Following a path.
        float walkSpeed = 1.3f;      // Metres per second (the rifle-carrying walk clip's pace)
        float runSpeed = 4.4f;       // (the rifle-carrying run's)
        float crouchSpeed = 0.65f;   // (the crouch-walk's)
        float routePause = 3.0f;     // Seconds a patrol stops at each of its points
        float stanceSpeed = 2.5f;    // Crouching down or standing up takes 1 / this many seconds
        float acceleration = 6.0f;   // How quickly speed changes (per second)
        float turnSpeed = 6.0f;      // Radians per second the body turns to face the way it goes
        float waypointRadius = 0.35f; // Metres from a corner of the path counted as reaching it
        float arriveRadius = 0.5f;   // Metres from the destination counted as there
        float stuckTime = 1.5f;      // Seconds without getting closer before looking for another way
        float doorReach = 1.6f;      // Metres from a closed door on the path at which it is opened
        float personalSpace = 0.8f;  // Characters keep this far apart (metres)
    };
}
