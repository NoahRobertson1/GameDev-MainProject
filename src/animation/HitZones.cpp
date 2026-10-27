#include "animation/HitZones.h"

#include "animation/Ragdoll.h"
#include "world/World.h"

#include <raymath.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <tuple>

namespace game
{
    namespace
    {
        // How thick each zone is relative to its part's hitRadius: thighs
        // are thicker than shins, upper arms than forearms, and the neck is
        // thinner than the head.
        constexpr float NeckThickness = 0.55f;
        constexpr float UpperArmThickness = 1.1f;
        constexpr float ForearmThickness = 0.9f;
        constexpr float HandThickness = 0.8f;
        constexpr float ThighThickness = 1.15f;
        constexpr float ShinThickness = 0.8f;
        constexpr float FootThickness = 0.65f;

        // Every hit zone fits in a sphere this big (times the character's
        // scale) about this high above its feet, even lying dead.
        constexpr float BoundsRadius = 2.0f;
        constexpr float BoundsHeight = 0.9f;

        Vector3 Origin(const Matrix& m)
        {
            return { m.m12, m.m13, m.m14 };
        }

        // Whether the ray passes within `radius` of `centre` in its first `length`.
        bool PassesNear(Vector3 origin, Vector3 direction, float length, Vector3 centre, float radius)
        {
            const Vector3 offset = Vector3Subtract(centre, origin);
            const float along = std::clamp(Vector3DotProduct(offset, direction), 0.0f, length);
            return Vector3DistanceSqr(Vector3Add(origin, Vector3Scale(direction, along)), centre) <= radius * radius;
        }

        Vector3 ClosestOnSegment(Vector3 point, Vector3 from, Vector3 to)
        {
            const Vector3 line = Vector3Subtract(to, from);
            const float lengthSqr = Vector3DotProduct(line, line);
            const float t = lengthSqr > 1e-12f ? std::clamp(Vector3DotProduct(Vector3Subtract(point, from), line) / lengthSqr, 0.0f, 1.0f) : 0.0f;
            return Vector3Add(from, Vector3Scale(line, t));
        }

        // Where the ray enters a sphere, or -1.
        float RaySphere(Vector3 origin, Vector3 direction, Vector3 centre, float radius)
        {
            const Vector3 offset = Vector3Subtract(origin, centre);
            const float b = Vector3DotProduct(offset, direction);
            const float c = Vector3DotProduct(offset, offset) - radius * radius;
            const float h = b * b - c;
            if (c < 0.0f || h < 0.0f)
            {
                return -1.0f; // Starts inside, or misses
            }
            const float t = -b - std::sqrt(h);
            return t >= 0.0f ? t : -1.0f;
        }

        Matrix ModelToWorld(const CharacterBody& body, Vector3 position)
        {
            return MatrixMultiply(MatrixMultiply(MatrixScale(body.scale, body.scale, body.scale), MatrixRotateY(body.yaw)),
                                  MatrixTranslate(position.x, position.y, position.z));
        }
    }

    bool PrepareHitZones(CharacterRig& rig, const FootBones& feet, const HealthDefinitions& health)
    {
        rig.hitZones.clear();
        const HumanoidBones& bones = rig.humanoid;
        const Skeleton& skeleton = rig.skeleton;
        if (!bones.valid || bones.spine.empty())
        {
            return false;
        }
        const auto parent = [&](int bone) { return bone >= 0 ? skeleton.parents[static_cast<std::size_t>(bone)] : -1; };
        const int hips = parent(bones.spine.front());
        const int leftAnkle = skeleton.Find(feet.leftAnkle);
        const int rightAnkle = skeleton.Find(feet.rightAnkle);
        const int leftToe = skeleton.Find(feet.leftToe);
        const int rightToe = skeleton.Find(feet.rightToe);
        const int leftShin = parent(leftAnkle);
        const int rightShin = parent(rightAnkle);
        const int leftThigh = parent(leftShin);
        const int rightThigh = parent(rightShin);
        for (const int bone : { hips, leftAnkle, rightAnkle, leftToe, rightToe, leftThigh, rightThigh })
        {
            if (bone < 0)
            {
                return false;
            }
        }

        std::vector<Matrix> rest;
        ModelSpacePose(skeleton, skeleton.rest, rest);
        const auto at = [&](int bone) { return Origin(rest[static_cast<std::size_t>(bone)]); };
        std::vector<HitZone> zones;
        // A capsule along `bone` between two points given in model space (rest pose).
        const auto add = [&](BodyPart part, int bone, Vector3 from, Vector3 to, float thickness) {
            const Matrix toBone = MatrixInvert(rest[static_cast<std::size_t>(bone)]);
            zones.push_back({ part, bone, Vector3Transform(from, toBone), Vector3Transform(to, toBone),
                              health.parts[static_cast<std::size_t>(part)].hitRadius * thickness });
        };

        // The trunk, hips to neck: the lower half is the stomach, the upper
        // the thorax, whose rounded top stops short of the neck (the chin
        // and throat are not the chest).
        std::vector<int> trunk{ hips };
        trunk.insert(trunk.end(), bones.spine.begin(), bones.spine.end());
        trunk.push_back(bones.neck);
        const std::size_t segments = trunk.size() - 1;
        for (std::size_t i = 0; i < segments; ++i)
        {
            const BodyPart part = i < segments / 2 ? BodyPart::Stomach : BodyPart::Thorax;
            Vector3 to = at(trunk[i + 1]);
            if (i + 1 == segments)
            {
                const float radius = health.parts[static_cast<std::size_t>(part)].hitRadius;
                const Vector3 down = Vector3Subtract(at(trunk[i]), to);
                to = Vector3Add(to, Vector3Scale(Vector3Normalize(down), std::min(radius * 0.7f, Vector3Length(down) * 0.5f)));
            }
            add(part, trunk[i], at(trunk[i]), to, 1.0f);
        }

        // The neck, and the head round the eyes' height in its own space (its Y runs up the head).
        add(BodyPart::Head, bones.neck, at(bones.neck), at(bones.head), NeckThickness);
        const Vector3 eye = bones.eye;
        zones.push_back({ BodyPart::Head, bones.head, { 0.0f, eye.y * 0.4f, eye.z * 0.25f }, { 0.0f, eye.y * 1.1f, eye.z * 0.25f },
                          health.parts[static_cast<std::size_t>(BodyPart::Head)].hitRadius });

        for (const ArmBones* arm : { &bones.left, &bones.right })
        {
            const BodyPart part = arm->side > 0.0f ? BodyPart::LeftArm : BodyPart::RightArm;
            Vector3 knuckles = at(arm->hand);
            if (!arm->fingers.empty())
            {
                knuckles = Vector3Zero();
                for (const std::vector<int>& finger : arm->fingers)
                {
                    knuckles = Vector3Add(knuckles, at(finger.front()));
                }
                knuckles = Vector3Scale(knuckles, 1.0f / static_cast<float>(arm->fingers.size()));
            }
            add(part, arm->upperArm, at(arm->upperArm), at(arm->forearm), UpperArmThickness);
            add(part, arm->forearm, at(arm->forearm), at(arm->hand), ForearmThickness);
            add(part, arm->hand, at(arm->hand), knuckles, HandThickness);
        }

        for (const auto& [part, thigh, shin, ankle, toe] : { std::tuple{ BodyPart::LeftLeg, leftThigh, leftShin, leftAnkle, leftToe },
                                                             std::tuple{ BodyPart::RightLeg, rightThigh, rightShin, rightAnkle, rightToe } })
        {
            add(part, thigh, at(thigh), at(shin), ThighThickness);
            add(part, shin, at(shin), at(ankle), ShinThickness);
            add(part, ankle, at(ankle), at(toe), FootThickness);
        }

        rig.hitZones = std::move(zones);
        return true;
    }

    void PlaceHitZones(const CharacterRig& rig, const std::vector<Matrix>& modelSpace, const Matrix& modelToWorld, float scale,
                       std::vector<HitCapsule>& out)
    {
        out.clear();
        for (const HitZone& zone : rig.hitZones)
        {
            const Matrix toWorld = MatrixMultiply(modelSpace[static_cast<std::size_t>(zone.bone)], modelToWorld);
            out.push_back({ zone.part, Vector3Transform(zone.from, toWorld), Vector3Transform(zone.to, toWorld), zone.radius * scale });
        }
    }

    bool CharacterHitZones(const World& world, const CharacterRigLibrary& rigs, EntityID character, std::vector<HitCapsule>& out)
    {
        out.clear();
        const CharacterBody* body = world.Characters().Get(character);
        const Transform* transform = world.Transforms().Get(character);
        const CharacterRig* rig = body != nullptr ? rigs.Find(body->character) : nullptr;
        if (transform == nullptr || rig == nullptr || rig->hitZones.empty())
        {
            return false;
        }
        thread_local Pose pose;
        thread_local std::vector<Matrix> modelSpace;
        if (const Ragdoll* ragdoll = world.Ragdolls().Get(character); ragdoll != nullptr && rig->ragdoll.valid)
        {
            RagdollModelSpace(*rig, *ragdoll, 1.0f, modelSpace);
            PlaceHitZones(*rig, modelSpace, ragdoll->modelToWorld, body->scale, out);
            return true;
        }
        EvaluateAnimator(*rig, body->animator, pose);
        ModelSpacePose(rig->skeleton, pose, modelSpace);
        PlaceHitZones(*rig, modelSpace, ModelToWorld(*body, transform->position), body->scale, out);
        return true;
    }

    float RayCapsule(Vector3 origin, Vector3 direction, const HitCapsule& capsule)
    {
        // The side: a cylinder round the line (see Inigo Quilez, "capsule intersection").
        const Vector3 axis = Vector3Subtract(capsule.to, capsule.from);
        const Vector3 offset = Vector3Subtract(origin, capsule.from);
        const float axisSqr = Vector3DotProduct(axis, axis);
        const float axisAlong = Vector3DotProduct(axis, direction);
        const float axisOffset = Vector3DotProduct(axis, offset);
        const float a = axisSqr - axisAlong * axisAlong;
        if (a > 1e-9f)
        {
            const float b = axisSqr * Vector3DotProduct(direction, offset) - axisOffset * axisAlong;
            const float c = axisSqr * Vector3DotProduct(offset, offset) - axisOffset * axisOffset - capsule.radius * capsule.radius * axisSqr;
            const float h = b * b - a * c;
            if (h < 0.0f)
            {
                return -1.0f;
            }
            const float t = (-b - std::sqrt(h)) / a;
            const float y = axisOffset + t * axisAlong;
            if (y > 0.0f && y < axisSqr)
            {
                return t >= 0.0f ? t : -1.0f;
            }
        }
        // The rounded ends.
        float nearest = -1.0f;
        for (const Vector3 end : { capsule.from, capsule.to })
        {
            const float t = RaySphere(origin, direction, end, capsule.radius);
            if (t >= 0.0f && (nearest < 0.0f || t < nearest))
            {
                nearest = t;
            }
        }
        return nearest;
    }

    std::optional<CharacterHit> RaycastCharacters(const World& world, const CharacterRigLibrary& rigs, Vector3 origin,
                                                  Vector3 direction, float maxDistance, EntityID ignore)
    {
        thread_local std::vector<HitCapsule> capsules;
        std::optional<CharacterHit> nearest;
        float reach = maxDistance;
        world.Characters().ForEach([&](EntityID entity, const CharacterBody& body) {
            const Transform* transform = world.Transforms().Get(entity);
            if (entity == ignore || transform == nullptr)
            {
                return;
            }
            const Vector3 centre = Vector3Add(transform->position, { 0.0f, BoundsHeight * body.scale, 0.0f });
            if (!PassesNear(origin, direction, reach, centre, BoundsRadius * body.scale) ||
                !CharacterHitZones(world, rigs, entity, capsules))
            {
                return;
            }
            for (const HitCapsule& capsule : capsules)
            {
                const float t = RayCapsule(origin, direction, capsule);
                if (t >= 0.0f && t <= reach)
                {
                    reach = t;
                    const Vector3 point = Vector3Add(origin, Vector3Scale(direction, t));
                    const Vector3 out = Vector3Subtract(point, ClosestOnSegment(point, capsule.from, capsule.to));
                    nearest = CharacterHit{ entity, capsule.part, t, point,
                                            Vector3Length(out) > 1e-6f ? Vector3Normalize(out) : Vector3Negate(direction) };
                }
            }
        });
        return nearest;
    }
}
