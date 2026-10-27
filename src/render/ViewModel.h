#pragma once

#include "world/Components.h"

#include <raylib.h>

namespace game
{
    // The rifle model's own layout (tools/asset_pipeline/blender/build_rifle.py):
    // the origin is the rear sight, the sight line runs along -Z, and the bore
    // sits this far below it. The bolt turns about the bore axis; its sleeve
    // (shroud, safety, cocking piece, extractor) only slides with it.
    inline constexpr float RifleBoreHeight = -0.032f;
    inline constexpr float RifleMuzzleZ = -0.52f;
    inline constexpr float RifleBoltTravel = 0.10f;      // Metres the bolt slides back when open
    inline constexpr float RifleBoltLift = 1.5708f;      // Radians it turns up before sliding (90 degrees)
    // The middle of a spent case drawn back by the open bolt, in the ejection
    // port between the receiver ring and bridge, where it is thrown out from.
    inline constexpr Vector3 RifleCaseExit{ 0.0f, RifleBoreHeight + 0.006f, 0.129f };

    // Everything that moves the rifle held in first person this frame.
    struct ViewModelInput
    {
        Camera3D camera{};             // The player's view (the rifle is placed relative to it)
        float aim = 0.0f;              // 0 = from the hip, 1 = sights at the eye
        FirearmAction action = FirearmAction::Ready;
        float actionProgress = 1.0f;   // 0..1 through the current action
        float timeSinceShot = 100.0f;  // Seconds
        Vector2 sway{ 0.0f, 0.0f };    // Aiming drift (pitch, yaw radians), the same the bullets get
        float stridePhase = 0.0f;      // From the camera feel: a footstep lands every pi
        float bobStrength = 0.0f;
        Vector2 turnRate{ 0.0f, 0.0f }; // Smoothed view turning (yaw left, pitch up; radians per second): the rifle lags behind
        float handOnBolt = 0.0f;       // How far the right hand has gone from the grip to the bolt (0..1): aiming, the rifle comes off the eye
        float lowered = 0.0f;          // Carried low to run with (0..1), as seen from the eye (outside, the body's run carries it)
    };

    struct ViewModelPose
    {
        ModelId model = 0;     // The rifle (asset catalogue)...
        ModelId boltModel = 0; // ...its bolt...
        ModelId sleeveModel = 0; // ...and the bolt's sleeve
        Matrix rifle{};       // Model to world
        Matrix bolt{};
        Matrix sleeve{};
        Vector3 muzzle{ 0.0f, 0.0f, 0.0f };
        Vector3 caseExit{ 0.0f, 0.0f, 0.0f }; // RifleCaseExit in the world
        float flash = 0.0f;   // Muzzle flash brightness (0 = none)
    };

    // How far the bolt is turned up (radians) and slid back (metres) during an action.
    struct BoltPosition
    {
        float lift = 0.0f;
        float slide = 0.0f;
    };
    BoltPosition BoltPositionFor(FirearmAction action, float progress);

    // Places the rifle and its bolt for this frame. At aim = 1, with no
    // sway, recoil or motion, the sights sit on the view's centre line.
    ViewModelPose ComputeViewModelPose(const ViewModelInput& input);

    // Puts the rifle at `rifle` (model to world), its bolt, sleeve, muzzle
    // and case exit moving with it (e.g. to where the body carries it running).
    void MoveViewModel(ViewModelPose& pose, const Matrix& rifle);

    // Where the rear sight sits relative to the eye (camera space: x right,
    // y up, -z ahead) when aiming, and when held lower at the hip. The K98k's
    // rear sight is well forward on the barrel: with the cheek on the stock,
    // the eye is about 43 cm behind it.
    inline constexpr Vector3 RifleAimOffset{ 0.0f, 0.0f, -0.43f };
    inline constexpr Vector3 RifleHipOffset{ 0.12f, -0.10f, -0.42f };
}
