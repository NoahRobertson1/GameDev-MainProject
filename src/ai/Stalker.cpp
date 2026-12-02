#include "ai/Stalker.h"

#include "ai/Behaviour.h"
#include "ai/Director.h"
#include "ai/Perception.h"
#include "core/Log.h"
#include "health/BodyHealth.h"
#include "navigation/NavAgent.h"
#include "navigation/NavGrid.h"
#include "world/Fog.h"
#include "world/World.h"
#include "world/WorldQuery.h"

#include <raymath.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <utility>
#include <vector>

namespace game
{
    namespace
    {
        constexpr float Pi = 3.14159265359f;
        constexpr float TwoPi = 2.0f * Pi;
        constexpr float StandingEye = 1.6f;    // Heights for judging what can be seen from where (metres above the feet)
        constexpr float PlayerChest = 1.2f;
        constexpr float CheckEvery = 1.0f;     // Seconds between looking again at where it is (away) or where to go (leaving)
        constexpr float GoneAfter = 0.5f;      // Out of the player's sight this long while leaving: it is gone
        constexpr float OutOfPlaceFor = 3.0f;  // Watching from where it can no longer watch, unseen, this long: it moves
        constexpr float RetryAppearing = 5.0f; // Nowhere to turn up: it tries again after this long
        constexpr float StareAngle = 0.6f;     // Within this of the middle of the player's view (radians) it is being looked at
        // A figure standing somewhere, as the player might see it: these heights (metres), and to either side at the chest.
        constexpr std::array<float, 4> Figure{ 0.3f, 0.9f, 1.4f, 1.75f };
        constexpr float HalfWidth = 0.3f;
        constexpr float BehindAngle = 2.0f;    // Further off the middle of the player's view than this (radians) is behind them
        constexpr float WalkingPace = 1.0f;    // Metres per second: the player moving faster than this is walking somewhere...
        constexpr float RunningPace = 3.5f;    // ...and than this, running
        constexpr float AmbushLead = 4.0f;     // Seconds ahead along the way of a walking player it looks for a place to wait
        constexpr float GiveUpWaiting = 45.0f; // Seconds in ambush before it gives it up
        constexpr float ChaseEvery = 0.1f;     // Seconds between taking a new line on a moving player
        constexpr float ChaseLead = 0.6f;      // ...aiming at where they will be this many seconds on
        constexpr std::array<BodyPart, 4> Stabbed{ BodyPart::Thorax, BodyPart::Stomach, BodyPart::LeftArm, BodyPart::RightArm };

        float NextRandom(std::uint32_t& state)
        {
            state ^= state << 13;
            state ^= state >> 17;
            state ^= state << 5;
            return static_cast<float>(state >> 8) / static_cast<float>(1u << 24);
        }

        float Flat(Vector3 a, Vector3 b)
        {
            return Vector2Distance({ a.x, a.z }, { b.x, b.z });
        }

        bool Blocked(const WorldQuery& query, Vector3 from, Vector3 to)
        {
            const Vector3 ray = Vector3Subtract(to, from);
            const float length = Vector3Length(ray);
            // By something solid, or by a thicket that hides without being solid.
            return length > 0.1f && (query.Raycast(from, ray, length - 0.1f).has_value() || query.Screened(from, to));
        }

        void Face(CharacterBody& body, Vector3 position, Vector3 target, float turnSpeed, float deltaSeconds)
        {
            if (Flat(position, target) < 0.3f)
            {
                return;
            }
            const float facing = std::atan2(target.x - position.x, target.z - position.z);
            const float turn = std::remainder(facing - body.yaw, TwoPi);
            const float most = turnSpeed * deltaSeconds;
            body.yaw = std::remainder(body.yaw + std::clamp(turn, -most, most), TwoPi);
        }

        void Stop(NavAgent& agent)
        {
            agent.hasDestination = false;
            agent.path.clear();
            agent.route.clear();
        }

        // Where the player is and looks from, and which way they face (level).
        struct PlayerView
        {
            bool alive = false;
            Vector3 feet{ 0.0f, 0.0f, 0.0f };
            Vector3 eye{ 0.0f, 0.0f, 0.0f };
            Vector3 forward{ 0.0f, 0.0f, -1.0f };
            Vector3 velocity{ 0.0f, 0.0f, 0.0f };
        };

        PlayerView ViewOfPlayer(const World& world)
        {
            PlayerView view;
            const EntityID player = world.FindPlayer();
            const Transform* transform = player != InvalidEntity ? world.Transforms().Get(player) : nullptr;
            const PlayerController* controller = player != InvalidEntity ? world.Players().Get(player) : nullptr;
            if (transform == nullptr || controller == nullptr)
            {
                return view;
            }
            const BodyHealth* health = world.BodyHealths().Get(player);
            view.alive = health == nullptr || !health->dead;
            view.feet = transform->position;
            view.eye = { view.feet.x, view.feet.y + 1.65f - 0.6f * controller->crouchBlend, view.feet.z };
            view.forward = { -std::sin(controller->yaw), 0.0f, -std::cos(controller->yaw) };
            view.velocity = controller->velocity;
            return view;
        }

        // How far off the middle of the player's view a place is (radians, on the level).
        float OffCentre(const PlayerView& view, Vector3 feet)
        {
            const Vector3 towards{ feet.x - view.feet.x, 0.0f, feet.z - view.feet.z };
            return Vector3Length(towards) < 0.5f ? 0.0f : Vector3Angle(view.forward, Vector3Normalize(towards));
        }

        bool Visible(const PlayerView& view, const WorldQuery& query, const Lighting* fog, const StalkerDefinition& definition, Vector3 feet)
        {
            if (OffCentre(view, feet) > definition.viewAngle)
            {
                return false;
            }
            const Vector3 chest{ feet.x, feet.y + PlayerChest, feet.z };
            if (fog != nullptr && FogClarity(*fog, view.eye, chest) < definition.unseenClarity)
            {
                return false;
            }
            for (const float height : Figure)
            {
                if (!Blocked(query, view.eye, { feet.x, feet.y + height, feet.z }))
                {
                    return true;
                }
            }
            Vector3 across = Vector3CrossProduct({ feet.x - view.eye.x, 0.0f, feet.z - view.eye.z }, { 0.0f, 1.0f, 0.0f });
            across = Vector3Length(across) > 0.01f ? Vector3Scale(Vector3Normalize(across), HalfWidth) : Vector3{ HalfWidth, 0.0f, 0.0f };
            return !Blocked(query, view.eye, Vector3Add(chest, across)) || !Blocked(query, view.eye, Vector3Subtract(chest, across));
        }

        // Whether someone crouched at `feet` is hidden from the player's eye, whichever way they look: knees, chest and
        // head behind something solid, and a shoulder at least (a trunk hides a crouched figure, near enough).
        bool Occluded(const PlayerView& view, const WorldQuery& query, Vector3 feet)
        {
            for (const float height : { 0.3f, 0.7f, 1.05f })
            {
                if (!Blocked(query, view.eye, { feet.x, feet.y + height, feet.z }))
                {
                    return false;
                }
            }
            const Vector3 chest{ feet.x, feet.y + 0.7f, feet.z };
            Vector3 across = Vector3CrossProduct({ feet.x - view.eye.x, 0.0f, feet.z - view.eye.z }, { 0.0f, 1.0f, 0.0f });
            across = Vector3Length(across) > 0.01f ? Vector3Scale(Vector3Normalize(across), 0.2f) : Vector3{ 0.2f, 0.0f, 0.0f };
            return Blocked(query, view.eye, Vector3Add(chest, across)) || Blocked(query, view.eye, Vector3Subtract(chest, across));
        }

        float PathLength(const std::vector<Vector3>& path)
        {
            float length = 0.0f;
            for (std::size_t i = 1; i < path.size(); ++i)
            {
                length += Flat(path[i - 1], path[i]);
            }
            return length;
        }

        struct Context
        {
            World& world;
            const NavGrid& grid;
            const WorldQuery& query;
            const Lighting* fog;
            EntityID entity;
            Stalker& stalker;
            NavAgent& agent;
            CharacterBody& body;
            Transform& transform;
            PlayerView view;
        };

        // It is somewhere else, just like that (only ever done unseen: see the callers).
        void Relocate(Context& c, Vector3 to)
        {
            c.transform.position = to;
            c.body.previousPosition = to;
            c.body.yaw = std::atan2(c.view.feet.x - to.x, c.view.feet.z - to.z); // Facing the player
            c.body.previousYaw = c.body.yaw;
            c.body.moveSpeed = 0.0f;
            Stop(c.agent);
            c.agent.velocity = { 0.0f, 0.0f, 0.0f };
            c.agent.running = false;
            c.agent.crouched = false;
        }

        // Somewhere far from the player, where they cannot see: the furthest of a few tries.
        std::optional<Vector3> FarAway(Context& c)
        {
            const StalkerDefinition& definition = c.stalker.definition;
            std::optional<Vector3> best;
            float bestDistance = 0.0f;
            for (int i = 0; i < 16; ++i)
            {
                const float angle = NextRandom(c.stalker.randomState) * TwoPi;
                const float distance = definition.awayDistance * (1.0f + 0.5f * NextRandom(c.stalker.randomState));
                const int cell = c.grid.NearestWalkable({ c.view.feet.x + std::cos(angle) * distance, c.view.feet.y,
                                                          c.view.feet.z + std::sin(angle) * distance }, 8.0f);
                if (cell < 0)
                {
                    continue;
                }
                const Vector3 point = c.grid.CellCentre(cell);
                const float away = Flat(point, c.view.feet);
                if (away > bestDistance && !Visible(c.view, c.query, c.fog, definition, point))
                {
                    best = point;
                    bestDistance = away;
                }
            }
            return best;
        }

        // On foot, out of the player's sight: behind something near, or failing that (or fleeing) straight away from them.
        void Leave(Context& c, bool running)
        {
            const StalkerDefinition& definition = c.stalker.definition;
            const Vector3 position = c.transform.position;
            if (!c.stalker.fleeing)
            {
                if (const std::optional<CoverSpot> cover = FindCover(c.grid, c.query, position, c.view.feet, definition.hideRadius,
                                                                     definition.tooClose * 0.5f, std::nullopt, false))
                {
                    SendTo(c.world, c.entity, cover->hide, running);
                    return;
                }
            }
            Vector3 direction{ position.x - c.view.feet.x, 0.0f, position.z - c.view.feet.z };
            direction = Vector3Length(direction) > 0.1f ? Vector3Normalize(direction) : Vector3{ 0.0f, 0.0f, 1.0f };
            for (const float turn : { 0.0f, 0.5f, -0.5f, 1.0f, -1.0f })
            {
                const Vector3 way = Vector3RotateByAxisAngle(direction, { 0.0f, 1.0f, 0.0f }, turn);
                const Vector3 point{ position.x + way.x * 40.0f, position.y, position.z + way.z * 40.0f };
                if (const int cell = c.grid.NearestWalkable(point, 6.0f); cell >= 0 && c.grid.FindPath(position, c.grid.CellCentre(cell)))
                {
                    SendTo(c.world, c.entity, c.grid.CellCentre(cell), true);
                    return;
                }
            }
        }

        void Enter(Context& c, StalkerState state)
        {
            Stalker& stalker = c.stalker;
            const StalkerDefinition& definition = stalker.definition;
            if (stalker.state != state)
            {
                Log::Info("Stalker: {} (at {:.0f}, {:.0f}; the player {:.0f} m off)", ToString(state), c.transform.position.x,
                          c.transform.position.z, Flat(c.transform.position, c.view.feet));
            }
            stalker.state = state;
            stalker.stateTime = 0.0f;
            stalker.replan = 0.0f;
            stalker.stared = 0.0f;
            stalker.unseenFor = 0.0f;
            c.agent.hold = false;
            c.agent.crouched = false;
            switch (state)
            {
            case StalkerState::Dormant:
                // The visit is over: away for a long while (longer still if it was hurt).
                stalker.visits += stalker.visitTime > 0.0f ? 1 : 0;
                stalker.pause = definition.absenceMin + (definition.absenceMax - definition.absenceMin) * NextRandom(stalker.randomState);
                if (stalker.attacked)
                {
                    stalker.pause = std::max(stalker.pause, definition.absenceAfterAttack);
                }
                stalker.attacked = false;
                if (stalker.hurt)
                {
                    stalker.pause = definition.absenceMax * 2.0f;
                }
                stalker.departures = 0;
                stalker.visitTime = 0.0f;
                stalker.hurt = false;
                stalker.fleeing = false;
                Stop(c.agent);
                break;
            case StalkerState::Repositioning:
                stalker.pause = definition.repositionPause * (0.6f + 0.8f * NextRandom(stalker.randomState));
                stalker.fleeing = false;
                Stop(c.agent);
                break;
            case StalkerState::Observing:
                Stop(c.agent);
                break;
            case StalkerState::Concealing:
                Leave(c, Flat(c.transform.position, c.view.feet) < definition.tooClose);
                break;
            case StalkerState::Retreating:
                stalker.fleeing = true;
                Leave(c, true);
                break;
            case StalkerState::PreparingAmbush:
                Stop(c.agent);
                break;
            case StalkerState::Attacking:
                stalker.memory.timeSinceLastAttack = 0.0f;
                stalker.attacked = true;
                stalker.sightings = 0;
                stalker.visits = 0;
                stalker.strikes = 0;
                stalker.strikeWait = 0.3f;
                break;
            default:
                break;
            }
        }
    }

    std::optional<AmbushPlan> EvaluateAmbush(const World& world, const NavGrid& grid, const WorldQuery& query, const Lighting* fog,
                                             const Stalker& stalker, std::uint32_t& random)
    {
        const StalkerDefinition& definition = stalker.definition;
        const PlayerView view = ViewOfPlayer(world);
        // Its history: seen often enough since it last attacked, and that long enough ago.
        const bool seenEnough = stalker.sightings >= definition.ambushAfterSightings;
        const bool comeEnough = definition.ambushAfterVisits > 0 && stalker.visits >= definition.ambushAfterVisits;
        if (!view.alive || (!seenEnough && !comeEnough) || stalker.memory.timeSinceLastAttack < definition.attackCooldown)
        {
            return std::nullopt;
        }
        // Exposure: not with their guns about.
        bool witnessed = false;
        world.Brains().ForEach([&](EntityID entity, const Brain&) {
            const BodyHealth* health = world.BodyHealths().Get(entity);
            const Transform* transform = world.Transforms().Get(entity);
            witnessed = witnessed || ((health == nullptr || !health->dead) && transform != nullptr &&
                                      Flat(transform->position, view.feet) < definition.witnessDistance);
        });
        if (witnessed)
        {
            return std::nullopt;
        }
        // The player's distraction: busy with something, just been shooting, or running.
        const EntityID player = world.FindPlayer();
        const float speed = std::hypot(view.velocity.x, view.velocity.z);
        float distraction = speed > RunningPace ? 0.5f : 0.0f;
        if (world.ItemUses().Has(player))
        {
            distraction = 1.0f;
        }
        const double now = world.GetSimulationTime();
        for (const WorldEvent& event : world.WorldEvents())
        {
            if (event.type == WorldEventType::Gunshot && event.source == player && now - event.time <= definition.distractedAfterShot)
            {
                distraction = 1.0f;
            }
        }

        // Where: round them, or for someone walking, beside the way they are going.
        const bool walking = speed > WalkingPace;
        const Vector3 ahead = walking ? Vector3{ view.feet.x + view.velocity.x * AmbushLead, view.feet.y, view.feet.z + view.velocity.z * AmbushLead }
                                      : view.feet;
        struct Candidate
        {
            AmbushPlan plan;
            float away;
        };
        std::vector<Candidate> candidates;
        constexpr int Directions = 24;
        constexpr int Rings = 4;
        const float start = NextRandom(random) * TwoPi;
        for (int pass = 0; pass < (walking ? 2 : 1); ++pass)
        {
            const bool beside = pass == 1; // The second time round: beside their way ahead
            const Vector3 centre = beside ? ahead : view.feet;
            const float nearest = beside ? 3.0f : definition.ambushDistanceMin;
            const float furthest = beside ? 7.0f : definition.ambushDistanceMax;
            for (int d = 0; d < Directions * Rings; ++d)
            {
                const float angle = start + TwoPi * static_cast<float>(d / Rings) / static_cast<float>(Directions);
                const float distance = nearest + (furthest - nearest) * (static_cast<float>(d % Rings) + NextRandom(random)) /
                                                     static_cast<float>(Rings);
                const int cell = grid.NearestWalkable({ centre.x + std::cos(angle) * distance, view.feet.y, centre.z + std::sin(angle) * distance },
                                                      1.0f);
                if (cell < 0)
                {
                    continue;
                }
                const Vector3 point = grid.CellCentre(cell);
                const float away = Flat(point, view.feet);
                if (away < definition.ambushDistanceMin || away > definition.ambushAbort * 0.8f || Visible(view, query, fog, definition, point))
                {
                    continue;
                }
                // Concealment: behind something (they could look straight at it), or at least right behind them.
                const bool hidden = Occluded(view, query, point);
                if (!hidden && (OffCentre(view, point) < BehindAngle || away > definition.ambushDistanceMax))
                {
                    continue;
                }
                candidates.push_back({ AmbushPlan{ point, hidden, 0.5f * (hidden ? 1.0f : 0.5f) + 0.5f * distraction }, away });
            }
        }
        // The best hidden, then the nearest, that it can get at them from without going a long way round.
        std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
            return a.plan.hidden != b.plan.hidden ? a.plan.hidden : a.away < b.away;
        });
        int tried = 0;
        for (const Candidate& candidate : candidates)
        {
            const std::optional<std::vector<Vector3>> path = grid.FindPath(candidate.plan.spot, view.feet);
            if (path && PathLength(*path) <= candidate.away * 2.0f + 4.0f)
            {
                return candidate.plan;
            }
            if (++tried >= 8)
            {
                break;
            }
        }
        return std::nullopt;
    }

    std::string_view ToString(StalkerState state)
    {
        switch (state)
        {
        case StalkerState::Dormant: return "away";
        case StalkerState::Observing: return "observing";
        case StalkerState::Following: return "following";
        case StalkerState::Repositioning: return "repositioning";
        case StalkerState::Concealing: return "concealing";
        case StalkerState::Searching: return "searching";
        case StalkerState::PreparingAmbush: return "preparing ambush";
        case StalkerState::Attacking: return "attacking";
        case StalkerState::Retreating: return "retreating";
        case StalkerState::LostContact: return "lost contact";
        }
        return "?";
    }

    void PrepareStalker(World& world, const StalkerDefinition& definition)
    {
        world.Stalkers().ForEach([&](EntityID entity, Stalker& stalker) {
            stalker.definition = definition;
            stalker.state = StalkerState::Dormant;
            stalker.pause = definition.firstAppearance;
            stalker.randomState = (0x7F4A7C15u ^ (static_cast<std::uint32_t>(entity) * 2654435761u)) | 1u;
            Perception perception;
            perception.definition = definition.perception;
            perception.nextLook = definition.perception.updateInterval * 0.5f;
            world.Perceptions().Set(entity, perception);
        });
    }

    void SetStalkerSites(World& world, const std::vector<Vector3>& sites)
    {
        world.Stalkers().ForEach([&](EntityID, Stalker& stalker) { stalker.sites = sites; });
    }

    void HoldStalker(World& world)
    {
        world.Stalkers().ForEach([](EntityID, Stalker& stalker) { stalker.held = true; });
    }

    void WakeStalker(World& world)
    {
        world.Stalkers().ForEach([](EntityID, Stalker& stalker) {
            if (stalker.held)
            {
                stalker.held = false;
                Log::Info("Stalker: let loose (due in {:.0f} s)", stalker.pause);
            }
        });
    }

    bool StalkerHeld(const World& world)
    {
        bool held = false;
        world.Stalkers().ForEach([&](EntityID, const Stalker& stalker) { held = held || stalker.held; });
        return held;
    }

    StalkerPresence PresenceOfStalker(const World& world)
    {
        StalkerPresence presence;
        const EntityID player = world.FindPlayer();
        const BodyHealth* health = player != InvalidEntity ? world.BodyHealths().Get(player) : nullptr;
        if (health != nullptr && health->dead)
        {
            return presence; // Nothing beats
        }
        world.Stalkers().ForEach([&](EntityID, const Stalker& stalker) {
            presence.attacked = presence.attacked || stalker.state == StalkerState::Attacking;
            presence.stalked = presence.stalked || stalker.state == StalkerState::Observing || stalker.state == StalkerState::Concealing ||
                               stalker.state == StalkerState::Retreating || stalker.state == StalkerState::PreparingAmbush;
        });
        return presence;
    }

    void StalkerAttacksNow(World& world)
    {
        world.Stalkers().ForEach([&](EntityID entity, Stalker& stalker) {
            stalker.state = StalkerState::Attacking;
            stalker.stateTime = 0.0f;
            stalker.replan = 0.0f;
            stalker.strikes = 0;
            stalker.strikeWait = 0.3f;
            stalker.attacked = true;
            stalker.charge = true; // From far off it would give up at once: UpdateStalker brings it within reach first
            stalker.held = false;
            stalker.memory.timeSinceLastAttack = 0.0f;
            if (NavAgent* agent = world.NavAgents().Get(entity))
            {
                agent->hold = false;
                agent->crouched = false;
            }
        });
    }

    bool StalkerComesNow(World& world)
    {
        bool sent = false;
        world.Stalkers().ForEach([&](EntityID, Stalker& stalker) {
            if (stalker.state == StalkerState::Dormant || stalker.state == StalkerState::Repositioning)
            {
                stalker.held = false;
                stalker.summoned = true;
                stalker.pause = 0.0f;
                sent = true;
            }
        });
        return sent;
    }

    void ArmStalker(World& world, const FirearmDefinition& knife)
    {
        world.Stalkers().ForEach([&](EntityID, Stalker& stalker) {
            stalker.blade = knife.viewModel;
            stalker.bladeGrip = knife.hands.right;
        });
    }

    EntityID FindStalker(const World& world)
    {
        EntityID found = InvalidEntity;
        world.Stalkers().ForEach([&](EntityID entity, const Stalker&) { found = found == InvalidEntity ? entity : found; });
        return found;
    }

    bool VisibleToPlayer(const World& world, const WorldQuery& query, const Lighting* fog, const StalkerDefinition& definition, Vector3 feet)
    {
        const PlayerView view = ViewOfPlayer(world);
        return view.alive && Visible(view, query, fog, definition, feet);
    }

    std::optional<Vector3> FindWatchSpot(const World& world, const NavGrid& grid, const WorldQuery& query, const Lighting* fog,
                                         const StalkerDefinition& definition, std::uint32_t& random, float nearer)
    {
        const PlayerView view = ViewOfPlayer(world);
        if (!view.alive)
        {
            return std::nullopt;
        }
        // Bolder: nearer than usual, but never so near that it would leave at once.
        nearer = std::clamp(nearer, 0.0f, std::max(0.0f, definition.watchDistanceMin - definition.tooClose - 3.0f));
        float nearest = definition.watchDistanceMin - nearer;
        float furthest = definition.watchDistanceMax - nearer;
        const Vector3 chest{ view.feet.x, view.feet.y + PlayerChest, view.feet.z };
        std::vector<Vector3> spots;
        constexpr int Directions = 24;
        const float start = NextRandom(random) * TwoPi;
        // In thick woods there may be no clear line from so far off: then from nearer, a band at a
        // time, down to as near as it will stand.
        const float band = std::max(furthest - nearest, 4.0f);
        const float least = definition.tooClose + 3.0f;
        for (; spots.empty() && furthest > least; furthest = nearest, nearest = std::max(nearest - band, least))
        {
        for (int d = 0; d < Directions; ++d)
        {
            const float angle = start + TwoPi * static_cast<float>(d) / static_cast<float>(Directions);
            const float distance = nearest + (furthest - nearest) * NextRandom(random);
            const int cell = grid.NearestWalkable({ view.feet.x + std::cos(angle) * distance, view.feet.y, view.feet.z + std::sin(angle) * distance },
                                                  2.0f);
            if (cell < 0)
            {
                continue;
            }
            const Vector3 point = grid.CellCentre(cell);
            const Vector3 eye{ point.x, point.y + StandingEye, point.z };
            // A clear line to them, and enough of it would show through the fog when they turn; but not in their sight now.
            if (Blocked(query, eye, chest) || (fog != nullptr && FogClarity(*fog, view.eye, eye) < definition.watchClarity) ||
                Visible(view, query, fog, definition, point))
            {
                continue;
            }
            spots.push_back(point);
        }
        }
        if (spots.empty())
        {
            return std::nullopt;
        }
        // Rather to one side than right behind them: a turn of the head finds it.
        std::sort(spots.begin(), spots.end(), [&](Vector3 a, Vector3 b) { return OffCentre(view, a) < OffCentre(view, b); });
        const std::size_t among = std::min<std::size_t>(spots.size(), 4);
        return spots[static_cast<std::size_t>(NextRandom(random) * static_cast<float>(among)) % among];
    }

    bool FightGoingOn(const World& world, float quiet)
    {
        const double now = world.GetSimulationTime();
        const EntityID player = world.FindPlayer();
        for (const std::pair<EntityID, double>& saw : world.Director().lastSaw)
        {
            const BodyHealth* health = world.BodyHealths().Get(saw.first);
            if (now - saw.second <= quiet && world.Brains().Has(saw.first) && (health == nullptr || !health->dead))
            {
                return true;
            }
        }
        for (const WorldEvent& event : world.WorldEvents())
        {
            if (event.type == WorldEventType::Gunshot && event.source != player && now - event.time <= quiet)
            {
                return true;
            }
        }
        return false;
    }

    StalkerHush HushForStalker(const World& world)
    {
        StalkerHush hush;
        world.Stalkers().ForEach([&](EntityID entity, const Stalker& stalker) {
            const BodyHealth* health = world.BodyHealths().Get(entity);
            hush.fade = stalker.definition.hushFade;
            if (stalker.state != StalkerState::Dormant && (health == nullptr || !health->dead))
            {
                hush.amount = std::max(hush.amount, stalker.definition.hush);
            }
        });
        return hush;
    }

    void UpdateStalker(World& world, const NavGrid& grid, const WorldQuery& query, float deltaSeconds, const Lighting* fog, bool active)
    {
        const double now = world.GetSimulationTime();
        const PlayerView view = ViewOfPlayer(world);
        const EntityID player = world.FindPlayer();
        std::vector<EntityID> stalkers;
        world.Stalkers().ForEach([&](EntityID entity, const Stalker&) { stalkers.push_back(entity); });
        for (const EntityID entity : stalkers)
        {
            Stalker& stalker = *world.Stalkers().Get(entity);
            NavAgent* agent = world.NavAgents().Get(entity);
            CharacterBody* body = world.Characters().Get(entity);
            Transform* transform = world.Transforms().Get(entity);
            if (agent == nullptr || body == nullptr || transform == nullptr)
            {
                continue;
            }
            const BodyHealth* health = world.BodyHealths().Get(entity);
            if ((health != nullptr && health->dead) || world.Ragdolls().Has(entity))
            {
                Stop(*agent);
                continue;
            }
            const StalkerDefinition& definition = stalker.definition;
            if (stalker.state != StalkerState::Dormant && stalker.state != StalkerState::Repositioning)
            {
                stalker.summoned = false; // It has come
            }
            Context c{ world, grid, query, fog, entity, stalker, *agent, *body, *transform, view };
            const Vector3 position = transform->position;
            const float away = Flat(position, view.feet);
            if (std::exchange(stalker.charge, false) && view.alive && away > definition.breakOffDistance * 0.8f)
            {
                // Told to come at them from too far off to (development): first to somewhere within reach,
                // out of their sight if there is such a place, and from there next step.
                std::optional<Vector3> unseen;
                std::optional<Vector3> any;
                constexpr int Directions = 24;
                const float start = NextRandom(stalker.randomState) * TwoPi;
                for (int d = 0; d < Directions && !unseen; ++d)
                {
                    const float angle = start + TwoPi * static_cast<float>(d) / static_cast<float>(Directions);
                    const float distance = definition.breakOffDistance * (0.55f + 0.2f * NextRandom(stalker.randomState));
                    const int cell = grid.NearestWalkable({ view.feet.x + std::cos(angle) * distance, view.feet.y, view.feet.z + std::sin(angle) * distance },
                                                          2.0f);
                    if (cell < 0)
                    {
                        continue;
                    }
                    const Vector3 point = grid.CellCentre(cell);
                    if (Flat(point, view.feet) < definition.strikeRange * 3.0f)
                    {
                        continue;
                    }
                    any = any ? any : point;
                    if (!Visible(view, query, fog, definition, point))
                    {
                        unseen = point;
                    }
                }
                if (const std::optional<Vector3> spot = unseen ? unseen : any)
                {
                    Relocate(c, *spot);
                    stalker.stateTime = 0.0f;
                    Log::Info("Stalker: brought within reach to attack ({:.0f} m off{})", Flat(*spot, view.feet), unseen ? ", unseen" : "");
                    continue;
                }
            }
            const bool hunting = active && view.alive;
            const bool visible = view.alive && Visible(view, query, fog, definition, position);
            const bool hasSight = !Blocked(query, { position.x, position.y + StandingEye, position.z },
                                           { view.feet.x, view.feet.y + PlayerChest, view.feet.z });
            stalker.stateTime += deltaSeconds;

            // What it knows: where they are, always.
            StalkerMemory& memory = stalker.memory;
            memory.timeSinceLastSeen = hasSight && hunting ? 0.0f : memory.timeSinceLastSeen + deltaSeconds;
            memory.timeSinceLastHeard += deltaSeconds;
            memory.timeSinceLastEncounter += deltaSeconds;
            memory.timeSinceLastAttack += deltaSeconds;
            if (hunting)
            {
                memory.knows = true;
                memory.known.position = view.feet;
                memory.known.velocity = { view.velocity.x, 0.0f, view.velocity.z };
                memory.known.error = 0.0f;
                memory.known.time = now;
                memory.known.seen = hasSight;
                memory.known.kind = InformationSource::Seen;
                memory.lastKnownPosition = view.feet;
                memory.estimatedPlayerVelocity = memory.known.velocity;
                memory.positionConfidence = 1.0f;
                memory.velocityConfidence = 1.0f;
            }

            // What has happened since it last took stock: the player's shots and kills draw it.
            float drawn = 0.0f;
            for (const WorldEvent& event : world.WorldEvents())
            {
                if (event.time > stalker.eventsUpTo && event.source == player && player != InvalidEntity)
                {
                    drawn += event.type == WorldEventType::Gunshot ? definition.shotDraws
                             : event.type == WorldEventType::EnemyKilled ? definition.killDraws : 0.0f;
                }
            }
            stalker.eventsUpTo = now;

            const bool around = stalker.state == StalkerState::Observing || stalker.state == StalkerState::Concealing ||
                                stalker.state == StalkerState::Retreating || stalker.state == StalkerState::PreparingAmbush ||
                                stalker.state == StalkerState::Attacking;
            stalker.strikeWait = std::max(0.0f, stalker.strikeWait - deltaSeconds);
            // Its own pace: faster than anyone, and faster still coming at them.
            agent->walkSpeed = definition.walkSpeed;
            agent->runSpeed = stalker.state == StalkerState::Attacking ? definition.attackSpeed : definition.runSpeed;
            // The knife comes up as it goes for them, and down again after.
            stalker.strikeAge += deltaSeconds;
            const float up = stalker.state == StalkerState::Attacking ? 1.0f : 0.0f;
            stalker.bladeUp += std::clamp(up - stalker.bladeUp, -2.0f * deltaSeconds, 5.0f * deltaSeconds);
            if (around)
            {
                stalker.visitTime += deltaSeconds;
            }

            // Hit: it runs, and stays away a long time.
            if (health != nullptr && health->hits != stalker.hitsTaken)
            {
                stalker.hitsTaken = health->hits;
                stalker.hurt = true;
                Enter(c, StalkerState::Retreating);
            }
            // Shot at while it could not be hurt (watching, following): it goes, as if seen.
            if (stalker.shotAt)
            {
                stalker.shotAt = false;
                if (stalker.state == StalkerState::Observing || stalker.state == StalkerState::Following ||
                    stalker.state == StalkerState::Searching)
                {
                    Enter(c, StalkerState::Concealing);
                }
            }
            // Nobody to stalk (the player dead, or being left alone): away, as soon as it can go unseen.
            if (!hunting && around && !visible)
            {
                if (const std::optional<Vector3> far = view.alive ? FarAway(c) : std::nullopt)
                {
                    Relocate(c, *far);
                }
                Enter(c, StalkerState::Dormant);
            }

            switch (stalker.state)
            {
            case StalkerState::Dormant:
            case StalkerState::Repositioning:
            {
                agent->hold = true;
                if (!hunting)
                {
                    break;
                }
                // Come upon where it was keeping away (they walked into its wood): it does not stand there to be looked at.
                if (visible && away < definition.observeMax)
                {
                    Enter(c, StalkerState::Concealing);
                    break;
                }
                // Keeping well away meanwhile (unseen).
                stalker.replan -= deltaSeconds;
                if (stalker.replan <= 0.0f)
                {
                    stalker.replan = CheckEvery;
                    if (away < definition.awayDistance * 0.7f && !visible)
                    {
                        if (const std::optional<Vector3> far = FarAway(c); far && Flat(*far, view.feet) > away)
                        {
                            Relocate(c, *far);
                        }
                    }
                }
                if (stalker.held && stalker.state == StalkerState::Dormant)
                {
                    break; // Not yet let loose
                }
                // It comes on the way from one place to the next: while they are at one, it waits.
                if (!stalker.summoned && std::any_of(stalker.sites.begin(), stalker.sites.end(), [&](const Vector3& site) {
                        return std::hypot(view.feet.x - site.x, view.feet.z - site.y) < site.z;
                    }))
                {
                    break;
                }
                stalker.pause -= deltaSeconds;
                if (stalker.state == StalkerState::Dormant && drawn > 0.0f && stalker.pause > definition.arriveAfter)
                {
                    stalker.pause = std::max(definition.arriveAfter, stalker.pause - drawn);
                    Log::Info("Stalker: drawn, {:.0f} s sooner (now in {:.0f} s)", drawn, stalker.pause);
                }
                // Not into a fight: once it has been quiet a while.
                if (!stalker.summoned && stalker.pause < definition.arriveAfter && FightGoingOn(world, definition.fightQuiet))
                {
                    stalker.pause = definition.arriveAfter;
                }
                if (stalker.pause <= 0.0f && !visible)
                {
                    // It turns up: close and unseen, to come at them, if things favour that...
                    if (const std::optional<AmbushPlan> ambush = EvaluateAmbush(world, grid, query, fog, stalker, stalker.randomState);
                        ambush && ambush->score >= definition.ambushThreshold)
                    {
                        Log::Info("Stalker: sets an ambush {} (score {:.2f})", ambush->hidden ? "from hiding" : "from behind", ambush->score);
                        Relocate(c, ambush->spot);
                        if (!ambush->hidden && NextRandom(stalker.randomState) < definition.ambushSnapChance)
                        {
                            world.EmitSound("twig_snap", { ambush->spot.x, ambush->spot.y + 0.1f, ambush->spot.z });
                        }
                        stalker.lyingInWait = ambush->hidden;
                        Enter(c, StalkerState::PreparingAmbush);
                    }
                    // ...or else somewhere it can watch them from, where they are not looking.
                    else if (const std::optional<Vector3> spot =
                                 FindWatchSpot(world, grid, query, fog, definition, stalker.randomState,
                                               definition.bolderBy * static_cast<float>(stalker.sightings)))
                    {
                        Relocate(c, *spot);
                        if (NextRandom(stalker.randomState) < definition.snapChance)
                        {
                            world.EmitSound("twig_snap", { spot->x, spot->y + 0.1f, spot->z });
                        }
                        Enter(c, StalkerState::Observing);
                    }
                    else
                    {
                        stalker.pause = RetryAppearing;
                    }
                }
                break;
            }

            case StalkerState::Observing:
            {
                agent->hold = true;
                Face(*body, position, view.feet, definition.perception.turnSpeed, deltaSeconds);
                memory.timeSinceLastEncounter = 0.0f;
                // Looked at: it lets them look a moment, then goes.
                const bool looked = visible && OffCentre(view, position) <= StareAngle &&
                                    (fog == nullptr || FogClarity(*fog, view.eye, { position.x, position.y + PlayerChest, position.z }) >=
                                                           definition.watchClarity * 0.5f);
                stalker.stared = looked ? stalker.stared + deltaSeconds : std::max(0.0f, stalker.stared - 0.5f * deltaSeconds);
                const bool outOfPlace = away > definition.observeMax || !hasSight;
                stalker.unseenFor = outOfPlace && !visible ? stalker.unseenFor + deltaSeconds : 0.0f;
                if (stalker.stared >= definition.stareTime || (away < definition.tooClose && visible))
                {
                    Enter(c, StalkerState::Concealing);
                }
                else if (!visible && (away < definition.tooClose || stalker.unseenFor > OutOfPlaceFor ||
                                      stalker.visitTime > definition.visitTime))
                {
                    // They have moved on (or come too near, or it has been long enough) without seeing it: gone, to turn up elsewhere.
                    const bool over = stalker.visitTime > definition.visitTime;
                    if (const std::optional<Vector3> far = FarAway(c))
                    {
                        Relocate(c, *far);
                        Enter(c, over ? StalkerState::Dormant : StalkerState::Repositioning);
                    }
                }
                break;
            }

            case StalkerState::Concealing:
            case StalkerState::Retreating:
            {
                agent->hold = false;
                stalker.unseenFor = visible ? 0.0f : stalker.unseenFor + deltaSeconds;
                if (stalker.unseenFor >= GoneAfter)
                {
                    // Out of their sight: gone.
                    if (const std::optional<Vector3> far = FarAway(c))
                    {
                        ++stalker.departures;
                        stalker.sightings += stalker.state == StalkerState::Concealing ? 1 : 0; // Seen, and left of its own accord
                        const bool over = stalker.hurt || stalker.departures >= definition.visitSightings ||
                                          stalker.visitTime > definition.visitTime;
                        Relocate(c, *far);
                        Enter(c, over ? StalkerState::Dormant : StalkerState::Repositioning);
                        break;
                    }
                }
                // Still in sight where it meant to hide (or nowhere to): it keeps going, away from them.
                stalker.replan -= deltaSeconds;
                if (!agent->hasDestination && stalker.replan <= 0.0f)
                {
                    stalker.replan = CheckEvery;
                    stalker.fleeing = true;
                    Leave(c, true);
                }
                break;
            }

            case StalkerState::PreparingAmbush:
            {
                // In place: down behind what hides it, or standing behind them. A moment, then it comes
                // (for someone walking past its hiding place: when they are near enough).
                agent->hold = true;
                agent->crouched = stalker.lyingInWait;
                Face(*body, position, view.feet, definition.perception.turnSpeed, deltaSeconds);
                const bool walking = std::hypot(view.velocity.x, view.velocity.z) > WalkingPace;
                const bool waited = stalker.stateTime >= definition.ambushWait && !(stalker.lyingInWait && walking);
                if (away <= definition.lungeDistance || waited || (visible && away <= definition.ambushDistanceMax + 4.0f))
                {
                    Enter(c, StalkerState::Attacking);
                }
                else if (visible)
                {
                    Enter(c, StalkerState::Concealing); // Caught at it from a distance: it makes off
                }
                else if (away > definition.ambushAbort || stalker.stateTime > GiveUpWaiting)
                {
                    if (const std::optional<Vector3> far = FarAway(c))
                    {
                        Relocate(c, *far);
                        Enter(c, StalkerState::Repositioning);
                    }
                }
                break;
            }

            case StalkerState::Attacking:
            {
                // Straight at them, running; within reach, the knife.
                agent->hold = false;
                agent->crouched = false;
                stalker.replan -= deltaSeconds;
                if (away <= definition.strikeRange * 0.7f)
                {
                    Stop(*agent); // On them: no nearer
                    Face(*body, position, view.feet, definition.perception.turnSpeed * 2.0f, deltaSeconds);
                }
                else if (stalker.replan <= 0.0f)
                {
                    stalker.replan = ChaseEvery;
                    // At where they will be, not where they were: someone running is caught, not followed.
                    SendTo(world, entity, { view.feet.x + view.velocity.x * ChaseLead, view.feet.y, view.feet.z + view.velocity.z * ChaseLead }, true);
                }
                BodyHealth* victim = world.BodyHealths().Get(world.FindPlayer());
                if (away <= definition.strikeRange && std::fabs(position.y - view.feet.y) < 1.5f && stalker.strikeWait <= 0.0f && victim != nullptr)
                {
                    const BodyPart picked = Stabbed[static_cast<std::size_t>(NextRandom(stalker.randomState) * 4.0f) % Stabbed.size()];
                    const BodyPart part = definition.strikeKills ? BodyPart::Thorax : picked;
                    Vector3 thrust{ view.feet.x - position.x, 0.0f, view.feet.z - position.z };
                    thrust = Vector3Length(thrust) > 0.01f ? Vector3Normalize(thrust) : Vector3{ 0.0f, 0.0f, 1.0f };
                    // (Killing outright: more than the chest has, whatever it has.)
                    const float damage = definition.strikeKills ? 1.0e4f : definition.strikeDamage;
                    const WoundResult wound = Wound(*victim, part, damage, definition.knifeWounds, DamageKind::Blade, thrust, entity);
                    world.EmitSound("knife_swing", { position.x, position.y + 1.2f, position.z });
                    world.EmitSound("knife_hit_flesh", view.eye, 1.0f, true);
                    stalker.strikeAge = 0.0f;
                    ++stalker.strikes;
                    stalker.strikeWait = definition.strikeInterval;
                    Log::Info("Stalker stabs the player in the {}: {:.0f} health lost{}{}", DisplayName(part), wound.damage,
                              wound.bleeding != Bleeding::None ? ", bleeding" : "", wound.killed ? " - killed" : "");
                }
                if (stalker.strikes >= definition.strikes || stalker.stateTime > definition.attackTime || away > definition.breakOffDistance)
                {
                    stalker.departures = definition.visitSightings; // That was the visit
                    Enter(c, StalkerState::Retreating);
                }
                break;
            }

            default:
                Enter(c, StalkerState::Dormant);
                break;
            }
        }
    }
}
