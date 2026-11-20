#include "ai/Stalker.h"

#include "ai/Behaviour.h"
#include "ai/Perception.h"
#include "core/Log.h"
#include "navigation/NavAgent.h"
#include "navigation/NavGrid.h"
#include "world/Fog.h"
#include "world/World.h"
#include "world/WorldQuery.h"

#include <raymath.h>

#include <algorithm>
#include <array>
#include <cmath>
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
            return length > 0.1f && query.Raycast(from, ray, length - 0.1f).has_value();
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
                stalker.pause = definition.absenceMin + (definition.absenceMax - definition.absenceMin) * NextRandom(stalker.randomState);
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
            default:
                break;
            }
        }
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
                                         const StalkerDefinition& definition, std::uint32_t& random)
    {
        const PlayerView view = ViewOfPlayer(world);
        if (!view.alive)
        {
            return std::nullopt;
        }
        const Vector3 chest{ view.feet.x, view.feet.y + PlayerChest, view.feet.z };
        std::vector<Vector3> spots;
        constexpr int Directions = 24;
        const float start = NextRandom(random) * TwoPi;
        for (int d = 0; d < Directions; ++d)
        {
            const float angle = start + TwoPi * static_cast<float>(d) / static_cast<float>(Directions);
            const float distance = definition.watchDistanceMin + (definition.watchDistanceMax - definition.watchDistanceMin) * NextRandom(random);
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
        if (spots.empty())
        {
            return std::nullopt;
        }
        // Rather to one side than right behind them: a turn of the head finds it.
        std::sort(spots.begin(), spots.end(), [&](Vector3 a, Vector3 b) { return OffCentre(view, a) < OffCentre(view, b); });
        const std::size_t among = std::min<std::size_t>(spots.size(), 4);
        return spots[static_cast<std::size_t>(NextRandom(random) * static_cast<float>(among)) % among];
    }

    void UpdateStalker(World& world, const NavGrid& grid, const WorldQuery& query, float deltaSeconds, const Lighting* fog, bool active)
    {
        const double now = world.GetSimulationTime();
        const PlayerView view = ViewOfPlayer(world);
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
            Context c{ world, grid, query, fog, entity, stalker, *agent, *body, *transform, view };
            const Vector3 position = transform->position;
            const float away = Flat(position, view.feet);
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

            const bool around = stalker.state == StalkerState::Observing || stalker.state == StalkerState::Concealing ||
                                stalker.state == StalkerState::Retreating;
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
                stalker.pause -= deltaSeconds;
                if (stalker.pause <= 0.0f && !visible)
                {
                    // It turns up: somewhere it can watch them from, where they are not looking.
                    if (const std::optional<Vector3> spot = FindWatchSpot(world, grid, query, fog, definition, stalker.randomState))
                    {
                        Relocate(c, *spot);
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

            default:
                Enter(c, StalkerState::Dormant);
                break;
            }
        }
    }
}
