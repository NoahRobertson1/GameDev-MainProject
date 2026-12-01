#include "navigation/NavAgent.h"

#include "core/Log.h"
#include "health/BodyHealth.h"
#include "interaction/Interaction.h"
#include "navigation/NavGrid.h"
#include "world/World.h"
#include "world/WorldQuery.h"

#include <raymath.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace game
{
    namespace
    {
        constexpr float Pi = 3.14159265359f;
        constexpr float TwoPi = 2.0f * Pi;
        constexpr float BodyRadius = 0.35f;  // As the player's collision
        constexpr float BodyHeight = 1.8f;
        constexpr int MaxReplans = 3;        // Ways looked for without progress before giving up on a destination
        constexpr float OpenEnough = 0.6f;   // Share of its swing a door must be open to walk through

        float Flat(Vector3 a, Vector3 b)
        {
            return Vector2Distance({ a.x, a.z }, { b.x, b.z });
        }

        // Done with the destination: on to the patrol's next point after a pause, or stop.
        void Arrive(NavAgent& agent, const NavigationSettings& settings)
        {
            agent.hasDestination = false;
            agent.path.clear();
            agent.next = 0;
            agent.replans = 0;
            if (!agent.route.empty())
            {
                agent.routeIndex = (agent.routeIndex + 1) % agent.route.size();
                agent.pauseLeft = settings.routePause;
            }
        }

        // A closed door on the way within reach: opens it; true while it is still not open enough to pass.
        bool WaitForDoors(World& world, const NavGrid& grid, EntityID user, Vector3 position, Vector3 target,
                          const NavigationSettings& settings)
        {
            bool waiting = false;
            for (const EntityID entity : grid.DoorsBetween(position, target))
            {
                const Door* door = world.Doors().Get(entity);
                const Transform* hinge = world.Transforms().Get(entity);
                if (door == nullptr || hinge == nullptr || Flat(position, hinge->position) > settings.doorReach + 1.2f)
                {
                    continue;
                }
                if (!door->open)
                {
                    Interact(world, entity, user);
                }
                waiting = waiting || std::fabs(door->angle) < std::fabs(door->openAngle) * OpenEnough;
            }
            return waiting;
        }
    }

    void SendTo(World& world, EntityID character, Vector3 destination, bool running, bool crouched)
    {
        NavAgent* agent = world.NavAgents().Get(character);
        if (agent == nullptr)
        {
            agent = &world.NavAgents().Set(character, NavAgent{});
        }
        agent->route.clear();
        agent->routeIndex = 0;
        agent->pauseLeft = 0.0f;
        agent->running = running && !crouched;
        agent->crouched = crouched;
        agent->hasDestination = true;
        agent->destination = destination;
        agent->path.clear();
        agent->next = 0;
        agent->replans = 0;
    }

    void UpdateNavAgents(World& world, const NavGrid& grid, const WorldQuery& query, const NavigationSettings& settings,
                         float deltaSeconds)
    {
        // Where everyone is, to keep out of each other's way.
        std::vector<std::pair<EntityID, Vector3>> people;
        world.Characters().ForEach([&](EntityID entity, const CharacterBody&) {
            if (const Transform* transform = world.Transforms().Get(entity))
            {
                people.emplace_back(entity, transform->position);
            }
        });

        world.NavAgents().ForEach([&](EntityID entity, NavAgent& agent) {
            CharacterBody* body = world.Characters().Get(entity);
            Transform* transform = world.Transforms().Get(entity);
            if (body == nullptr || transform == nullptr)
            {
                return;
            }
            const BodyHealth* health = world.BodyHealths().Get(entity);
            if ((health != nullptr && health->dead) || world.Ragdolls().Has(entity))
            {
                agent.velocity = { 0.0f, 0.0f, 0.0f };
                body->moveSpeed = 0.0f;
                return;
            }
            Vector3 position = transform->position;

            // Next on the patrol, once the pause there is over.
            if (!agent.hasDestination && !agent.route.empty() && !agent.hold)
            {
                agent.pauseLeft -= deltaSeconds;
                if (agent.pauseLeft <= 0.0f)
                {
                    agent.pauseLeft = 0.0f;
                    agent.hasDestination = true;
                    agent.destination = agent.route[agent.routeIndex % agent.route.size()];
                }
            }

            // Plan the way.
            if (agent.hasDestination && agent.path.empty())
            {
                if (std::optional<std::vector<Vector3>> path = grid.FindPath(position, agent.destination))
                {
                    agent.path = std::move(*path);
                    agent.next = 1;
                    agent.stuckTime = 0.0f;
                    agent.closest = Flat(position, agent.path[agent.next]);
                }
                else
                {
                    Log::Info("Character {} finds no way to ({:.1f}, {:.1f})", entity, agent.destination.x, agent.destination.z);
                    Arrive(agent, settings);
                }
            }

            // Crouches down or stands up to the stance it moves in.
            const float stance = agent.crouched ? 1.0f : 0.0f;
            const float change = settings.stanceSpeed * deltaSeconds;
            body->crouch = body->crouch + std::clamp(stance - body->crouch, -change, change);

            // How fast it may go: injured legs limp; crouched, it creeps.
            const InjuryEffects injuries = health != nullptr ? Effects(*health) : InjuryEffects{};
            float speed = agent.running && injuries.canRun ? (agent.runSpeed > 0.0f ? agent.runSpeed : settings.runSpeed)
                                                           : (agent.walkSpeed > 0.0f ? agent.walkSpeed : settings.walkSpeed);
            speed = speed + (settings.crouchSpeed - speed) * std::clamp(body->crouch, 0.0f, 1.0f);
            speed *= injuries.moveSpeedScale;

            // Along the path: to the next point, then the one after (unless holding still for now).
            Vector3 wanted{ 0.0f, 0.0f, 0.0f };
            if (agent.hasDestination && !agent.path.empty() && !agent.hold)
            {
                while (agent.next < agent.path.size())
                {
                    const bool last = agent.next + 1 == agent.path.size();
                    if (Flat(position, agent.path[agent.next]) > (last ? settings.arriveRadius : settings.waypointRadius))
                    {
                        break;
                    }
                    ++agent.next;
                    agent.stuckTime = 0.0f;
                    agent.replans = 0;
                    if (agent.next < agent.path.size())
                    {
                        agent.closest = Flat(position, agent.path[agent.next]);
                    }
                }
                if (agent.next >= agent.path.size())
                {
                    Arrive(agent, settings);
                }
                else
                {
                    const Vector3 target = agent.path[agent.next];
                    const bool waiting = WaitForDoors(world, grid, entity, position, target, settings);
                    const Vector3 towards{ target.x - position.x, 0.0f, target.z - position.z };
                    const float distance = Vector3Length(towards);
                    // Slows down onto the destination rather than overshooting it.
                    const bool last = agent.next + 1 == agent.path.size();
                    const float pace = last ? std::min(speed, std::max(distance * 2.0f, 0.3f)) : speed;
                    if (!waiting && distance > 1e-4f)
                    {
                        wanted = Vector3Scale(towards, pace / distance);
                    }

                    // Not getting closer: look for another way (or give up).
                    if (distance < agent.closest - 0.1f)
                    {
                        agent.closest = distance;
                        agent.stuckTime = 0.0f;
                    }
                    else if (!waiting)
                    {
                        agent.stuckTime += deltaSeconds;
                        if (agent.stuckTime > settings.stuckTime)
                        {
                            // Boxed in behind a door standing open? It pushes it to (and opens it
                            // again if its way then goes through).
                            std::vector<EntityID> doors;
                            world.Doors().ForEach([&](EntityID doorEntity, const Door& door) {
                                const Transform* hinge = world.Transforms().Get(doorEntity);
                                if (door.open && hinge != nullptr && Flat(position, hinge->position) <= settings.doorReach + 1.2f &&
                                    std::fabs(hinge->position.y - position.y) < 2.5f)
                                {
                                    doors.push_back(doorEntity);
                                }
                            });
                            for (const EntityID doorEntity : doors)
                            {
                                Interact(world, doorEntity, entity);
                            }
                            agent.path.clear();
                            agent.stuckTime = 0.0f;
                            if (++agent.replans > MaxReplans)
                            {
                                Log::Info("Character {} is stuck on its way to ({:.1f}, {:.1f}); giving up", entity,
                                          agent.destination.x, agent.destination.z);
                                Arrive(agent, settings);
                            }
                        }
                    }
                }
            }

            // Keep out of other people's way.
            for (const auto& [other, at] : people)
            {
                const float gap = Flat(position, at);
                if (other == entity || gap >= settings.personalSpace || gap < 1e-4f)
                {
                    continue;
                }
                const float push = (settings.personalSpace - gap) / settings.personalSpace * settings.walkSpeed;
                wanted.x += (position.x - at.x) / gap * push;
                wanted.z += (position.z - at.z) / gap * push;
            }

            // Speed up and slow down smoothly, then move with collision.
            const float blend = 1.0f - std::exp(-settings.acceleration * deltaSeconds);
            agent.velocity.x += (wanted.x - agent.velocity.x) * blend;
            agent.velocity.z += (wanted.z - agent.velocity.z) * blend;
            const Vector3 before = position;
            position.x += agent.velocity.x * deltaSeconds;
            position.z += agent.velocity.z * deltaSeconds;
            position = query.ResolveCharacter(position, BodyRadius, BodyHeight, settings.stepHeight);
            position.y = query.SupportHeight({ position.x, position.y + settings.stepHeight * 0.5f, position.z }, BodyRadius,
                                             settings.stepHeight);
            transform->position = position;

            // The steps follow the ground actually covered; the body turns to the way it goes.
            const float moved = Flat(before, position) / std::max(deltaSeconds, 1e-6f);
            body->moveSpeed = moved;
            const float flat = std::hypot(agent.velocity.x, agent.velocity.z);
            if (flat > 0.2f)
            {
                const float facing = std::atan2(agent.velocity.x, agent.velocity.z);
                const float turn = std::remainder(facing - body->yaw, TwoPi);
                const float most = settings.turnSpeed * deltaSeconds;
                body->yaw = std::remainder(body->yaw + std::clamp(turn, -most, most), TwoPi);
            }
        });
    }
}
