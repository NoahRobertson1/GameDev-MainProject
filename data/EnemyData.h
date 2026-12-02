#pragma once

// The scavengers: how they notice the player and how they behave. Data
// only: data/enemies.json is read into these structs by src/ai/EnemyLoader,
// and the behaviour lives in src/ai/. Distances are metres, times seconds,
// angles radians.

#include "data/HealthData.h"
#include "data/ItemData.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace game
{
    // What a scavenger says (or cries out) as it goes: a shouted line when
    // something happens. Each is a sound "voice_<voice>_<line>" in
    // data/sounds.json (the line's name as below).
    enum class VoiceLine : std::uint8_t
    {
        Suspicious, // Heard or glimpsed something: "Hello?", "Who's there?"
        Spotted,    // Sees the player: "Contact!", "Over there!"
        Reloading,
        Moving,     // Leaving cover for other cover
        Searching,  // Lost the player, going to look: "Where'd he go?"
        GivingUp,   // Calming down again: "Must have been nothing."
        Hurt,       // Hit: a cry of pain
        Dying,      // Killed (unless shot in the head): a last groan
        Killed,     // Has killed the player: "Got him."
        Count
    };

    inline constexpr std::size_t VoiceLineCount = static_cast<std::size_t>(VoiceLine::Count);
    inline constexpr std::array<std::string_view, VoiceLineCount> VoiceLineNames{
        "suspicious", "spotted", "reloading", "moving", "searching", "giving_up", "hurt", "dying", "killed"
    };

    struct VoiceDefinition
    {
        std::vector<std::string> voices; // Each scavenger speaks with one of these (in turn); none: they are silent
        float quietTime = 3.0f;          // Seconds at least between two lines (except seeing the player, pain and a kill)
        std::array<float, VoiceLineCount> chance{ 0.6f, 0.9f, 0.7f, 0.5f, 0.7f, 0.6f, 1.0f, 1.0f, 0.8f }; // Of saying each, when it happens
    };

    // How a scavenger notices the player: by sight, gradually, and by
    // hearing the noises the player makes; and how long it remembers.
    struct PerceptionDefinition
    {
        // Sight
        float eyeHeight = 1.6f;         // Standing (crouched: crouchedEyeHeight)
        float crouchedEyeHeight = 1.0f;
        float viewAngle = 1.05f;        // Half the width of its sharp central view (~60 degrees each side)...
        float peripheralAngle = 1.75f;  // ...and of the edge of its sight (~100 degrees), where it notices less
        float peripheralRate = 0.3f;    // How much slower it notices at the edge of its sight
        float sightRange = 140.0f;      // It never sees further than this
        // Fog: noticing slows as the fog hides the player (by how much of them
        // shows through it, as the player sees things: see world/Fog), and
        // with less than this showing it cannot make them out at all, even
        // alerted (it loses them, and searches where they were).
        float minClarity = 0.12f;
        // Seconds it takes to spot a fully visible, standing, walking
        // person dead ahead: spotTime + spotTimePerMetre * distance.
        float spotTime = 0.4f;
        float spotTimePerMetre = 0.08f;
        float stillRate = 0.6f;         // Noticing someone standing still is this much slower...
        float runningRate = 1.7f;       // ...and someone running this much faster (walking is 1)
        float crouchedRate = 0.55f;     // Someone crouched is this much harder to make out
        float suspiciousAt = 0.3f;      // Awareness (0..1) at which it is suspicious: it stops and looks...
        float forgetRate = 0.12f;       // ...and per second it loses this much while seeing nothing (before it is alerted)

        // Hearing: a noise is heard within its radius times hearingScale;
        // how much it raises suspicion falls off with distance.
        float hearingScale = 1.0f;
        float footstepSuspicion = 0.6f; // A footstep right beside it (less further off)
        float doorSuspicion = 0.7f;     // A door opened or shut nearby
        float heardError = 0.12f;       // Where a sound came from is only known to within this share of its distance
        // A shot is heard a long way off, but only one within gunshotAlertRange
        // metres alerts it and tells it where to go; one further away than
        // that is shooting somewhere, and makes it uneasy
        // (distantShotSuspicion) and no more.
        float gunshotAlertRange = 200.0f;
        float distantShotSuspicion = 0.4f;
        // Fighting together: the members of a group pass on what they know
        // when near one another (GroupDefinition); further off, and between
        // groups, they hear each other's shots and come towards them.

        // Information: what it knows of where the player is gets less sure
        // with time, as they may have moved: its uncertainty (metres) is how
        // far off it was when learned, plus driftSpeed for every second
        // since, up to maxUncertainty. Something new is believed over what it
        // has when it is no less sure. Confidence (0..1) is e^-(uncertainty /
        // confidenceRange): 1 seen now, about a third once 25 m unsure.
        float driftSpeed = 1.5f;        // Metres per second (a careful walk)
        float maxUncertainty = 60.0f;
        float confidenceRange = 25.0f;
        float toldError = 3.0f;         // Told where by another: this much less exact than they knew it
        float teammateShotError = 20.0f; // Another's shots heard: the player is somewhere about there, give or take this
        float leadTime = 3.0f;          // Seen moving: for this long after, they are expected to have kept going that way

        // Their dead: one lying within this far, in its central view and not
        // hidden by anything (or the fog), is noticed at a look. Unless it is
        // already alerted that alerts it: the player is, or was, somewhere
        // within bodyError metres of there.
        float bodySightRange = 30.0f;
        float bodyError = 25.0f;

        // Memory: once alerted (it has seen the player clearly, been shot at,
        // or heard a shot), it knows something is up for this long after it
        // last saw or heard them, then calms down again.
        float memory = 45.0f;
        float updateInterval = 0.1f;    // Seconds between looks (spread over the scavengers)
        float turnSpeed = 3.0f;         // Radians per second it turns to face what it noticed
    };

    // What a scavenger does about it.
    struct BehaviourDefinition
    {
        // Calm
        float wanderRadius = 25.0f;     // Without a patrol, it wanders this far from where it started...
        float wanderPause = 6.0f;       // ...pausing this long at each place
        float investigateLook = 6.0f;   // Suspicious: it goes to look, then looks round this long

        // Fighting
        float engageRange = 150.0f;     // It shoots at the player no further away than this
        float reactionTime = 0.6f;      // Seconds from seeing the player to raising the rifle and starting to aim
        float aimTime = 1.4f;           // Seconds for its aim to settle...
        float aimErrorStart = 0.026f;   // ...from this far off (radians; ~1.5 degrees)...
        float aimErrorEnd = 0.005f;     // ...to this (~0.3 degrees)
        float fogAimError = 0.03f;      // Shooting at someone half lost in the fog: up to this much more (radians,
                                        // ~1.7 degrees), as less of them shows (none in clear air)
        float trackingLag = 0.25f;      // It leads a moving target, but its aim may trail by up to this many seconds of its movement
        int shotsBeforeCover = 2;       // Shots fired in the open, while being shot at, before it takes cover
        float underFireTime = 4.0f;     // Seconds after the player last shot (at it or near it) that it counts as being shot at
        float coverRadius = 20.0f;      // How far it looks for cover
        float coverMinDistance = 8.0f;  // Cover closer than this to the player is no good
        float hideTime = 2.5f;          // In cover: seconds hidden between peeks...
        float peekTime = 3.0f;          // ...and up, looking and shooting
        int peeksBeforeMoving = 3;      // Then it moves to other cover
        float lostSightTime = 8.0f;     // Not seeing the player for this long, it goes looking for them...
        float searchRadius = 10.0f;     // ...round where they were last seen...
        int searchPoints = 4;           // ...at this many places...
        float searchLook = 3.0f;        // ...looking round this long at each
        // How far it will come after the player: no further than this from
        // where it was when it was first disturbed (it goes to look, or to
        // search, as far as that and no further; from there it can still
        // shoot at what it sees). Calm again, it goes back to what it was doing.
        float chaseRadius = 70.0f;
        float retreatHealth = 0.45f;    // Hurt below this share of its health, it falls back to cover further off
        int reserveRounds = 20;         // Loose rounds it carries

        VoiceDefinition voice;          // The file's own "voice" section
    };

    // How the members of a group work together (see ai/Groups).
    struct GroupDefinition
    {
        // A member within this many metres of another passes on what it
        // knows of the player (when it knows better), and how alarmed it is.
        float shareRadius = 25.0f;

        // Going somewhere together: the leader walks to the group's
        // objective and the others follow in a loose column behind.
        float formationSpacing = 3.0f;  // Metres between one row and the next (two abreast, 2 m either side)
        float catchUpDistance = 10.0f;  // A follower this far from its place runs to it
        float waitForDistance = 25.0f;  // The leader stops while a follower is further behind than this
        float arriveRadius = 5.0f;      // The leader this near the objective: the group is there
        float homeWait = 90.0f;         // Seconds it stays at home before setting off round its route...
        float stopWait = 30.0f;         // ...and at each stop on the way (a route may say otherwise)
        float stopRadius = 10.0f;       // At a stop, its members wander this far round it
        // After a disturbance (something looked into, a fight, a search), once
        // every member is calm again, they come back together on the leader
        // before carrying on with what the group was doing.
        float regroupRadius = 12.0f;    // All within this of the leader: together again
        float regroupTime = 45.0f;      // ...or after this long, carrying on regardless

        // Roles. The scout walks this far ahead of the leader when the
        // group travels, and goes to look when the others have only been
        // told of something (they stop and watch that way meanwhile). In a
        // fight the flanker goes for cover off to one side of where the
        // player is thought to be, about this far from them.
        float scoutLead = 12.0f;
        float flankDistance = 30.0f;

        // Losses. Once its leader knows of this share of the group dead, it
        // falls back: those further than fallBackRadius from home run back
        // there, and from then on it stays at home (no more rounds) and holds
        // there, not going out to search.
        float fallBackLosses = 0.5f;
        float fallBackRadius = 20.0f;
    };

    // The Stalker (see ai/Stalker): one figure that turns up at the edge of
    // the fog, watches the player, and is gone when they look too long. It
    // always knows where they are, and moves from place to place unseen.
    struct StalkerDefinition
    {
        PerceptionDefinition perception; // Its eye height and how fast it turns ("perception" in its section, over the scavengers' values)

        // What the player can see. Somewhere counts as in their sight when it
        // is within viewAngle of where they face (wider than the screen, to
        // be safe), not hidden by anything solid, and at least unseenClarity
        // of a figure there shows through the fog. It never moves from place
        // to place where they could see it go or arrive.
        float viewAngle = 1.2f;
        float unseenClarity = 0.03f;

        // Away: it stays at least awayDistance from the player, for between
        // absenceMin and absenceMax seconds (firstAppearance, the first time).
        float firstAppearance = 60.0f;
        float absenceMin = 90.0f;
        float absenceMax = 240.0f;
        float awayDistance = 150.0f;

        // A visit: it turns up between watchDistanceMin and watchDistanceMax
        // from the player, with a clear line to them, where at least
        // watchClarity of it shows through the fog but outside their view,
        // and stands there facing them. If they get further than observeMax
        // or out of its sight without having seen it, it turns up somewhere
        // new after about repositionPause seconds.
        float watchDistanceMin = 40.0f;
        float watchDistanceMax = 52.0f;
        float watchClarity = 0.2f;
        float observeMax = 70.0f;
        float repositionPause = 12.0f;

        // Seen: looked at for stareTime seconds, or come nearer than tooClose,
        // it leaves on foot, behind something within hideRadius or straight
        // off into the fog, and once out of sight it is gone. After
        // visitSightings such leavings, or visitTime seconds about, the visit
        // is over. Hit, it runs, and stays away twice absenceMax.
        float stareTime = 2.5f;
        float tooClose = 25.0f;
        float hideRadius = 20.0f;
        int visitSightings = 2;
        float visitTime = 150.0f;

        // Ambush. When it would next turn up it weighs an ambush instead:
        // only once it has been seen (and left) ambushAfterSightings times
        // since its last attack, attackCooldown seconds after that attack,
        // and with no scavenger alive within witnessDistance of the player.
        // It looks for somewhere between ambushDistanceMin and
        // ambushDistanceMax from them (or beside the way they are walking)
        // that they cannot see and it can get at them from: hidden behind
        // something (concealment 1), or failing that right behind them
        // (0.5). The player is distracted (1) while using something or
        // within distractedAfterShot seconds of firing, half so (0.5) while
        // running. The two average into its score: at ambushThreshold or
        // more, it sets the ambush.
        float attackCooldown = 420.0f;
        int ambushAfterSightings = 3;
        // ...or once it has come and gone ambushAfterVisits times since that
        // attack, seen or not (0: only sightings count).
        int ambushAfterVisits = 0;
        float witnessDistance = 40.0f;
        float ambushDistanceMin = 9.0f;
        float ambushDistanceMax = 16.0f;
        float distractedAfterShot = 15.0f;
        float ambushThreshold = 0.5f;
        // Waiting: hidden beside the way of a walking player, until they
        // are within lungeDistance; otherwise ambushWait seconds. Seen close
        // to, it comes at once; seen from further off, or the player gone
        // beyond ambushAbort, it gives it up.
        float lungeDistance = 7.0f;
        float ambushWait = 1.5f;
        float ambushAbort = 35.0f;
        // The attack: it runs at the player and, within strikeRange, stabs
        // (strikeDamage to the body or an arm, likely to bleed), again every
        // strikeInterval seconds. After `strikes` of them, attackTime
        // seconds, the player more than breakOffDistance off, or being hit,
        // it breaks off and runs.
        // Rhythm: what happens while it is away changes when it comes. Each
        // shot the player fires brings it shotDraws seconds sooner and each
        // kill of theirs killDraws, though never sooner than arriveAfter
        // seconds from then. It does not turn up while a fight is on: not
        // until fightQuiet seconds after a scavenger last had the player in
        // sight or fired, and then arriveAfter more. After an attack it is
        // away absenceAfterAttack seconds. Each time it has been seen and
        // left (since its last attack) it stands bolderBy metres nearer.
        float shotDraws = 30.0f;
        float killDraws = 45.0f;
        float arriveAfter = 20.0f;
        float fightQuiet = 10.0f;
        float absenceAfterAttack = 360.0f;
        float bolderBy = 5.0f;
        // Cues: turning up to watch, a twig snaps where it stands
        // (snapChance, 0..1); setting an ambush behind the player in the
        // open, likewise (ambushSnapChance). While it is about the birdsong
        // sinks by `hush` (0..1), over hushFade seconds, and comes back the
        // same way once it has gone.
        float snapChance = 0.6f;
        float ambushSnapChance = 0.5f;
        float hush = 0.6f;
        float hushFade = 6.0f;
        float strikeRange = 1.6f;
        float strikeDamage = 30.0f;
        bool strikeKills = false;       // A stab kills outright (to the chest, whatever strikeDamage is)
        // How fast it goes (metres per second): leaving and moving about,
        // running off, and coming at the player.
        float walkSpeed = 1.8f;
        float runSpeed = 6.0f;
        float attackSpeed = 8.0f;
        float strikeInterval = 1.2f;
        int strikes = 2;
        float attackTime = 12.0f;
        float breakOffDistance = 25.0f;
        WoundChances knifeWounds{ 0.5f, 0.35f, 0.0f };
    };

    // What each carries besides its rifle, found on the body once it is
    // dead: its spare rounds (BehaviourDefinition::reserveRounds) and each
    // of `items` by chance, in this many slots.
    struct CarriedDefinition
    {
        int slots = 6;
        std::vector<CarriedItem> items;
    };

    struct EnemyDefinitions
    {
        PerceptionDefinition perception;
        BehaviourDefinition behaviour;
        GroupDefinition group;
        CarriedDefinition carried;
        StalkerDefinition stalker;
    };
}
