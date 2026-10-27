#include "combat/Ballistics.h"

#include "core/Log.h"
#include "health/BodyHealth.h"
#include "world/World.h"
#include "world/WorldQuery.h"

#include <cmath>
#include <string>

namespace game
{
    namespace
    {
        // Heard by anyone nearby: the crack of a bullet hitting something.
        constexpr float ImpactNoiseRadius = 25.0f;

        Vector3 Normalised(Vector3 v)
        {
            const float length = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
            return length > 1e-6f ? Vector3{ v.x / length, v.y / length, v.z / length } : Vector3{ 0.0f, 0.0f, -1.0f };
        }

        void HandleHit(World& world, const Projectile& bullet, const RayHit& hit)
        {
            SurfaceMaterial material = hit.material;
            if (hit.entity != InvalidEntity && world.Hitboxes().Has(hit.entity))
            {
                material = SurfaceMaterial::Flesh;
            }

            ImpactEvent impact;
            impact.point = hit.point;
            impact.normal = hit.normal;
            impact.material = material;
            impact.entity = hit.entity;
            impact.movable = hit.movable;
            impact.time = world.GetSimulationTime();
            world.EmitImpact(impact);

            Log::Debug("Bullet hit {} at ({:.2f}, {:.2f}, {:.2f})", ToString(material), hit.point.x, hit.point.y, hit.point.z);
            world.EmitSound("impact_" + std::string(ToString(material)), hit.point);
            world.EmitNoise(NoiseKind::BulletImpact, hit.point, ImpactNoiseRadius, bullet.shooter);

            if (hit.entity != InvalidEntity)
            {
                ApplyBulletDamage(world, hit.entity, bullet.damage, Normalised(bullet.velocity));
            }
        }

        void HandleCharacterHit(World& world, const Projectile& bullet, const CharacterHit& hit)
        {
            ImpactEvent impact;
            impact.point = hit.point;
            impact.normal = hit.normal;
            impact.material = SurfaceMaterial::Flesh;
            impact.entity = hit.entity;
            impact.movable = true; // No bullet hole is left on a person
            impact.blood = true;
            impact.time = world.GetSimulationTime();
            world.EmitImpact(impact);

            world.EmitSound("impact_flesh", hit.point);
            world.EmitNoise(NoiseKind::BulletImpact, hit.point, ImpactNoiseRadius, bullet.shooter);

            BodyHealth* health = world.BodyHealths().Get(hit.entity);
            if (health == nullptr || health->dead)
            {
                return;
            }
            const WoundResult wound = Wound(*health, hit.part, bullet.damage, bullet.wounds, DamageKind::Bullet,
                                            Normalised(bullet.velocity), bullet.shooter);
            Log::Info("Bullet hit entity {} in the {}: {:.0f} health lost ({:.0f} of {:.0f} left in all){}{}{}", hit.entity,
                      DisplayName(hit.part), wound.damage, TotalHealth(*health), TotalMaximumHealth(*health),
                      wound.bleeding == Bleeding::Heavy ? ", heavy bleeding" : (wound.bleeding == Bleeding::Light ? ", bleeding" : ""),
                      wound.fracture ? ", bone broken" : "", wound.killed ? " - killed" : "");
        }
    }

    void FireProjectile(World& world, EntityID shooter, Vector3 origin, Vector3 direction, const FirearmDefinition& firearm)
    {
        const Vector3 unit = Normalised(direction);
        Projectile bullet;
        bullet.position = origin;
        bullet.velocity = { unit.x * firearm.muzzleVelocity, unit.y * firearm.muzzleVelocity, unit.z * firearm.muzzleVelocity };
        bullet.damage = firearm.damage;
        bullet.wounds = firearm.wounds;
        bullet.decay = firearm.velocityDecay;
        bullet.rangeLeft = firearm.maxRange;
        bullet.shooter = shooter;
        world.Projectiles().push_back(bullet);
    }

    void UpdateProjectiles(World& world, const WorldQuery& query, float deltaSeconds, const CharacterRaycast& characters)
    {
        std::vector<Projectile>& bullets = world.Projectiles();
        for (std::size_t i = 0; i < bullets.size();)
        {
            Projectile& bullet = bullets[i];

            // Move with the average of this step's start and end velocities.
            const Vector3 start = bullet.velocity;
            const float drag = std::exp(-bullet.decay * deltaSeconds);
            bullet.velocity = { start.x * drag, start.y * drag - BulletGravity * deltaSeconds, start.z * drag };
            const Vector3 step{ (start.x + bullet.velocity.x) * 0.5f * deltaSeconds,
                                (start.y + bullet.velocity.y) * 0.5f * deltaSeconds,
                                (start.z + bullet.velocity.z) * 0.5f * deltaSeconds };
            const float length = std::sqrt(step.x * step.x + step.y * step.y + step.z * step.z);

            bool finished = false;
            const std::optional<RayHit> hit = query.Raycast(bullet.position, step, length);
            std::optional<CharacterHit> person;
            if (characters && length > 1e-6f)
            {
                const Vector3 direction{ step.x / length, step.y / length, step.z / length };
                person = characters(bullet.position, direction, hit ? hit->distance : length, bullet.shooter);
            }
            if (person)
            {
                HandleCharacterHit(world, bullet, *person);
                finished = true;
            }
            else if (hit)
            {
                HandleHit(world, bullet, *hit);
                finished = true;
            }
            else
            {
                bullet.position = { bullet.position.x + step.x, bullet.position.y + step.y, bullet.position.z + step.z };
                bullet.rangeLeft -= length;
                finished = bullet.rangeLeft <= 0.0f;
            }

            if (finished)
            {
                bullets[i] = bullets.back(); // HandleHit only adds to other lists, so `bullet` is still valid here
                bullets.pop_back();
            }
            else
            {
                ++i;
            }
        }
    }

    bool ApplyBulletDamage(World& world, EntityID entity, float damage, Vector3 direction)
    {
        EntityID owner = entity;
        float scale = 1.0f;
        if (const Hitbox* hitbox = world.Hitboxes().Get(entity))
        {
            owner = hitbox->owner;
            scale = hitbox->damageScale;
        }

        Health* health = world.Healths().Get(owner);
        if (health == nullptr || health->dead)
        {
            return false;
        }
        health->current -= damage * scale;
        health->lastHitDirection = direction;
        if (health->current <= 0.0f)
        {
            health->current = 0.0f;
            health->dead = true;
            return true;
        }
        return false;
    }
}
