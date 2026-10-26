#pragma once

#include "data/CombatData.h"
#include "world/Entity.h"

#include <raylib.h>

namespace game
{
    class World;
    class WorldQuery;
    struct RayHit;

    // Bullets are simulated in flight rather than hitting instantly: each
    // step moves them along their path (slowed by drag and pulled down by
    // gravity) and checks the segment covered against the world. A rifle
    // bullet crosses a 100 m clearing in about 0.14 s and drops a few
    // centimetres doing so.
    inline constexpr float BulletGravity = 9.81f; // Metres per second squared

    // Adds a bullet leaving `origin` along `direction` (need not be unit length).
    void FireProjectile(World& world, EntityID shooter, Vector3 origin, Vector3 direction, const FirearmDefinition& firearm);

    // Moves every bullet one step. A bullet that hits something stops there:
    // it leaves an ImpactEvent, an impact sound, a noise, and damage if what
    // it hit can be hurt.
    void UpdateProjectiles(World& world, const WorldQuery& query, float deltaSeconds);

    // Damages whatever owns the collider `entity` (through its Hitbox, if it
    // has one, or its own Health). `direction` is the way the bullet was going.
    // Returns true if this hit defeated it.
    bool ApplyBulletDamage(World& world, EntityID entity, float damage, Vector3 direction);
}
