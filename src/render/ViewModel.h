#pragma once

#include "data/CombatData.h"
#include "world/Components.h"

#include <raylib.h>

#include <vector>

namespace game
{
    // The rifle model's own layout (tools/asset_pipeline/blender/build_rifle.py):
    // the origin is the rear sight, the sight line runs along -Z, and the bore
    // sits this far below it. The bolt turns about the bore axis; its sleeve
    // (shroud, safety, cocking piece, extractor) only slides with it. (These
    // are also FirearmDefinition's defaults; another weapon's are its own,
    // from data/weapons.json.)
    inline constexpr float RifleBoreHeight = -0.032f;
    inline constexpr float RifleMuzzleZ = -0.52f;
    inline constexpr float RifleBoltTravel = 0.10f;      // Metres the bolt slides back when open
    inline constexpr float RifleBoltLift = 1.5708f;      // Radians it turns up before sliding (90 degrees)
    // The middle of a spent case drawn back by the open bolt, in the ejection
    // port between the receiver ring and bridge, where it is thrown out from.
    inline constexpr Vector3 RifleCaseExit{ 0.0f, RifleBoreHeight + 0.006f, 0.129f };

    // Everything that moves the weapon held in first person this frame.
    struct ViewModelInput
    {
        Camera3D camera{};             // The player's view (the weapon is placed relative to it)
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

        // Which weapon (nullptr: the rifle, as FirearmDefinition's defaults
        // have it), what is fitted to it, and for a pistol whether its slide
        // is held back on an empty magazine.
        const FirearmDefinition* weapon = nullptr;
        const AttachmentDefinition* sight = nullptr;
        const AttachmentDefinition* suppressor = nullptr;
        bool slideLocked = false;
    };

    // A further model drawn with the weapon: a pistol's slide and magazine,
    // a sight and its rail, a suppressor.
    // Development: a camera looking at the held weapon (at `centre`) from
    // somewhere else than the player's eye: turned orbit.x degrees round it
    // to the right and orbit.y degrees up from the player's own view, from
    // orbit.z metres away.
    Camera3D HandInspectionCamera(const Camera3D& camera, Vector3 centre, Vector3 orbit);

    struct ViewModelPart
    {
        ModelId model = 0;
        Matrix transform{}; // Model to world
    };

    struct ViewModelPose
    {
        ModelId model = 0;     // The weapon (asset catalogue)...
        ModelId boltModel = 0; // ...a rifle's bolt...
        ModelId sleeveModel = 0; // ...and the bolt's sleeve
        Matrix rifle{};       // Model to world
        Matrix bolt{};
        Matrix sleeve{};
        std::vector<ViewModelPart> parts; // Whatever else is drawn with it
        Vector3 muzzle{ 0.0f, 0.0f, 0.0f }; // Where the flash is (the suppressor's end, with one)
        Vector3 caseExit{ 0.0f, 0.0f, 0.0f }; // The weapon's caseExit in the world
        float flash = 0.0f;   // Muzzle flash brightness (0 = none)
        // With a sight fitted: a point on its line of sight (at its rear
        // lens) and the way it looks, in the world.
        bool hasSight = false;
        Vector3 sightEye{ 0.0f, 0.0f, 0.0f };
        Vector3 sightAhead{ 0.0f, 0.0f, -1.0f };
    };

    // How far the bolt is turned up (radians) and slid back (metres) during an action.
    struct BoltPosition
    {
        float lift = 0.0f;
        float slide = 0.0f;
    };
    BoltPosition BoltPositionFor(FirearmAction action, float progress);

    // How far back a pistol's slide is (0..1 of its travel): thrown back
    // and returning just after a shot, pulled and let go when racked, held
    // back on an empty magazine.
    float SlideBack(FirearmAction action, float progress, float timeSinceShot, bool locked);

    // How far out of the grip a pistol's magazine is (0 = seated, 1 = clear).
    float MagazineOut(FirearmAction action, float progress);

    // Where the weapon's origin (its rear sight) sits from the eye at full
    // aim (camera space: x right, y up, -z ahead): on its own sights, the
    // definition's aimOffset; with a sight fitted, lower, so the eye looks
    // along the sight's line, and as far back as its eye relief asks.
    Vector3 AimOffsetFor(const FirearmDefinition& weapon, const AttachmentDefinition* sight);

    // Places the weapon and its moving parts for this frame. At aim = 1,
    // with no sway, recoil or motion, the sights sit on the view's centre line.
    // With a `weapon`, its models are named too: "<viewModel>", a rifle's
    // "<viewModel>_bolt" and "_sleeve", a pistol's "_slide" and "_magazine",
    // and whatever is fitted.
    ViewModelPose ComputeViewModelPose(const ViewModelInput& input);

    // Puts the weapon at `rifle` (model to world), everything else moving
    // with it (e.g. to where the body carries it running).
    void MoveViewModel(ViewModelPose& pose, const Matrix& rifle);

    // Where the rear sight sits relative to the eye (camera space: x right,
    // y up, -z ahead) when aiming, and when held lower at the hip. The K98k's
    // rear sight is well forward on the barrel: with the cheek on the stock,
    // the eye is about 43 cm behind it.
    inline constexpr Vector3 RifleAimOffset{ 0.0f, 0.0f, -0.43f };
    inline constexpr Vector3 RifleHipOffset{ 0.12f, -0.10f, -0.42f };
}
