#pragma once

#include "animation/Animator.h"
#include "animation/CharacterRig.h"
#include "data/HealthData.h"
#include "world/Entity.h"

#include <raylib.h>

#include <optional>
#include <vector>

namespace game
{
    class World;

    // Puts capsules round the bones of a person for bullets to hit, each
    // belonging to a body part: the head and neck, the chest (thorax) and
    // belly (stomach) along the spine, and each arm and leg. Their
    // thickness comes from the parts' hitRadius. Needs PrepareHumanoid()
    // first and the feet's bones (the legs are found from the ankles up).
    // Returns false (leaving none) if a bone is missing.
    bool PrepareHitZones(CharacterRig& rig, const FootBones& feet, const HealthDefinitions& health);

    // A capsule placed in the world: the line it is round and its radius.
    struct HitCapsule
    {
        BodyPart part = BodyPart::Thorax;
        Vector3 from{ 0.0f, 0.0f, 0.0f };
        Vector3 to{ 0.0f, 0.0f, 0.0f };
        float radius = 0.0f;
    };

    // The rig's hit zones for a pose (its bones in model space), placed by
    // `modelToWorld` (which scales the model by `scale`).
    void PlaceHitZones(const CharacterRig& rig, const std::vector<Matrix>& modelSpace, const Matrix& modelToWorld, float scale,
                       std::vector<HitCapsule>& out);

    // The hit zones of a character in the world as it stands this
    // simulation step. False if it has none.
    bool CharacterHitZones(const World& world, const CharacterRigLibrary& rigs, EntityID character, std::vector<HitCapsule>& out);

    // Where a ray first enters a capsule: the distance along the ray
    // (`direction` is unit length), or a negative number if it misses (or
    // starts inside).
    float RayCapsule(Vector3 origin, Vector3 direction, const HitCapsule& capsule);

    struct CharacterHit
    {
        EntityID entity = InvalidEntity;
        BodyPart part = BodyPart::Thorax;
        float distance = 0.0f;
        Vector3 point{ 0.0f, 0.0f, 0.0f };
        Vector3 normal{ 0.0f, 1.0f, 0.0f };
    };

    // The nearest person a ray (unit `direction`) hits within maxDistance,
    // as they are posed this simulation step. `ignore` (the shooter) is
    // never hit. The dead are still hit (a bullet stops in them).
    std::optional<CharacterHit> RaycastCharacters(const World& world, const CharacterRigLibrary& rigs, Vector3 origin,
                                                  Vector3 direction, float maxDistance, EntityID ignore = InvalidEntity);
}
