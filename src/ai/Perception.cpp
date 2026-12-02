#include "ai/Perception.h"

#include "core/Log.h"
#include "world/Fog.h"
#include "world/World.h"
#include "world/WorldQuery.h"

#include <raymath.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include <vector>

namespace game
{
    namespace
    {
        constexpr float TwoPi = 6.28318530718f;
        constexpr float StillBelow = 0.3f;   // Metres per second: slower than this counts as standing still...
        constexpr float WalkingPace = 2.0f;  // ...around this, walking...
        constexpr float RunningPace = 4.5f;  // ...and this, running
        constexpr float StandingHeight = 1.8f; // The player's height, standing and crouched
        constexpr float CrouchedHeight = 1.2f;
        constexpr std::array<float, 4> LookedAt{ 0.15f, 0.45f, 0.7f, 0.93f }; // Knees, hips, chest, head (share of height)

        // xorshift32: small and deterministic per scavenger.
        float NextRandom(std::uint32_t& state)
        {
            state ^= state << 13;
            state ^= state >> 17;
            state ^= state << 5;
            return static_cast<float>(state >> 8) / static_cast<float>(1u << 24);
        }

        // Somewhere within `radius` metres of `point`, on the level.
        Vector3 Guess(Vector3 point, float radius, std::uint32_t& state)
        {
            const float angle = NextRandom(state) * TwoPi;
            const float distance = std::sqrt(NextRandom(state)) * radius;
            return { point.x + std::cos(angle) * distance, point.y, point.z + std::sin(angle) * distance };
        }

        // Something heard, felt or told: the player is within `error` metres of `where`
        // (the estimate itself is a guess within that).
        AIInformation Estimate(Vector3 where, float error, InformationSource kind, EntityID source, double now, std::uint32_t& random)
        {
            AIInformation learned;
            learned.position = Guess(where, error, random);
            learned.error = error;
            learned.time = now;
            learned.kind = kind;
            learned.source = source;
            return learned;
        }

        void Alert(Perception& perception)
        {
            perception.level = Awareness::Alert;
            perception.awareness = 1.0f;
        }

        void Suspect(Perception& perception, float amount)
        {
            perception.awareness = std::min(perception.awareness + amount, 1.0f);
            if (perception.level == Awareness::Unaware && perception.awareness >= perception.definition.suspiciousAt)
            {
                perception.level = Awareness::Suspicious;
            }
        }
    }

    float Uncertainty(const AIInformation& known, const PerceptionDefinition& definition, double now)
    {
        const float age = static_cast<float>(std::max(now - known.time, 0.0));
        return std::min(known.error + definition.driftSpeed * age, std::max(definition.maxUncertainty, known.error));
    }

    float Confidence(const AIInformation& known, const PerceptionDefinition& definition, double now)
    {
        return std::exp(-Uncertainty(known, definition, now) / std::max(definition.confidenceRange, 0.01f));
    }

    Vector3 Expected(const AIInformation& known, const PerceptionDefinition& definition, double now)
    {
        const float age = static_cast<float>(std::clamp(now - known.time, 0.0, static_cast<double>(definition.leadTime)));
        return Vector3Add(known.position, Vector3Scale(known.velocity, age));
    }

    bool Learn(Perception& perception, const AIInformation& learned, double now)
    {
        if (perception.knowsWhere && !learned.seen &&
            learned.error > Uncertainty(perception.known, perception.definition, now))
        {
            return false; // What it has is surer
        }
        perception.knowsWhere = true;
        perception.known = learned;
        return true;
    }

    float SpotRate(const PerceptionDefinition& definition, float distance, float angle, float visible, float speed, float crouch,
                   float clarity)
    {
        if (distance > definition.sightRange || angle > definition.peripheralAngle || visible <= 0.0f || clarity < definition.minClarity ||
            clarity <= 0.0f)
        {
            return 0.0f;
        }
        const float edge = angle > definition.viewAngle ? definition.peripheralRate : 1.0f;
        float motion = definition.stillRate;
        if (speed > StillBelow)
        {
            const float walking = std::clamp((speed - StillBelow) / (WalkingPace - StillBelow), 0.0f, 1.0f);
            const float running = std::clamp((speed - WalkingPace) / (RunningPace - WalkingPace), 0.0f, 1.0f);
            motion = definition.stillRate + (1.0f - definition.stillRate) * walking + (definition.runningRate - 1.0f) * running;
        }
        const float stance = 1.0f + (definition.crouchedRate - 1.0f) * std::clamp(crouch, 0.0f, 1.0f);
        return visible * edge * motion * stance * clarity / (definition.spotTime + definition.spotTimePerMetre * distance);
    }

    Vector3 EyeOf(const World& world, EntityID character)
    {
        const Transform* transform = world.Transforms().Get(character);
        const CharacterBody* body = world.Characters().Get(character);
        const Perception* perception = world.Perceptions().Get(character);
        if (transform == nullptr)
        {
            return { 0.0f, 0.0f, 0.0f };
        }
        const PerceptionDefinition definition = perception != nullptr ? perception->definition : PerceptionDefinition{};
        const float crouch = body != nullptr ? body->crouch : 0.0f;
        const float scale = body != nullptr ? body->scale : 1.0f;
        const float height = definition.eyeHeight + (definition.crouchedEyeHeight - definition.eyeHeight) * crouch;
        return { transform->position.x, transform->position.y + height * scale, transform->position.z };
    }

    Vector3 FacingOf(const World& world, EntityID character)
    {
        const CharacterBody* body = world.Characters().Get(character);
        const float yaw = body != nullptr ? body->yaw : 0.0f;
        return { std::sin(yaw), 0.0f, std::cos(yaw) };
    }

    Vector3 BodyPosition(const World& world, EntityID corpse)
    {
        if (const Ragdoll* ragdoll = world.Ragdolls().Get(corpse); ragdoll != nullptr && !ragdoll->points.empty())
        {
            Vector3 sum{ 0.0f, 0.0f, 0.0f };
            for (const Vector3& point : ragdoll->points)
            {
                sum = Vector3Add(sum, point);
            }
            return Vector3Scale(sum, 1.0f / static_cast<float>(ragdoll->points.size()));
        }
        const Transform* transform = world.Transforms().Get(corpse);
        return transform != nullptr ? Vector3{ transform->position.x, transform->position.y + 0.3f, transform->position.z }
                                    : Vector3{ 0.0f, 0.0f, 0.0f };
    }

    bool NoticeBody(World& world, EntityID finder, EntityID corpse)
    {
        Perception* perception = world.Perceptions().Get(finder);
        if (perception == nullptr || finder == corpse ||
            std::find(perception->bodies.begin(), perception->bodies.end(), corpse) != perception->bodies.end())
        {
            return false;
        }
        perception->bodies.push_back(corpse);
        if (perception->level == Awareness::Alert)
        {
            return true; // In the middle of a fight: one more thing it knows
        }
        const double now = world.GetSimulationTime();
        const Vector3 where = BodyPosition(world, corpse);
        std::uint32_t random = static_cast<std::uint32_t>(finder) * 2654435761u + static_cast<std::uint32_t>(now * 1000.0) + 7u;
        Alert(*perception);
        Learn(*perception, Estimate(where, perception->definition.bodyError, InformationSource::Found, corpse, now, random), now);
        world.RecordEvent(WorldEventType::BodyDiscovered, where, finder, corpse);
        Log::Info("Scavenger {} finds {} dead at ({:.0f}, {:.0f})", finder, corpse, where.x, where.z);
        return true;
    }

    void ForgetPlayer(World& world)
    {
        const double heard = world.Noises().empty() ? -1.0 : world.Noises().back().time;
        world.Perceptions().ForEach([&](EntityID, Perception& perception) {
            perception.level = Awareness::Unaware;
            perception.awareness = 0.0f;
            perception.knowsWhere = false;
            perception.seesTarget = false;
            perception.visible = 0.0f;
            perception.noisesUpTo = std::max(perception.noisesUpTo, heard); // What was already heard no longer counts
        });
    }

    void UpdatePerception(World& world, const WorldQuery& query, float deltaSeconds, const Lighting* fog)
    {
        const double now = world.GetSimulationTime();
        const EntityID player = world.FindPlayer();
        const Transform* playerTransform = player != InvalidEntity ? world.Transforms().Get(player) : nullptr;
        const PlayerController* controller = player != InvalidEntity ? world.Players().Get(player) : nullptr;
        const BodyHealth* playerHealth = player != InvalidEntity ? world.BodyHealths().Get(player) : nullptr;
        const bool targetAlive = playerTransform != nullptr && controller != nullptr && (playerHealth == nullptr || !playerHealth->dead);

        // Their dead, and where each lies.
        std::vector<std::pair<EntityID, Vector3>> dead;
        world.Brains().ForEach([&](EntityID entity, const Brain&) {
            const BodyHealth* health = world.BodyHealths().Get(entity);
            if (health != nullptr && health->dead)
            {
                dead.emplace_back(entity, BodyPosition(world, entity));
            }
        });

        world.Perceptions().ForEach([&](EntityID entity, Perception& perception) {
            const PerceptionDefinition& definition = perception.definition;
            const BodyHealth* health = world.BodyHealths().Get(entity);
            CharacterBody* body = world.Characters().Get(entity);
            if ((health != nullptr && health->dead) || world.Ragdolls().Has(entity) || body == nullptr)
            {
                perception.seesTarget = false;
                return;
            }
            std::uint32_t random = static_cast<std::uint32_t>(entity) * 2654435761u + static_cast<std::uint32_t>(now * 1000.0) + 1u;
            const Vector3 eye = EyeOf(world, entity);

            // Hit by the player: alerted, towards them.
            if (health != nullptr && health->hits != perception.hitsSeen)
            {
                perception.hitsSeen = health->hits;
                if (health->lastAttacker == player && playerTransform != nullptr)
                {
                    Alert(perception);
                    perception.shotAtTime = now;
                    const float distance = Vector3Distance(eye, playerTransform->position);
                    Learn(perception, Estimate(playerTransform->position, definition.heardError * distance * 0.5f, InformationSource::Felt,
                                               player, now, random), now);
                }
            }

            // Hearing: the player's noises since it last listened, and the other scavengers' shots.
            for (const NoiseEvent& noise : world.Noises())
            {
                if (noise.time <= perception.noisesUpTo || noise.source == InvalidEntity || noise.source == entity)
                {
                    continue;
                }
                const float reach = noise.radius * definition.hearingScale;
                const float distance = Vector3Distance(eye, noise.position);
                if (distance > reach)
                {
                    continue;
                }
                if (noise.source != player)
                {
                    // Another scavenger shooting: something is up over there. It goes towards them
                    // (unless it knows better), and hears where the player is when it gets within call.
                    if (noise.kind == NoiseKind::Gunshot && distance <= definition.gunshotAlertRange &&
                        world.Perceptions().Has(noise.source))
                    {
                        // The player is somewhere about there, no more than that.
                        Alert(perception);
                        Learn(perception, Estimate(noise.position, definition.heardError * distance + definition.teammateShotError,
                                                   InformationSource::Heard, noise.source, now, random), now);
                    }
                    continue;
                }
                const float loudness = 1.0f - distance / reach;
                switch (noise.kind)
                {
                case NoiseKind::Gunshot:
                    if (distance > definition.gunshotAlertRange)
                    {
                        // Shooting, a long way off: uneasy, but it is not coming.
                        Suspect(perception, definition.distantShotSuspicion);
                        break;
                    }
                    Alert(perception);
                    perception.shotAtTime = now;
                    Learn(perception, Estimate(noise.position, definition.heardError * distance, InformationSource::Heard, player, now, random), now);
                    break;
                case NoiseKind::BulletImpact:
                    // A bullet striking near it: shot at. Where from is roughly known (the shooter).
                    Alert(perception);
                    perception.shotAtTime = now;
                    if (playerTransform != nullptr)
                    {
                        const float away = Vector3Distance(eye, playerTransform->position);
                        Learn(perception, Estimate(playerTransform->position, definition.heardError * away, InformationSource::Felt, player,
                                                   now, random), now);
                    }
                    break;
                case NoiseKind::Footstep:
                case NoiseKind::Door:
                    Suspect(perception, (noise.kind == NoiseKind::Footstep ? definition.footstepSuspicion : definition.doorSuspicion) * loudness);
                    if (perception.level != Awareness::Unaware)
                    {
                        Learn(perception, Estimate(noise.position, definition.heardError * distance, InformationSource::Heard, player, now, random),
                              now);
                    }
                    break;
                }
            }
            if (!world.Noises().empty())
            {
                perception.noisesUpTo = std::max(perception.noisesUpTo, world.Noises().back().time);
            }

            // Sight, every so often.
            perception.nextLook -= deltaSeconds;
            if (perception.nextLook <= 0.0f)
            {
                const float elapsed = definition.updateInterval - perception.nextLook;
                perception.nextLook += definition.updateInterval;
                perception.seesTarget = false;
                perception.visible = 0.0f;
                float rate = 0.0f;
                if (targetAlive)
                {
                    const Vector3 feet = playerTransform->position;
                    const float height = StandingHeight + (CrouchedHeight - StandingHeight) * controller->crouchBlend;
                    const Vector3 chest{ feet.x, feet.y + height * 0.7f, feet.z };
                    const float distance = Vector3Distance(eye, chest);
                    const Vector3 towards = Vector3Normalize(Vector3Subtract(chest, eye));
                    const float angle = Vector3Angle(FacingOf(world, entity), Vector3Normalize({ towards.x, 0.0f, towards.z }));
                    if (distance <= definition.sightRange && angle <= definition.peripheralAngle)
                    {
                        int clear = 0;
                        for (const float share : LookedAt)
                        {
                            const Vector3 point{ feet.x, feet.y + height * share, feet.z };
                            const Vector3 ray = Vector3Subtract(point, eye);
                            const float length = Vector3Length(ray);
                            const std::optional<RayHit> hit = query.Raycast(eye, ray, std::max(length - 0.05f, 0.0f));
                            clear += hit.has_value() || query.Screened(eye, point) ? 0 : 1; // Behind something solid, or a thicket
                        }
                        perception.visible = static_cast<float>(clear) / static_cast<float>(LookedAt.size());
                        const float speed = std::hypot(controller->velocity.x, controller->velocity.z);
                        perception.clarity = fog != nullptr ? FogClarity(*fog, eye, chest) : 1.0f;
                        rate = SpotRate(definition, distance, angle, perception.visible, speed, controller->crouchBlend,
                                        perception.clarity);
                    }
                }
                if (rate > 0.0f)
                {
                    perception.seesTarget = true;
                    Suspect(perception, rate * elapsed);
                    if (perception.awareness >= 1.0f)
                    {
                        Alert(perception);
                    }
                    if (perception.level != Awareness::Unaware)
                    {
                        // Seen: exactly where, and which way they are going.
                        AIInformation sight;
                        sight.position = playerTransform->position;
                        sight.velocity = { controller->velocity.x, 0.0f, controller->velocity.z };
                        sight.time = now;
                        sight.seen = true;
                        sight.kind = InformationSource::Seen;
                        sight.source = entity;
                        Learn(perception, sight, now);
                    }
                }
                else if (perception.level != Awareness::Alert)
                {
                    perception.awareness = std::max(0.0f, perception.awareness - definition.forgetRate * elapsed);
                    if (perception.level == Awareness::Suspicious && perception.awareness < definition.suspiciousAt * 0.5f)
                    {
                        perception.level = Awareness::Unaware;
                        perception.knowsWhere = false;
                    }
                }

                // Their dead: any lying where it can see them (one that got back up is no longer).
                std::erase_if(perception.bodies, [&](EntityID known) {
                    return std::none_of(dead.begin(), dead.end(), [&](const auto& body) { return body.first == known; });
                });
                for (const auto& [corpse, where] : dead)
                {
                    if (world.Stalkers().Has(entity))
                    {
                        break; // Not one of them: their dead are nothing to it
                    }
                    if (corpse == entity || std::find(perception.bodies.begin(), perception.bodies.end(), corpse) != perception.bodies.end())
                    {
                        continue;
                    }
                    const Vector3 ray = Vector3Subtract(where, eye);
                    const float distance = Vector3Length(ray);
                    const Vector3 level{ ray.x, 0.0f, ray.z };
                    if (distance > definition.bodySightRange ||
                        (Vector3Length(level) > 1.0f && Vector3Angle(FacingOf(world, entity), Vector3Normalize(level)) > definition.viewAngle) ||
                        (fog != nullptr && FogClarity(*fog, eye, where) < definition.minClarity) ||
                        query.Raycast(eye, ray, std::max(distance - 0.5f, 0.0f)).has_value())
                    {
                        continue;
                    }
                    NoticeBody(world, entity, corpse);
                }
            }

            // Memory: alerted, until it has gone long enough without seeing or hearing them.
            if (perception.level == Awareness::Alert && perception.knowsWhere && now - perception.known.time > definition.memory)
            {
                perception.level = Awareness::Unaware;
                perception.awareness = 0.0f;
                perception.knowsWhere = false;
            }

        });
    }
}
