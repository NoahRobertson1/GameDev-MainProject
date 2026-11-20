#include "ai/Director.h"

#include "core/Log.h"
#include "world/World.h"

#include <raymath.h>

#include <algorithm>
#include <format>
#include <string>
#include <vector>

namespace game
{
    namespace
    {
        // A walker's footsteps stay one event while they keep coming this
        // close together (seconds, and metres from where they were last heard).
        constexpr double FootstepGap = 5.0;
        constexpr float FootstepReach = 15.0f;
        // Making the player out again counts as another sighting once it has
        // not had them in sight for this long (seconds).
        constexpr double SightingGap = 10.0;

        Vector3 PositionOf(const World& world, EntityID entity)
        {
            const Transform* transform = world.Transforms().Get(entity);
            return transform != nullptr ? transform->position : Vector3{ 0.0f, 0.0f, 0.0f };
        }

        void Note(const WorldEvent& event)
        {
            Log::Debug("Director: {} at ({:.0f}, {:.0f}) by {}{}", ToString(event.type), event.location.x, event.location.z, event.source,
                       event.subject != InvalidEntity ? std::format(" of {}", event.subject) : std::string());
        }
    }

    std::string_view ToString(WorldEventType type)
    {
        switch (type)
        {
        case WorldEventType::Gunshot: return "gunshot";
        case WorldEventType::Footstep: return "footsteps";
        case WorldEventType::DoorOpened: return "door";
        case WorldEventType::PlayerSighted: return "player sighted";
        case WorldEventType::EnemyKilled: return "enemy killed";
        case WorldEventType::PlayerKilled: return "player killed";
        case WorldEventType::BodyDiscovered: return "body discovered";
        }
        return "event";
    }

    void UpdateDirector(World& world)
    {
        DirectorState& director = world.Director();
        const EntityID player = world.FindPlayer();

        // What was heard since it last looked.
        double heard = director.noisesUpTo;
        for (const NoiseEvent& noise : world.Noises())
        {
            if (noise.time <= director.noisesUpTo || noise.source == InvalidEntity)
            {
                continue;
            }
            heard = std::max(heard, noise.time);
            switch (noise.kind)
            {
            case NoiseKind::Gunshot:
                Note(world.RecordEvent(WorldEventType::Gunshot, noise.position, noise.source, InvalidEntity, noise.radius));
                break;
            case NoiseKind::Door:
                Note(world.RecordEvent(WorldEventType::DoorOpened, noise.position, noise.source, InvalidEntity, noise.radius));
                break;
            case NoiseKind::Footstep:
            {
                // Still the same walk? Then the event moves on with them.
                std::vector<WorldEvent>& events = world.WorldEvents();
                const auto walking = std::find_if(events.rbegin(), events.rend(), [&](const WorldEvent& event) {
                    return event.type == WorldEventType::Footstep && event.source == noise.source;
                });
                if (walking != events.rend() && noise.time - walking->time <= FootstepGap &&
                    Vector3Distance(walking->location, noise.position) <= FootstepReach)
                {
                    walking->location = noise.position;
                    walking->time = noise.time;
                    walking->radius = std::max(walking->radius, noise.radius);
                }
                else
                {
                    Note(world.RecordEvent(WorldEventType::Footstep, noise.position, noise.source, InvalidEntity, noise.radius));
                }
                break;
            }
            case NoiseKind::BulletImpact:
                break; // Part of the shot
            }
        }
        director.noisesUpTo = heard;

        // Who has died (and, for those that get back up, who no longer is).
        std::erase_if(director.dead, [&](EntityID entity) {
            const BodyHealth* health = world.BodyHealths().Get(entity);
            return health == nullptr || !health->dead;
        });
        std::vector<EntityID> died;
        world.BodyHealths().ForEach([&](EntityID entity, const BodyHealth& health) {
            if (health.dead && std::find(director.dead.begin(), director.dead.end(), entity) == director.dead.end())
            {
                died.push_back(entity);
            }
        });
        for (const EntityID entity : died)
        {
            director.dead.push_back(entity);
            const EntityID killer = world.BodyHealths().Get(entity)->lastAttacker;
            Note(world.RecordEvent(entity == player ? WorldEventType::PlayerKilled : WorldEventType::EnemyKilled, PositionOf(world, entity),
                                   killer, entity));
        }

        // Which scavengers have just made out the player.
        const double now = world.GetSimulationTime();
        std::vector<EntityID> seeing;
        world.Perceptions().ForEach([&](EntityID entity, const Perception& perception) {
            if (perception.seesTarget && perception.level == Awareness::Alert)
            {
                seeing.push_back(entity);
            }
        });
        for (const EntityID entity : seeing)
        {
            const auto last = std::find_if(director.lastSaw.begin(), director.lastSaw.end(),
                                           [&](const std::pair<EntityID, double>& saw) { return saw.first == entity; });
            if (last == director.lastSaw.end())
            {
                director.lastSaw.emplace_back(entity, now);
                Note(world.RecordEvent(WorldEventType::PlayerSighted, PositionOf(world, player), entity, player));
                continue;
            }
            if (now - last->second > SightingGap)
            {
                Note(world.RecordEvent(WorldEventType::PlayerSighted, PositionOf(world, player), entity, player));
            }
            last->second = now;
        }
    }

    const WorldEvent* LatestEvent(const World& world, WorldEventType type)
    {
        const std::vector<WorldEvent>& events = world.WorldEvents();
        const auto found = std::find_if(events.rbegin(), events.rend(), [&](const WorldEvent& event) { return event.type == type; });
        return found != events.rend() ? &*found : nullptr;
    }
}
