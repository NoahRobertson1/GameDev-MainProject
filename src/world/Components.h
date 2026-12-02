#pragma once

#include <raylib.h>

#include "animation/AnimatorState.h"
#include "animation/Skeleton.h"
#include "data/CombatData.h"
#include "data/EnemyData.h"
#include "data/HealthData.h"
#include "data/InteractionTuning.h"
#include "data/ItemData.h"
#include "world/Entity.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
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
        // Scenery that never moves or goes away once the region is built (the
        // scattered trees, rocks and plants): the renderer keeps these in a
        // grid of its own rather than looking at every one each frame.
        bool fixed = false;
    };

    // An animated character (a person): its model and skeleton by name, and
    // what its animation is doing. Where it stands is its Transform's
    // position; it faces its own +Z turned by `yaw`, like other models.
    struct CharacterBody
    {
        ModelId character = 0;   // From the asset catalogue's "characters"
        float yaw = 0.0f;        // Radians about the vertical
        float previousYaw = 0.0f;
        Vector3 previousPosition{ 0.0f, 0.0f, 0.0f }; // At the last step, for smooth drawing between steps
        float moveSpeed = 0.0f;  // Ground speed this step (metres per second): what the steps follow
        float crouch = 0.0f;     // 0 standing .. 1 crouched
        bool corpse = false;     // Placed as a body: dead from the start, and stays so
        float scale = 1.0f;      // Drawn this much bigger than modelled
        bool turningOnTheSpot = false; // Stepping round to face the way it looks
        float aimPitch = 0.0f;   // Aiming: radians the upper body bends up (or down, negative) towards the target
        float soundPhase = 0.0f; // Its stride's phase when its footsteps were last heard (see ai/CharacterSounds)
        std::uint32_t hitsSeen = 0;    // Its BodyHealth's hits it has flinched at (or died of)
        AnimatorState animator;

        // Holding a rifle: how far the right hand has gone from the grip to
        // the bolt (0..1) and to loading a round (0..1).
        float handOnBolt = 0.0f;
        float handLoading = 0.0f;
        float previousHandOnBolt = 0.0f;
        float previousHandLoading = 0.0f;
    };

    // Walks a character round a circle (a test fixture until enemies move by themselves).
    struct WalkCircle
    {
        Vector3 centre{ 0.0f, 0.0f, 0.0f };
        float radius = 2.0f;
        float speed = 1.0f;      // Metres per second
        float angle = 0.0f;      // Where on the circle (radians)
    };

    // A body gone limp (killed): its joints are points tumbling under gravity
    // and settling on the ground, held together like a skeleton (see
    // animation/Ragdoll). Its animation stops where it was.
    struct Ragdoll
    {
        std::vector<Vector3> points;   // In the world, now...
        std::vector<Vector3> previous; // ...and a step ago (their difference is the velocity)
        std::vector<Vector3> drawFrom; // Where they were at the start of this step, to draw between steps
        std::vector<BoneTransform> pose; // As it fell: the bones the points do not turn keep this
        Matrix modelToWorld{};         // Where its model was when it fell
        float stillTime = 0.0f;        // Seconds it has barely moved
        bool asleep = false;           // Settled: no longer simulated
        float fallSpeed = 0.0f;        // How fast the body was last coming down (metres per second), for the thud...
        int thuds = 0;                 // ...and how many it has made hitting the ground
    };

    // A character that finds its own way (see navigation/NavAgent): to a
    // destination, or round a patrol route, along paths from the navigation
    // grid, opening doors on the way.
    struct NavAgent
    {
        std::vector<Vector3> route;      // Patrol points, walked in turn and round again (empty: none)
        std::size_t routeIndex = 0;
        bool running = false;            // Runs rather than walks...
        bool crouched = false;           // ...or creeps crouched (it crouches or stands up to match)
        float pauseLeft = 0.0f;          // Seconds still to wait at a patrol point

        bool hasDestination = false;
        Vector3 destination{ 0.0f, 0.0f, 0.0f };
        std::vector<Vector3> path;       // The way there; empty until planned
        std::size_t next = 0;            // The path point being walked to
        Vector3 velocity{ 0.0f, 0.0f, 0.0f };
        float stuckTime = 0.0f;          // Seconds without getting closer to the next point
        float closest = 0.0f;            // The nearest it has got to it
        int replans = 0;                 // Ways looked for since the last progress
        bool hold = false;               // Stands where it is for now (looking at something it noticed)
        // Its own pace, where it is not everyone's (0: the navigation settings'): metres per second.
        float walkSpeed = 0.0f;
        float runSpeed = 0.0f;
    };

    // How aware a scavenger is of the player.
    enum class Awareness : std::uint8_t
    {
        Unaware,
        Suspicious, // Noticed something: stops and looks
        Alert       // Knows the player is there (saw them clearly, was shot at, heard a shot)
    };

    // How someone came to know where the player is.
    enum class InformationSource : std::uint8_t
    {
        Seen,
        Heard, // A shot, footsteps, a door
        Felt,  // Shot at, or hit
        Told,  // By another scavenger
        Found  // One of their dead found lying there: the player is, or was, about
    };

    // What someone knows (or thinks they know) of where the player is: an
    // estimate, never the truth handed over. Exact when seen; off by up to
    // `error` when heard or told; and less sure every second since, as the
    // player may have moved (see ai/Perception: Uncertainty, Confidence).
    struct AIInformation
    {
        Vector3 position{ 0.0f, 0.0f, 0.0f }; // Where they are thought to have been...
        Vector3 velocity{ 0.0f, 0.0f, 0.0f }; // ...and how they were moving, if that was seen (else nothing)
        float error = 0.0f;                   // Metres the position may have been off when it was learned
        double time = -1.0;                   // Simulation time it was learned
        bool seen = false;                    // Seen there, not just heard or told
        InformationSource kind = InformationSource::Heard;
        EntityID source = InvalidEntity;      // Who it came from (the scavenger who said, or whose shots were heard)
    };

    // What a scavenger has noticed of the player (see ai/Perception): how
    // aware of them it is, whether it sees them now, and where it last
    // saw or heard them. Its definition is copied in, so the component stands alone.
    struct Perception
    {
        PerceptionDefinition definition;
        Awareness level = Awareness::Unaware;
        float awareness = 0.0f;        // 0..1, built up by seeing and hearing; at 1 it is alerted
        bool seesTarget = false;       // Can see the player right now
        float visible = 0.0f;          // How much of the player it can see (0..1)...
        float clarity = 1.0f;          // ...and how much of that shows through the fog (0..1)
        bool knowsWhere = false;       // Has an idea where the player is...
        AIInformation known;           // ...this (exact if seen; a guess if heard or told)
        double noisesUpTo = -1.0;      // Noises up to this time have been listened to
        std::uint32_t hitsSeen = 0;    // Its BodyHealth's hits it has reacted to
        float nextLook = 0.0f;         // Seconds to its next look
        double shotAtTime = -1.0;      // Simulation time the player last shot (heard, near it, or hitting it)
        std::vector<EntityID> bodies;  // Their dead it knows of (seen lying there, near when they died, or told)
    };

    // What a member does for its group. Behavioural, not a class of enemy.
    enum class GroupRole : std::uint8_t
    {
        Rifleman, // Everyone else
        Leader,   // Sets what the group is doing
        Scout,    // Goes ahead, and first to look into things
        Flanker   // Comes round the side in a fight
    };

    std::string_view ToString(GroupRole role);
    // Returns false (leaving `role` alone) for an unknown name.
    bool GroupRoleFromString(std::string_view name, GroupRole& role);

    // A scavenger's place in a group (see ai/Groups).
    struct GroupMember
    {
        EntityID group = InvalidEntity; // The entity with the Group
        GroupRole role = GroupRole::Rifleman;
    };

    // What a group as a whole is doing.
    enum class GroupState : std::uint8_t
    {
        Patrolling,    // About its own business: round its patrol, or wandering where it lives
        Traveling,     // On the way to somewhere else
        Investigating, // Looking into something noticed
        Searching,     // Lost the player: looking for them
        Combat,
        Regrouping,    // Coming back together
        FallingBack,   // Half of it lost: back home, and holding there
        Resting
    };

    std::string_view ToString(GroupState state);

    // A group of scavengers: who is in it, who leads, what it is doing and
    // what it knows (its blackboard). The members think for themselves and
    // act on what they have each seen, heard or been told; near one
    // another they pass that on (see ai/Groups).
    struct Group
    {
        std::string name;                 // "forest_camp"
        std::vector<EntityID> members;    // In the order they were placed (the dead stay listed)
        EntityID leader = InvalidEntity;  // The one given that role, while alive; then the next still living
        Vector3 home{ 0.0f, 0.0f, 0.0f }; // Where it lives
        Vector3 objective{ 0.0f, 0.0f, 0.0f }; // Where it is going, or what it is looking into
        GroupState state = GroupState::Patrolling;
        std::vector<AIInformation> knownThreats; // What the group knows of the player (the leader's)

        // Its round: home, then each stop in turn and home again (just home: it stays there).
        GroupDefinition definition;
        std::vector<Vector3> route;
        std::size_t routeIndex = 0;       // The stop it is at, or on its way to
        float stopWait = -1.0f;           // Seconds at each stop (negative: the definition's)
        float waitLeft = 0.0f;            // Seconds still to stay where it is
        bool disturbed = false;           // Some member is looking into something, fighting or searching
        float regrouping = 0.0f;          // Seconds spent coming back together
        std::vector<EntityID> fallen;     // Its dead (those near them when they died know of it)
        bool fallenBack = false;          // Lost too many: it stays at home from now on
    };

    // What a scavenger is doing (see ai/Behaviour).
    enum class BrainState : std::uint8_t
    {
        Calm,         // Patrolling, or wandering round where it started
        Investigate,  // Going to look at something it noticed, then looking round
        Engage,       // Standing its ground: aiming at the player and shooting
        ToCover,      // Running to cover
        InCover,      // Crouched behind cover: hiding, reloading, standing up to peek and shoot
        Search,       // Lost the player: looking round where they were last seen
        FallBack,     // Its group has lost too many: running home, to cover there
        Dead
    };

    // A scavenger's own behaviour and what it is in the middle of. Its
    // definition is copied in, so the component stands alone.
    struct Brain
    {
        BehaviourDefinition definition;
        BrainState state = BrainState::Calm;
        float stateTime = 0.0f;           // Seconds in this state
        Vector3 home{ 0.0f, 0.0f, 0.0f }; // Where it started (it wanders round here)
        std::vector<Vector3> route;       // Its patrol (empty: it wanders)
        float pause = 0.0f;               // Seconds left looking round, wandering or hiding

        float sinceSeen = 0.0f;           // Seconds since it last saw the player
        float aim = 0.0f;                 // Seconds aiming at them (its aim settles as this grows)
        int shotsInOpen = 0;              // Shots since it last went to cover
        std::uint32_t shotsFired = 0;     // Its firearm's count, to notice each new shot
        std::uint32_t hitsTaken = 0;      // Its BodyHealth's hits it has reacted to
        bool retreating = false;          // Hurt: hides further off and does not peek
        bool flanked = false;             // A flanker: has gone round the side in this fight
        bool fellBack = false;            // Has run home in this fight (its group having fallen back)
        Vector3 cover{ 0.0f, 0.0f, 0.0f }; // The cover it is going to or is in...
        std::optional<Vector3> lastCover; // ...and the last one (not chosen again straight away)
        Vector3 peekFrom{ 0.0f, 0.0f, 0.0f }; // Where it stands up to look out from (the cover, or beside it round a corner)...
        bool canPeek = false;             // ...if there is anywhere
        bool peeking = false;             // In cover: up, looking (otherwise crouched, hidden)
        int peeks = 0;                    // Peeks from this cover
        Vector3 anchor{ 0.0f, 0.0f, 0.0f }; // Where it was when last disturbed: it goes no further than chaseRadius from here
        std::vector<Vector3> searchPoints; // Still to look at
        bool searchStarted = false;        // Has set off for the first of them (it runs to that one)
        std::string voice;                // Which of the voices it speaks with ("" = silent)...
        float quietFor = 0.0f;            // ...and seconds before it says anything else
        bool boasted = false;             // Has said it killed the player
        std::uint32_t randomState = 0x6C8E9CF5u;
    };

    // What the Stalker is doing (see ai/Stalker).
    enum class StalkerState : std::uint8_t
    {
        Dormant,         // Away, far off, between visits
        Observing,       // Standing at a distance, watching the player
        Following,
        Repositioning,   // Away for a moment, about to turn up somewhere new
        Concealing,      // Seen: leaving on foot, to be gone once out of sight
        Searching,
        PreparingAmbush, // In place, unseen and close: about to come at them
        Attacking,       // Running at the player, knife out
        Retreating,      // Hit, or done attacking: running off
        LostContact
    };

    // What the Stalker knows of the player: where they are, always (the
    // Director tells it), and how long since this and that.
    struct StalkerMemory
    {
        bool knows = false;              // Has anyone to stalk
        AIInformation known;             // Where they are

        Vector3 lastKnownPosition{ 0.0f, 0.0f, 0.0f };
        Vector3 estimatedPlayerVelocity{ 0.0f, 0.0f, 0.0f };
        float positionConfidence = 0.0f;
        float velocityConfidence = 0.0f;

        float timeSinceLastSeen = 1.0e6f;      // Seconds (a great many: never) since it had a clear line to them
        float timeSinceLastHeard = 1.0e6f;
        float timeSinceLastEncounter = 1.0e6f; // Since it last stood watching them
        float timeSinceLastAttack = 1.0e6f;
    };

    // Something that hides whoever is behind it without being solid: a bush,
    // a thicket of young firs. An upright cylinder standing on the entity
    // (scaled with it) that sight does not pass. Bullets and feet do: see
    // WorldQuery::Screened.
    struct SightScreen
    {
        float radius = 0.6f;
        float height = 1.2f;
    };

    // The Stalker: its behaviour and what it is in the middle of. Its
    // definition is copied in, so the component stands alone.
    struct Stalker
    {
        StalkerDefinition definition;
        StalkerState state = StalkerState::Dormant;
        float stateTime = 0.0f;            // Seconds in this state
        StalkerMemory memory;
        float pause = 0.0f;                // Away: seconds until it turns up
        float replan = 0.0f;               // Seconds until it looks again at where it is, or where to go
        float stared = 0.0f;               // Observing: seconds the player has been looking at it
        float unseenFor = 0.0f;            // Seconds out of the player's sight (leaving), or out of place unseen (observing)
        float visitTime = 0.0f;            // Seconds it has been about, this visit...
        int departures = 0;                // ...and times it has been seen and left
        int sightings = 0;                 // Times seen and left since its last attack
        int visits = 0;                    // Times it has come and gone since its last attack, seen or not
        std::vector<Vector3> sites;        // The region's places (x, z, radius): it comes on the way between
                                           // them, not while the player is at one (SetStalkerSites)
        bool lyingInWait = false;          // Ambush: hidden where it waits (else in the open behind them)
        int strikes = 0;                   // Attack: stabs landed...
        float strikeWait = 0.0f;           // ...and seconds until it can stab again
        std::uint32_t hitsTaken = 0;       // Its BodyHealth's hits it has reacted to
        bool hurt = false;                 // Hit: it stays away a long time after this
        bool charge = false;               // Development: told to come at the player now; brought within reach first if it is far off (not saved)
        bool summoned = false;             // Development: sent for; it turns up at once, wherever the player is (not saved)
        bool held = false;                 // Not yet let loose: away, and its time to turn up not counting down
                                           // (until the player has been inside a building: WakeStalker)
        bool shotAt = false;               // A shot or blade found it while it could not be hurt: it goes
        bool fleeing = false;              // Leaving straight away from the player, not for cover
        bool attacked = false;             // It came at the player this visit: away longer after
        double eventsUpTo = 0.0;           // The Director's events up to this time have had their effect on when it comes
        std::uint32_t randomState = 0x7F4A7C15u;

        // The knife it carries (see ArmStalker): the model in its right hand
        // and how the hand holds it; how far it has the knife up, ready (0 at
        // its side, 1 while it comes at them); and the seconds since it last
        // stabbed (the thrust is drawn from this).
        std::string blade;
        HandGrip bladeGrip;
        float bladeUp = 0.0f;
        float strikeAge = 100.0f;
    };

    // A test character that gets back up, healed, a while after being killed.
    struct Revives
    {
        float after = 10.0f;     // Seconds lying dead
        float deadTime = 0.0f;
    };

    enum class Bleeding : std::uint8_t
    {
        None,
        Light,
        Heavy
    };

    // What hurt someone (for the death screen).
    enum class DamageKind : std::uint8_t
    {
        Bullet,
        Bleeding,
        Fall,
        Hunger,
        Thirst,
        Blade // Stabbed (the Stalker's knife)
    };

    // A person's health, kept per body part (see data/HealthData.h and
    // src/health/). Its definition is copied in, so the component stands alone.
    struct BodyHealth
    {
        struct Part
        {
            float current = 0.0f;
            Bleeding bleeding = Bleeding::None;
            float bleedingTime = 0.0f; // Seconds it has been bleeding
            bool fractured = false;
        };

        HealthDefinitions definition;
        std::array<Part, BodyPartCount> parts{};
        bool dead = false;
        DamageKind causeOfDeath = DamageKind::Bullet;
        BodyPart fatalPart = BodyPart::Thorax;  // The vital part that gave out
        std::uint32_t hits = 0;                 // Wounds taken (shots, falls): a new one shows as this changing
        BodyPart lastHitPart = BodyPart::Thorax;
        Vector3 lastHitDirection{ 0.0f, 0.0f, -1.0f }; // The way the last bullet was going
        EntityID lastAttacker = InvalidEntity;
        std::uint32_t randomState = 0x2545F491u; // Whether wounds bleed or break bones (deterministic per person)
    };

    // Constant rotation (e.g. to show the simulation updating in a test).
    struct Spin
    {
        Vector3 angularVelocity{ 0.0f, 0.0f, 0.0f }; // Radians per second around each Euler axis
    };

    // Identifies an item definition (weapon, ammunition, medical supplies...;
    // see data/ItemData.h) by the hash of its key.
    inline constexpr ItemID InvalidItem = 0;

    constexpr ItemID ItemIdFromName(std::string_view key)
    {
        return NameHash(key);
    }

    // A quantity of one kind of item. Also the building block of inventories.
    struct ItemStack
    {
        ItemID item = InvalidItem;
        int quantity = 0;
        int loaded = 0;         // A weapon: the rounds in it (magazine and chamber)
        Attachments fitted = 0; // A weapon: what is fitted to it (bits: see AttachmentBit)
    };

    // Marks an entity as items lying in the world that the player can pick
    // up. It is aimed at as a sphere round its model (not a collider: it
    // never gets in the way).
    struct ItemPickup
    {
        ItemStack stack;
        int loadedRounds = 0;               // A weapon: the rounds in it (magazine and chamber)
        Vector3 centre{ 0.0f, 0.1f, 0.0f }; // Of the sphere, from the entity's position (in the world's axes)
        float radius = 0.15f;
        bool prepared = false;              // Given its model and sphere (see items/Items)
        std::vector<EntityID> parts;        // Drawn with it (a rifle's bolt and sleeve); removed with it
    };

    // What someone carries (the player): a fixed number of slots, each
    // holding one stack (an empty slot's item is InvalidItem), and the
    // weapon in their hands besides (its state is their Firearm).
    struct Inventory
    {
        std::vector<ItemStack> slots;
        ItemID weapon = InvalidItem;
    };

    // Hunger and thirst (see NeedsDefinition): percentage points, 0..100.
    struct Needs
    {
        float energy = 100.0f;
        float hydration = 100.0f;
    };

    // Something being used (a bandage being wrapped, a tin eaten): the hands
    // are busy until it is done (see src/items/ItemUse).
    struct ItemUse
    {
        ItemID item = InvalidItem;
        int slot = 0;                       // The inventory slot it is taken from
        std::optional<BodyPart> part;       // Where it is put (medical supplies): none, wherever it is needed
        float elapsed = 0.0f;               // Seconds so far...
        float duration = 0.0f;              // ...of this many
    };

    // Names something the save keeps track of (a door, a container, a
    // person) the same way every time the region is built, so a save can
    // find it again: "farmhouse/container1", or the "id" its location gives it.
    struct StableId
    {
        std::string id;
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
        float landingSpeed = 0.0f;   // Metres per second downwards, if the player landed this step (else 0)
    };

    enum class InteractionKind
    {
        Door,
        Container,
        Pickup, // Something lying there to be taken (an ItemPickup)
        Body,   // Someone dead, to be searched (their Inventory)
        Rest    // Somewhere to rest (a cot at a safe location): saves the game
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
        EntityID user = InvalidEntity; // Who last opened or shut it (whose noise it is)
        ItemID key = InvalidItem; // Locked: only whoever carries this item can open it (and nobody finds a way through it)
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
        EntityID user = InvalidEntity; // Who last opened or shut it
        std::vector<ItemStack> contents; // Its slots, as an inventory's (an empty one holds InvalidItem)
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

    // What a weapon is doing. Bolt actions are worked by hand after every
    // shot, and rounds are pressed into the magazine one at a time; a
    // pistol's magazine is drawn and another seated; a knife strikes.
    enum class FirearmAction
    {
        Ready,        // Bolt closed; can fire (or click, if the chamber is empty)
        Recovering,   // Just fired; the shooter brings the rifle back down
        OpeningBolt,  // Lift and pull back; the spent case is thrown out at the end
        Loading,      // Bolt open: pressing a round into the magazine
        ClosingBolt,  // Push forward and turn down, chambering a round if there is one
        MagazineOut,  // A pistol: the magazine drawn out...
        MagazineIn,   // ...and one with rounds in it seated
        Racking,      // The slide pulled back and let go, chambering a round
        Striking      // A knife: thrust out and drawn back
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

        float aimBlend = 0.0f;     // 0 = from the hip, 1 = sights at the eye
        float lowered = 0.0f;      // 0 = ready, 1 = carried low to run with (it can't be aimed or fired)
        float recoilPitch = 0.0f;  // Kick still to be pulled back down (radians)
        float swayTime = 0.0f;     // Drives the aiming sway
        float swayScale = 1.0f;    // Set by the holder each step: injured arms waver more...
        float handlingScale = 1.0f; // ...and work the bolt, load and aim more slowly
        Attachments fitted = 0;    // What is fitted to it (bits: see AttachmentBit), and what that does (see FitAttachments):
        bool suppressed = false;   // a suppressor at the muzzle (its sound, no flash)...
        float muzzleExtra = 0.0f;  // ...which puts the muzzle this much further forward,
        float noiseScale = 1.0f;   // the shot heard from this much of the distance,
        float velocityScale = 1.0f; // the bullet leaving this much as fast,
        float recoilScale = 1.0f;  // the kick this much as hard;
        float zoom = 1.0f;         // a sight: things look this many times nearer through it,
        float aimTimeScale = 1.0f; // it takes this much longer to bring to the eye,
        float opticSway = 1.0f;    // and its picture wavers this much more
        bool struck = false;       // A knife: this strike has landed (or missed) already
        std::uint32_t shotsFired = 0;
        std::uint32_t randomState = 0x9E3779B9u; // Spread and recoil (deterministic per firearm)
    };
}
