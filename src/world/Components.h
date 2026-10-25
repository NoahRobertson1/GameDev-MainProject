#pragma once

#include <raylib.h>

#include "data/CombatData.h"
#include "data/InteractionTuning.h"
#include "world/Entity.h"

#include <cstdint>
#include <memory>
#include <string_view>
#include <vector>

namespace game
{
    class HitMesh;

    // Note: raylib also defines a global ::Transform; inside namespace game,
    // Transform always refers to this one.
    struct Transform
    {
        Vector3 position{ 0.0f, 0.0f, 0.0f };
        Vector3 rotation{ 0.0f, 0.0f, 0.0f }; // Euler angles in radians, applied yaw (Y), then pitch (X), then roll (Z)
        Vector3 scale{ 1.0f, 1.0f, 1.0f };
    };

    enum class ShapeKind
    {
        Box,
        Sphere,
        Cylinder,
        Cone
    };

    // Placeholder visual drawn from primitives until real models exist.
    // The shape is centred on the entity's position plus `offset` (in the
    // entity's rotated, scaled space), so e.g. a door can pivot on its hinge.
    //   Box:             size = width (X), height (Y), length (Z)
    //   Sphere:          size.x = diameter
    //   Cylinder / Cone: size.x = base diameter, size.y = height
    struct ShapeRenderable
    {
        ShapeKind shape = ShapeKind::Box;
        Vector3 size{ 1.0f, 1.0f, 1.0f };
        Color color{ 130, 130, 130, 255 };
        Vector3 offset{ 0.0f, 0.0f, 0.0f };
    };

    enum class ColliderShape
    {
        Box,
        Cylinder
    };

    // What a surface is made of: picks footstep and bullet impact sounds and
    // effects. The ground's material comes from the terrain layer underfoot.
    enum class SurfaceMaterial : std::uint8_t
    {
        Dirt,
        Forest, // Leaf litter and pine needles
        Grass,
        Mud,
        Rock,
        Wood,
        Metal,
        Flesh,
        Count
    };

    // Lower-case name, as used in data files and sound names ("wood").
    std::string_view ToString(SurfaceMaterial material);
    // Returns false (leaving `material` alone) for an unknown name.
    bool SurfaceMaterialFromString(std::string_view name, SurfaceMaterial& material);

    // Solid, upright collision shape. Only the entity's yaw (rotation.y) and
    // scale are applied: colliders never tilt, which keeps collision simple
    // and fast for walls, buildings, vehicles and tree trunks.
    //   Box:      size = width (X), height (Y), length (Z)
    //   Cylinder: size.x = diameter, size.y = height
    struct Collider
    {
        ColliderShape shape = ColliderShape::Box;
        Vector3 size{ 1.0f, 1.0f, 1.0f };
        Vector3 offset{ 0.0f, 0.0f, 0.0f }; // Centre relative to the entity's position, in its yawed, scaled space
        SurfaceMaterial material = SurfaceMaterial::Wood;
        bool movable = false;    // Moves during play (doors): collision refreshes it every step instead of once
        bool playerOnly = false; // Stops characters only (the invisible edge of the map): rays pass through
        bool enabled = true;     // Movable colliders can be switched off (a target lying on the ground)

        // Optional, static colliders only: the model's own triangles. Rays
        // (bullets, footstep probes) hit these, placed with the entity's full
        // transform including any tilt, and the shape above only stops
        // characters. Shared by every copy of the model.
        std::shared_ptr<const HitMesh> hitMesh;
    };

    // FNV-1a hash of a name, usable at compile time. Turns asset and sound
    // names into compact IDs.
    constexpr std::uint32_t NameHash(std::string_view name)
    {
        std::uint32_t hash = 2166136261u;
        for (const char c : name)
        {
            hash ^= static_cast<std::uint8_t>(c);
            hash *= 16777619u;
        }
        return hash;
    }

    // Identifies a renderable model asset by name without the world knowing
    // anything about loading or GPU resources. The renderer maps IDs to models.
    using ModelId = std::uint32_t;

    constexpr ModelId ModelIdFromName(std::string_view name)
    {
        return NameHash(name);
    }

    // Draws a loaded model (with its levels of detail) at the entity's Transform.
    struct ModelRenderable
    {
        ModelId model = 0;
    };

    // Constant rotation (e.g. to show the simulation updating in a test).
    struct Spin
    {
        Vector3 angularVelocity{ 0.0f, 0.0f, 0.0f }; // Radians per second around each Euler axis
    };

    // Identifies an item definition (weapon, ammunition, medical supplies...).
    // The item definitions themselves arrive with the inventory in Milestone 6.
    using ItemID = std::uint32_t;

    inline constexpr ItemID InvalidItem = 0;

    // A quantity of one kind of item. Also the building block of inventories.
    struct ItemStack
    {
        ItemID item = InvalidItem;
        int quantity = 0;
    };

    // Marks an entity as items lying in the world that the player can pick up.
    struct ItemPickup
    {
        ItemStack stack;
    };

    // Marks an entity as a designated safe location, the only places the
    // player can save progress.
    struct SafeLocation
    {
        float radius = 3.0f; // The player must be within this distance to save
    };

    // How the first-person camera is moving with the body (head bob, lean,
    // landing dip, step smoothing). Visual only; updated with the simulation.
    struct CameraFeelState
    {
        float stridePhase = 0.0f;  // Radians in [0, 2*pi); a footstep lands every pi
        float bobStrength = 0.0f;  // 0 when still, 1 when walking, more when running
        float roll = 0.0f;         // Radians of lean into sideways movement
        float landingDip = 0.0f;   // Metres the camera is pushed down after a landing
        float landingDipSpeed = 0.0f;
        float stepOffset = 0.0f;   // Metres the camera lags behind a step up (negative) or down (positive)
    };

    // The first-person player. The entity's Transform position is the feet.
    struct PlayerController
    {
        float yaw = 0.0f;   // Radians; 0 looks along -Z, positive turns left
        float pitch = 0.0f; // Radians; positive looks up
        Vector3 velocity{ 0.0f, 0.0f, 0.0f };
        float crouchBlend = 0.0f; // 0 = standing, 1 = fully crouched
        bool grounded = true;

        // State at the previous simulation step, so rendering can interpolate
        // between steps and stay smooth at any frame rate.
        Vector3 previousPosition{ 0.0f, 0.0f, 0.0f };
        float previousCrouchBlend = 0.0f;

        CameraFeelState feel;
        CameraFeelState previousFeel;
        std::uint32_t footsteps = 0; // Total footsteps taken (for footstep sounds later)
    };

    enum class InteractionKind
    {
        Door,
        Container
    };

    // Something the player can use by looking at it and pressing Interact.
    // The entity also needs a Collider, which is what the look ray hits.
    struct Interactable
    {
        InteractionKind kind = InteractionKind::Door;
        float range = DefaultInteractionTuning.doorReach; // Metres from the eye along the view ray
    };

    // A hinged door. The entity's position is the hinge; its Transform yaw is
    // closedYaw + angle.
    struct Door
    {
        float closedYaw = 0.0f;
        float openAngle = DefaultInteractionTuning.doorOpenAngle; // Radians swung when fully open (sign picks the direction)
        float speed = DefaultInteractionTuning.doorSwingSpeed;    // Radians per second
        float angle = 0.0f;      // Current swing; 0 = closed
        bool open = false;       // Target state
    };

    // A container with a hinged lid (a separate entity, pitched open).
    struct Container
    {
        EntityID lid = InvalidEntity;
        float openAngle = DefaultInteractionTuning.lidOpenAngle; // Radians the lid swings when fully open
        float speed = DefaultInteractionTuning.lidSwingSpeed;    // Radians per second
        float angle = 0.0f;     // Current lid angle; 0 = closed
        bool open = false;      // Target state
        bool searched = false;  // Opened at least once
        std::vector<ItemStack> contents; // Taking items arrives with the inventory (Milestone 6)
    };

    // Something that can be hurt and defeated.
    struct Health
    {
        float current = 100.0f;
        float maximum = 100.0f;
        bool dead = false;
        Vector3 lastHitDirection{ 0.0f, 0.0f, -1.0f }; // Direction the last bullet was travelling
    };

    // A collider that passes bullet damage on to another entity's Health,
    // scaled: a head is a separate hitbox with a higher scale than the body.
    struct Hitbox
    {
        EntityID owner = InvalidEntity;
        float damageScale = 1.0f;
    };

    // A training dummy (body, head and post are separate entities, so the
    // head can be its own hitbox). When its Health runs out it falls over,
    // away from the shot, then stands back up after a while.
    struct PracticeTarget
    {
        static constexpr int MaxParts = 4;

        struct Part
        {
            EntityID entity = InvalidEntity;
            Vector3 offset{ 0.0f, 0.0f, 0.0f }; // From the base, before yaw
        };

        Vector3 base{ 0.0f, 0.0f, 0.0f }; // Where it stands; it pivots here when falling
        float yaw = 0.0f;
        Part parts[MaxParts];
        int partCount = 0;

        float fallAngle = 0.0f;  // 0 = standing; +/- MaxFall = lying on its back / front
        float fallDirection = 1.0f; // +1 falls backwards (towards +Z before yaw), -1 forwards
        float downTime = 0.0f;   // Seconds spent lying down
        float resetTime = 8.0f;
        float fallSpeed = 3.0f;
        int timesDefeated = 0;
    };

    // What a firearm is doing. Bolt actions are worked by hand after every
    // shot, and rounds are pressed into the magazine one at a time.
    enum class FirearmAction
    {
        Ready,        // Bolt closed; can fire (or click, if the chamber is empty)
        Recovering,   // Just fired; the shooter brings the rifle back down
        OpeningBolt,  // Lift and pull back; the spent case is thrown out at the end
        Loading,      // Bolt open: pressing a round into the magazine
        ClosingBolt   // Push forward and turn down, chambering a round if there is one
    };

    std::string_view ToString(FirearmAction action);

    // A firearm held by a character (the player now, enemies later). Its
    // definition is copied in, so the component stands alone.
    struct Firearm
    {
        FirearmDefinition definition;

        int magazine = 0;      // Rounds in the magazine
        bool chambered = false; // A live round in the chamber, ready to fire
        bool caseInChamber = false; // A spent case, thrown out when the bolt opens
        int reserve = 0;       // Loose rounds carried (inventory arrives in Milestone 6)

        FirearmAction action = FirearmAction::Ready;
        float actionTime = 0.0f;   // Seconds left in the current action
        bool reloading = false;    // The bolt is being worked to load rounds, not after a shot
        bool stopLoading = false;  // Fire was pressed while loading: close the bolt after this round

        float caseFallTime = 0.0f;  // > 0: a thrown-out case is in the air; it is heard landing when this runs out
        Vector3 caseLanding{ 0.0f, 0.0f, 0.0f };

        float aimBlend = 0.0f;     // 0 = from the hip, 1 = sights at the eye
        float recoilPitch = 0.0f;  // Kick still to be pulled back down (radians)
        float swayTime = 0.0f;     // Drives the aiming sway
        std::uint32_t shotsFired = 0;
        std::uint32_t randomState = 0x9E3779B9u; // Spread and recoil (deterministic per firearm)
    };
}
