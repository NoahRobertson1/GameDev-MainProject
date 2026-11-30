#pragma once

#include "animation/HitZones.h"
#include "data/CombatData.h"
#include "world/Entity.h"

#include <raylib.h>

#include <functional>
#include <optional>

namespace game
{
    class World;
    class WorldQuery;
    struct RayHit;

    // Finds the person a bullet's path hits first (see RaycastCharacters):
    // origin, unit direction, how far to look, and the shooter, who is never hit.
    using CharacterRaycast = std::function<std::optional<CharacterHit>(Vector3 origin, Vector3 direction, float maxDistance,
                                                                       EntityID ignore)>;

    // Bullets are simulated in flight rather than hitting instantly: each
    // step moves them along their path (slowed by drag and pulled down by
    // gravity) and checks the segment covered against the world. A rifle
    // bullet crosses a 100 m clearing in about 0.14 s and drops a few
    // centimetres doing so.
    inline constexpr float BulletGravity = 9.81f; // Metres per second squared

    // Adds a bullet leaving `origin` along `direction` (need not be unit length).
    // `velocityScale`: this much as fast as the firearm's muzzle velocity (a suppressor).
    void FireProjectile(World& world, EntityID shooter, Vector3 origin, Vector3 direction, const FirearmDefinition& firearm,
                        float velocityScale = 1.0f);

    // A knife's thrust from `origin` along `direction`: it wounds the first
    // person within the knife's reach (or strikes whatever else is there).
    void Thrust(World& world, EntityID striker, Vector3 origin, Vector3 direction, const FirearmDefinition& knife);

    // Moves every bullet one step. A bullet that hits something stops there:
    // it leaves an ImpactEvent, an impact sound, a noise, and damage if what
    // it hit can be hurt. With `characters`, bullets hit people too, wounding
    // the body part hit (see health/BodyHealth).
    void UpdateProjectiles(World& world, const WorldQuery& query, float deltaSeconds, const CharacterRaycast& characters = {});

    // Damages whatever owns the collider `entity` (through its Hitbox, if it
    // has one, or its own Health). `direction` is the way the bullet was going.
    // Returns true if this hit defeated it.
    bool ApplyBulletDamage(World& world, EntityID entity, float damage, Vector3 direction);
}
