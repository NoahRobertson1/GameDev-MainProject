#include "combat/SpentCases.h"

#include "world/World.h"
#include "world/WorldQuery.h"

#include <raymath.h>

#include <algorithm>
#include <cmath>
#include <string>

namespace game
{
    namespace
    {
        constexpr float Gravity = 9.81f;
        constexpr float GiveUpSeconds = 10.0f;   // Still moving after this long (wedged somewhere): stop it
        constexpr float AudibleSpeed = 0.25f;    // Metres per second into a surface: slower landings are silent
        constexpr float LoudSpeed = 2.5f;        // ...and this fast or faster is heard at full volume
        constexpr float SoundGap = 0.08f;        // Seconds between sounds from one case
        constexpr float SettleSpeed = 0.4f;      // Bouncing back slower than this off level ground: it stays down
        constexpr float StopSpeed = 0.02f;
        constexpr float SettleRate = 15.0f;      // How quickly it tips over onto its side (per second)

        // How a case behaves on what it lands on. Rebound: fraction of the
        // speed into the surface it bounces back with. Grip: fraction of the
        // speed along the surface kept by a bounce. Sliding and rolling: how
        // quickly it stops on the ground (along its length and across it).
        struct Ground
        {
            float rebound;
            float grip;
            float sliding;
            float rolling;
            float sink; // Metres it settles into soft ground
        };

        Ground GroundFor(SurfaceMaterial material)
        {
            switch (material)
            {
            case SurfaceMaterial::Rock:
            case SurfaceMaterial::Metal:
                return { 0.45f, 0.8f, 0.5f, 0.12f, 0.0f };
            case SurfaceMaterial::Wood:
                return { 0.35f, 0.7f, 0.6f, 0.2f, 0.0f };
            case SurfaceMaterial::Dirt:
                return { 0.22f, 0.5f, 1.2f, 0.6f, 0.001f };
            default: // Grass, leaf litter, mud, flesh
                return { 0.12f, 0.35f, 2.0f, 1.5f, 0.0025f };
            }
        }

        // xorshift32, as the firearm uses.
        float NextRandom(std::uint32_t& state)
        {
            state ^= state << 13;
            state ^= state >> 17;
            state ^= state << 5;
            return static_cast<float>(state >> 8) / static_cast<float>(1u << 24); // [0, 1)
        }

        float Between(std::uint32_t& state, float low, float high)
        {
            return low + (high - low) * NextRandom(state);
        }

        // Turned by `spin` (world angular velocity) for `seconds`.
        Quaternion Turn(Quaternion rotation, Vector3 spin, float seconds)
        {
            const float rate = Vector3Length(spin);
            if (rate < 1e-4f)
            {
                return rotation;
            }
            const Quaternion step = QuaternionFromAxisAngle(Vector3Scale(spin, 1.0f / rate), rate * seconds);
            return QuaternionNormalize(QuaternionMultiply(step, rotation));
        }

        Vector3 Axis(const SpentCase& spent)
        {
            return Vector3RotateByQuaternion({ 0.0f, 0.0f, -1.0f }, spent.rotation);
        }

        void Hear(World& world, SpentCase& spent, const RayHit& hit, float speed)
        {
            if (speed < AudibleSpeed || spent.quietTime > 0.0f)
            {
                return;
            }
            const float volume = std::clamp(speed / LoudSpeed, 0.2f, 1.0f);
            world.EmitSound("casing_" + std::string(ToString(hit.material)), hit.point, volume);
            spent.quietTime = SoundGap;
        }

        void Fly(World& world, const WorldQuery& query, SpentCase& spent, float seconds)
        {
            spent.velocity.y -= Gravity * seconds;
            const Vector3 move = Vector3Scale(spent.velocity, seconds);
            const float distance = Vector3Length(move);
            spent.rotation = Turn(spent.rotation, spent.spin, seconds);
            if (distance < 1e-6f)
            {
                return;
            }

            const auto hit = query.Raycast(spent.position, Vector3Scale(move, 1.0f / distance), distance + SpentCaseRadius);
            if (!hit)
            {
                spent.position = Vector3Add(spent.position, move);
                return;
            }

            const Ground ground = GroundFor(hit->material);
            const Vector3 normal = hit->normal;
            const float into = -Vector3DotProduct(spent.velocity, normal);
            const Vector3 along = Vector3Add(spent.velocity, Vector3Scale(normal, into));
            spent.position = Vector3Add(hit->point, Vector3Scale(normal, SpentCaseRadius));
            Hear(world, spent, *hit, into);

            // Bounce: back off the surface, slowed along it, and knocked into a new tumble.
            const float rebound = std::max(into, 0.0f) * ground.rebound;
            spent.velocity = Vector3Add(Vector3Scale(along, ground.grip), Vector3Scale(normal, rebound));
            const Vector3 knock{ Between(spent.randomState, -1.0f, 1.0f), Between(spent.randomState, -1.0f, 1.0f),
                                 Between(spent.randomState, -1.0f, 1.0f) };
            spent.spin = Vector3Add(Vector3Scale(spent.spin, 0.4f), Vector3Scale(knock, std::min(into, 4.0f) * 6.0f));

            if (rebound < SettleSpeed && normal.y > 0.55f)
            {
                spent.rolling = true;
                spent.groundNormal = normal;
                spent.velocity = Vector3Scale(along, ground.grip);
                spent.spin = { 0.0f, 0.0f, 0.0f };
            }
        }

        void Roll(const WorldQuery& query, SpentCase& spent, float seconds)
        {
            const Vector3 normal = spent.groundNormal;
            spent.position = Vector3Add(spent.position, Vector3Scale(spent.velocity, seconds));

            // Follow the ground; off an edge, it falls again.
            const Vector3 probe = Vector3Add(spent.position, Vector3Scale(normal, 0.05f));
            const auto hit = query.Raycast(probe, Vector3Negate(normal), 0.05f + SpentCaseRadius + 0.03f);
            if (!hit || hit->normal.y < 0.55f)
            {
                spent.rolling = false;
                return;
            }
            const Ground ground = GroundFor(hit->material);
            spent.groundNormal = hit->normal;
            spent.position = Vector3Add(hit->point, Vector3Scale(hit->normal, SpentCaseRadius - ground.sink));

            // Lying on its side, it rolls across its length far more easily than it slides along it.
            const Vector3 axis = Axis(spent);
            Vector3 flat = Vector3Subtract(axis, Vector3Scale(hit->normal, Vector3DotProduct(axis, hit->normal)));
            flat = Vector3Length(flat) > 1e-3f ? Vector3Normalize(flat) : Vector3Normalize(Vector3Perpendicular(hit->normal));
            Vector3 velocity = Vector3Subtract(spent.velocity, Vector3Scale(hit->normal, Vector3DotProduct(spent.velocity, hit->normal)));
            const float slide = Vector3DotProduct(velocity, flat);
            const Vector3 sliding = Vector3Scale(flat, slide);
            const Vector3 rolling = Vector3Subtract(velocity, sliding);
            const auto slowed = [&](Vector3 v, float friction) {
                const float speed = Vector3Length(v);
                const float loss = friction * Gravity * seconds;
                return speed > loss ? Vector3Scale(v, (speed - loss) / speed) : Vector3{ 0.0f, 0.0f, 0.0f };
            };
            spent.velocity = Vector3Add(slowed(sliding, ground.sliding), slowed(rolling, ground.rolling));

            // Roll about its own length, and tip over onto its side.
            const Vector3 roll = Vector3Scale(Vector3CrossProduct(hit->normal, rolling), 1.0f / SpentCaseRadius);
            spent.rotation = Turn(spent.rotation, roll, seconds);
            const Quaternion lying = QuaternionMultiply(QuaternionFromVector3ToVector3(Axis(spent), flat), spent.rotation);
            spent.rotation = QuaternionNormalize(QuaternionSlerp(spent.rotation, lying, 1.0f - std::exp(-SettleRate * seconds)));

            if (Vector3Length(spent.velocity) < StopSpeed && Vector3DotProduct(Axis(spent), flat) > 0.9995f)
            {
                spent.rotation = lying;
                spent.velocity = { 0.0f, 0.0f, 0.0f };
                spent.resting = true;
            }
        }
    }

    void EjectCase(World& world, const SpentCase& thrown)
    {
        std::vector<SpentCase>& cases = world.SpentCases();
        cases.push_back(thrown);
        if (cases.size() > MaxSpentCases)
        {
            // The oldest one lying still goes (or the oldest of all, if none is).
            const auto still = std::find_if(cases.begin(), cases.end(), [](const SpentCase& spent) { return spent.resting; });
            cases.erase(still != cases.end() ? still : cases.begin());
        }
    }

    void UpdateSpentCases(World& world, const WorldQuery& query, float deltaSeconds)
    {
        for (SpentCase& spent : world.SpentCases())
        {
            if (spent.resting)
            {
                continue;
            }
            spent.age += deltaSeconds;
            spent.quietTime -= deltaSeconds;
            if (spent.rolling)
            {
                Roll(query, spent, deltaSeconds);
            }
            else
            {
                Fly(world, query, spent, deltaSeconds);
            }
            if (spent.age > GiveUpSeconds)
            {
                spent.resting = true;
            }
        }
    }
}
