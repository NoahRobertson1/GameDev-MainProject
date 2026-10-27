#include "animation/Ragdoll.h"

#include "animation/PoseEditor.h"
#include "world/World.h"
#include "world/WorldQuery.h"

#include <raymath.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <initializer_list>

namespace game
{
    namespace
    {
        using R = RagdollRig;

        constexpr float Gravity = 9.81f;
        constexpr int Iterations = 12;           // Passes over the links per step: more is stiffer
        constexpr float Damping = 0.995f;        // Share of its speed a point keeps each step (air, flesh)
        constexpr float GroundGrip = 0.5f;       // Share of its sliding a point on the ground keeps each step
        constexpr float AllRestPush = 0.3f;      // Share of a bullet's push the rest of the body gets
        constexpr float KneesGiveWay = 1.2f;     // Metres per second the knees start buckling forwards at
        constexpr float HipsSag = 0.6f;          // ...and the hips sinking at
        constexpr float SaggingPush = 1.0f;      // Dying without a bullet: the chest sags backwards this fast
        constexpr float SettledSpeed = 0.08f;    // Metres per second: slower than this counts as still...
        constexpr float SettledSeconds = 0.8f;   // ...and still for this long, it stops being simulated

        // A frame from two directions between points: x along the first,
        // z square to both, y square to those.
        struct FrameDefinition
        {
            int from = 0;
            int to = 0;
            int secondFrom = 0;
            int secondTo = 0;
        };

        constexpr std::array<FrameDefinition, R::FrameCount> Frames{ {
            { R::HipRight, R::HipLeft, R::Pelvis, R::Belly },               // Pelvis: across the hips, then up
            { R::ShoulderRight, R::ShoulderLeft, R::Belly, R::Chest },      // Torso: across the shoulders, then up
            { R::Chest, R::HeadTop, R::ShoulderRight, R::ShoulderLeft },    // Head: up the neck, then across
            { R::HipLeft, R::KneeLeft, R::AnkleLeft, R::ToeLeft },          // Thighs: down them, then the way the foot points
            { R::HipRight, R::KneeRight, R::AnkleRight, R::ToeRight },
            { R::KneeLeft, R::AnkleLeft, R::AnkleLeft, R::ToeLeft },        // Shins
            { R::KneeRight, R::AnkleRight, R::AnkleRight, R::ToeRight },
            { R::AnkleLeft, R::ToeLeft, R::AnkleLeft, R::KneeLeft },        // Feet
            { R::AnkleRight, R::ToeRight, R::AnkleRight, R::KneeRight },
            { R::ShoulderLeft, R::ElbowLeft, R::Belly, R::Chest },          // Upper arms: down them, then up the body
            { R::ShoulderRight, R::ElbowRight, R::Belly, R::Chest },
            { R::ElbowLeft, R::WristLeft, R::Belly, R::Chest },             // Forearms
            { R::ElbowRight, R::WristRight, R::Belly, R::Chest },
        } };

        Vector3 Origin(const Matrix& m)
        {
            return { m.m12, m.m13, m.m14 };
        }

        Quaternion FrameRotation(const FrameDefinition& frame, const Vector3* points)
        {
            const Vector3 x = Vector3Normalize(Vector3Subtract(points[frame.to], points[frame.from]));
            Vector3 z = Vector3CrossProduct(x, Vector3Subtract(points[frame.secondTo], points[frame.secondFrom]));
            if (Vector3Length(z) < 1e-5f)
            {
                z = Vector3CrossProduct(x, std::fabs(x.y) < 0.9f ? Vector3{ 0.0f, 1.0f, 0.0f } : Vector3{ 1.0f, 0.0f, 0.0f });
            }
            z = Vector3Normalize(z);
            return RotationFromAxes(x, Vector3CrossProduct(z, x), z);
        }

        // Where each point is for bones posed in model space.
        void PointsOf(const RagdollRig& rig, const std::vector<Matrix>& modelSpace, Vector3* out)
        {
            for (int i = 0; i < R::PointCount; ++i)
            {
                const Matrix& bone = modelSpace[static_cast<std::size_t>(rig.bones[static_cast<std::size_t>(i)])];
                out[i] = i == R::HeadTop ? Vector3Transform(rig.headTop, bone) : Origin(bone);
            }
        }

        // Keeps a knee bending forwards (or an elbow backwards): the joint is
        // moved back onto the right side of the line from hip to ankle.
        void KeepBendingOneWay(Vector3& joint, Vector3 from, Vector3 to, Vector3 forward, float sign)
        {
            const Vector3 line = Vector3Subtract(to, from);
            const float lengthSqr = Vector3DotProduct(line, line);
            if (lengthSqr < 1e-8f)
            {
                return;
            }
            const float t = std::clamp(Vector3DotProduct(Vector3Subtract(joint, from), line) / lengthSqr, 0.0f, 1.0f);
            const Vector3 offset = Vector3Subtract(joint, Vector3Add(from, Vector3Scale(line, t)));
            const float wrong = Vector3DotProduct(offset, forward) * sign;
            if (wrong < 0.0f)
            {
                joint = Vector3Subtract(joint, Vector3Scale(forward, wrong * sign));
            }
        }
    }

    bool PrepareRagdoll(CharacterRig& rig, const FootBones& feet)
    {
        rig.ragdoll = {};
        const HumanoidBones& humanoid = rig.humanoid;
        const Skeleton& skeleton = rig.skeleton;
        if (!humanoid.valid || humanoid.spine.empty())
        {
            return false;
        }
        const auto parent = [&](int bone) { return bone >= 0 ? skeleton.parents[static_cast<std::size_t>(bone)] : -1; };
        const int ankles[2]{ skeleton.Find(feet.leftAnkle), skeleton.Find(feet.rightAnkle) };
        const int toes[2]{ skeleton.Find(feet.leftToe), skeleton.Find(feet.rightToe) };
        const int shins[2]{ parent(ankles[0]), parent(ankles[1]) };
        const int thighs[2]{ parent(shins[0]), parent(shins[1]) };
        const int hips = parent(humanoid.spine.front());
        for (const int bone : { hips, ankles[0], ankles[1], toes[0], toes[1], shins[0], shins[1], thighs[0], thighs[1] })
        {
            if (bone < 0)
            {
                return false;
            }
        }

        RagdollRig ragdoll;
        ragdoll.hips = hips;
        ragdoll.bones = { hips, thighs[0], thighs[1], shins[0], shins[1], ankles[0], ankles[1], toes[0], toes[1],
                          humanoid.spine[humanoid.spine.size() / 2], humanoid.neck,
                          humanoid.left.upperArm, humanoid.right.upperArm, humanoid.left.forearm, humanoid.right.forearm,
                          humanoid.left.hand, humanoid.right.hand, humanoid.head };
        ragdoll.radius = { 0.11f, 0.09f, 0.09f, 0.06f, 0.06f, 0.05f, 0.05f, 0.04f, 0.04f,
                           0.12f, 0.12f, 0.07f, 0.07f, 0.05f, 0.05f, 0.04f, 0.04f, 0.10f };
        ragdoll.headTop = { 0.0f, humanoid.eye.y * 1.6f, 0.0f };

        std::vector<Matrix> rest;
        ModelSpacePose(skeleton, skeleton.rest, rest);
        std::array<Vector3, R::PointCount> points{};
        PointsOf(ragdoll, rest, points.data());
        const auto link = [&](int a, int b, float shortest, float longest) {
            const float length = Vector3Distance(points[static_cast<std::size_t>(a)], points[static_cast<std::size_t>(b)]);
            ragdoll.links.push_back({ a, b, length * shortest, length * longest });
        };
        const auto rigid = [&](int a, int b) { link(a, b, 1.0f, 1.0f); };

        // The pelvis and the chest are each rigid, and the trunk between them
        // bends and twists only a little.
        rigid(R::Pelvis, R::HipLeft);
        rigid(R::Pelvis, R::HipRight);
        rigid(R::HipLeft, R::HipRight);
        rigid(R::Pelvis, R::Belly);
        rigid(R::Belly, R::Chest);
        rigid(R::Chest, R::ShoulderLeft);
        rigid(R::Chest, R::ShoulderRight);
        rigid(R::ShoulderLeft, R::ShoulderRight);
        rigid(R::Belly, R::ShoulderLeft);
        rigid(R::Belly, R::ShoulderRight);
        link(R::HipLeft, R::Belly, 0.95f, 1.05f);
        link(R::HipRight, R::Belly, 0.95f, 1.05f);
        link(R::Pelvis, R::Chest, 0.96f, 1.0f); // About 30 degrees of bend
        link(R::HipLeft, R::ShoulderLeft, 0.85f, 1.05f);
        link(R::HipRight, R::ShoulderRight, 0.85f, 1.05f);
        link(R::HipLeft, R::ShoulderRight, 0.9f, 1.05f);
        link(R::HipRight, R::ShoulderLeft, 0.9f, 1.05f);

        // The head nods and turns a little on the shoulders.
        link(R::Chest, R::HeadTop, 0.92f, 1.0f);
        link(R::ShoulderLeft, R::HeadTop, 0.85f, 1.08f);
        link(R::ShoulderRight, R::HeadTop, 0.85f, 1.08f);
        link(R::Belly, R::HeadTop, 0.88f, 1.02f);

        for (const auto& [hip, knee, ankle, toe] : { std::array{ R::HipLeft, R::KneeLeft, R::AnkleLeft, R::ToeLeft },
                                                     std::array{ R::HipRight, R::KneeRight, R::AnkleRight, R::ToeRight } })
        {
            rigid(hip, knee);
            rigid(knee, ankle);
            rigid(ankle, toe);
            link(knee, toe, 0.9f, 1.05f);        // The ankle hardly bends
            link(hip, ankle, 0.4f, 1.0f);        // The knee goes straight at most, and folds only so far
            link(R::Belly, knee, 0.55f, 1.15f);  // The thigh does not fold into the belly
        }
        link(R::KneeLeft, R::KneeRight, 0.6f, 6.0f); // Knees do not pass through each other
        for (const auto& [shoulder, elbow, wrist] : { std::array{ R::ShoulderLeft, R::ElbowLeft, R::WristLeft },
                                                      std::array{ R::ShoulderRight, R::ElbowRight, R::WristRight } })
        {
            rigid(shoulder, elbow);
            rigid(elbow, wrist);
            link(shoulder, wrist, 0.35f, 1.0f);  // Straight at most, and folded only so far
            link(R::Chest, elbow, 0.6f, 1.6f);   // The upper arm does not sink into the chest
        }

        // The bones the points turn, and how each sits in its frame (rest pose).
        std::array<Quaternion, R::FrameCount> restFrames{};
        for (int f = 0; f < R::FrameCount; ++f)
        {
            restFrames[static_cast<std::size_t>(f)] = FrameRotation(Frames[static_cast<std::size_t>(f)], points.data());
        }
        ragdoll.boneFrame.assign(skeleton.Count(), -1);
        ragdoll.boneInFrame.assign(skeleton.Count(), QuaternionIdentity());
        const auto drive = [&](int bone, int frame) {
            ragdoll.boneFrame[static_cast<std::size_t>(bone)] = frame;
            ragdoll.boneInFrame[static_cast<std::size_t>(bone)] =
                QuaternionMultiply(QuaternionInvert(restFrames[static_cast<std::size_t>(frame)]), RotationOf(rest[static_cast<std::size_t>(bone)]));
        };
        drive(hips, R::PelvisFrame);
        drive(humanoid.spine.front(), R::PelvisFrame);
        for (std::size_t i = 1; i < humanoid.spine.size(); ++i)
        {
            drive(humanoid.spine[i], R::TorsoFrame);
        }
        drive(humanoid.neck, R::HeadFrame);
        drive(humanoid.head, R::HeadFrame);
        for (int side = 0; side < 2; ++side)
        {
            drive(thighs[side], side == 0 ? R::ThighLeft : R::ThighRight);
            drive(shins[side], side == 0 ? R::ShinLeft : R::ShinRight);
            drive(ankles[side], side == 0 ? R::FootLeft : R::FootRight);
        }
        drive(humanoid.left.upperArm, R::UpperArmLeft);
        drive(humanoid.right.upperArm, R::UpperArmRight);
        drive(humanoid.left.forearm, R::ForearmLeft);
        drive(humanoid.right.forearm, R::ForearmRight);

        ragdoll.valid = true;
        rig.ragdoll = std::move(ragdoll);
        return true;
    }

    Ragdoll StartRagdoll(const CharacterRig& rig, const AnimatorState& animator, const Matrix& modelToWorld, Vector3 velocity,
                         Vector3 push, BodyPart hit, float stepSeconds)
    {
        const RagdollRig& definition = rig.ragdoll;
        Ragdoll ragdoll;
        if (!definition.valid)
        {
            return ragdoll; // No points: it is never simulated or drawn
        }
        thread_local std::vector<Matrix> modelSpace;
        EvaluateAnimator(rig, animator, ragdoll.pose);
        ModelSpacePose(rig.skeleton, ragdoll.pose, modelSpace);
        ragdoll.modelToWorld = modelToWorld;

        std::array<Vector3, R::PointCount> points{};
        PointsOf(definition, modelSpace, points.data());
        const Vector3 origin = Vector3Transform(Vector3Zero(), modelToWorld);
        const Vector3 forward = Vector3Normalize(Vector3Subtract(Vector3Transform({ 0.0f, 0.0f, 1.0f }, modelToWorld), origin));

        // The part hit is knocked hardest.
        std::array<int, 3> struck{ R::Chest, R::ShoulderLeft, R::ShoulderRight };
        switch (hit)
        {
        case BodyPart::Head: struck = { R::HeadTop, R::Chest, R::HeadTop }; break;
        case BodyPart::Thorax: break;
        case BodyPart::Stomach: struck = { R::Belly, R::Pelvis, R::Belly }; break;
        case BodyPart::LeftArm: struck = { R::ShoulderLeft, R::ElbowLeft, R::WristLeft }; break;
        case BodyPart::RightArm: struck = { R::ShoulderRight, R::ElbowRight, R::WristRight }; break;
        case BodyPart::LeftLeg: struck = { R::KneeLeft, R::AnkleLeft, R::KneeLeft }; break;
        case BodyPart::RightLeg: struck = { R::KneeRight, R::AnkleRight, R::KneeRight }; break;
        case BodyPart::Count: break;
        }

        ragdoll.points.resize(R::PointCount);
        ragdoll.previous.resize(R::PointCount);
        for (int i = 0; i < R::PointCount; ++i)
        {
            Vector3 speed = Vector3Add(velocity, Vector3Scale(push, AllRestPush));
            if (std::find(struck.begin(), struck.end(), i) != struck.end())
            {
                speed = Vector3Add(velocity, push);
            }
            if (i == R::KneeLeft || i == R::KneeRight)
            {
                speed = Vector3Add(speed, Vector3Scale(forward, KneesGiveWay)); // The legs give way
            }
            if (i == R::Pelvis || i == R::HipLeft || i == R::HipRight)
            {
                speed.y -= HipsSag;
            }
            const Vector3 point = Vector3Transform(points[static_cast<std::size_t>(i)], modelToWorld);
            ragdoll.points[static_cast<std::size_t>(i)] = point;
            ragdoll.previous[static_cast<std::size_t>(i)] = Vector3Subtract(point, Vector3Scale(speed, stepSeconds));
        }
        ragdoll.drawFrom = ragdoll.points;
        return ragdoll;
    }

    void StartCharacterRagdoll(World& world, const CharacterRig& rig, EntityID character, float stepSeconds)
    {
        const CharacterBody* body = world.Characters().Get(character);
        const Transform* transform = world.Transforms().Get(character);
        if (body == nullptr || transform == nullptr || !rig.ragdoll.valid)
        {
            return;
        }
        // Where its feet were: a player's own last position is kept by its controller.
        Vector3 before = body->previousPosition;
        if (const PlayerController* controller = world.Players().Get(character))
        {
            before = controller->previousPosition;
        }
        const Vector3 position = transform->position;
        const Matrix modelToWorld = MatrixMultiply(MatrixMultiply(MatrixScale(body->scale, body->scale, body->scale), MatrixRotateY(body->yaw)),
                                                   MatrixTranslate(position.x, position.y, position.z));
        const Vector3 velocity = stepSeconds > 0.0f ? Vector3Scale(Vector3Subtract(position, before), 1.0f / stepSeconds) : Vector3Zero();

        // Shot: pushed the way the bullet went. Otherwise the chest sags backwards.
        Vector3 push{ -std::sin(body->yaw) * SaggingPush, 0.0f, -std::cos(body->yaw) * SaggingPush };
        BodyPart hit = BodyPart::Thorax;
        if (const BodyHealth* health = world.BodyHealths().Get(character); health != nullptr && health->causeOfDeath == DamageKind::Bullet)
        {
            push = Vector3Scale(Vector3Normalize(health->lastHitDirection), 3.0f);
            hit = health->lastHitPart;
        }
        world.Ragdolls().Set(character, StartRagdoll(rig, body->animator, modelToWorld, velocity, push, hit, stepSeconds));
    }

    void UpdateRagdolls(World& world, const CharacterRigLibrary& rigs, const WorldQuery& query, float deltaSeconds)
    {
        world.Ragdolls().ForEach([&](EntityID entity, Ragdoll& ragdoll) {
            const CharacterBody* body = world.Characters().Get(entity);
            const CharacterRig* rig = body != nullptr ? rigs.Find(body->character) : nullptr;
            if (ragdoll.asleep || rig == nullptr || !rig->ragdoll.valid || ragdoll.points.size() != R::PointCount)
            {
                return;
            }
            const RagdollRig& definition = rig->ragdoll;
            std::vector<Vector3>& points = ragdoll.points;
            std::vector<Vector3>& previous = ragdoll.previous;
            ragdoll.drawFrom = points;

            // Fall: keep moving as before (a little damped), plus gravity.
            const float drop = Gravity * deltaSeconds * deltaSeconds;
            for (std::size_t i = 0; i < points.size(); ++i)
            {
                const Vector3 moved = Vector3Scale(Vector3Subtract(points[i], previous[i]), Damping);
                previous[i] = points[i];
                points[i] = Vector3Add(points[i], { moved.x, moved.y - drop, moved.z });
            }

            // What each point would rest on: the ground, or the top of something solid.
            std::array<float, R::PointCount> floors{};
            for (std::size_t i = 0; i < points.size(); ++i)
            {
                const float radius = definition.radius[i];
                floors[i] = query.SupportHeight({ points[i].x, points[i].y - radius, points[i].z }, radius * 0.5f, radius * 2.0f) + radius;
            }

            for (int iteration = 0; iteration < Iterations; ++iteration)
            {
                for (const RagdollRig::Link& link : definition.links)
                {
                    Vector3& a = points[static_cast<std::size_t>(link.a)];
                    Vector3& b = points[static_cast<std::size_t>(link.b)];
                    const Vector3 between = Vector3Subtract(b, a);
                    const float length = Vector3Length(between);
                    const float wanted = std::clamp(length, link.shortest, link.longest);
                    if (length < 1e-6f || length == wanted)
                    {
                        continue;
                    }
                    const Vector3 correction = Vector3Scale(between, (length - wanted) / length * 0.5f);
                    a = Vector3Add(a, correction);
                    b = Vector3Subtract(b, correction);
                }

                // Knees bend forwards and elbows backwards, never the other way.
                const Vector3 pelvisForward = Vector3CrossProduct(Vector3Subtract(points[R::HipLeft], points[R::HipRight]),
                                                                  Vector3Subtract(points[R::Belly], points[R::Pelvis]));
                const Vector3 chestForward = Vector3CrossProduct(Vector3Subtract(points[R::ShoulderLeft], points[R::ShoulderRight]),
                                                                 Vector3Subtract(points[R::Chest], points[R::Belly]));
                if (Vector3Length(pelvisForward) > 1e-6f)
                {
                    const Vector3 forward = Vector3Normalize(pelvisForward);
                    KeepBendingOneWay(points[R::KneeLeft], points[R::HipLeft], points[R::AnkleLeft], forward, 1.0f);
                    KeepBendingOneWay(points[R::KneeRight], points[R::HipRight], points[R::AnkleRight], forward, 1.0f);
                }
                if (Vector3Length(chestForward) > 1e-6f)
                {
                    const Vector3 forward = Vector3Normalize(chestForward);
                    KeepBendingOneWay(points[R::ElbowLeft], points[R::ShoulderLeft], points[R::WristLeft], forward, -1.0f);
                    KeepBendingOneWay(points[R::ElbowRight], points[R::ShoulderRight], points[R::WristRight], forward, -1.0f);
                }

                for (std::size_t i = 0; i < points.size(); ++i)
                {
                    points[i].y = std::max(points[i].y, floors[i]);
                }
            }

            // On the ground, points grip rather than slide.
            float fastest = 0.0f;
            for (std::size_t i = 0; i < points.size(); ++i)
            {
                if (points[i].y <= floors[i] + 0.01f)
                {
                    previous[i].x = points[i].x - (points[i].x - previous[i].x) * GroundGrip;
                    previous[i].z = points[i].z - (points[i].z - previous[i].z) * GroundGrip;
                }
                fastest = std::max(fastest, Vector3Distance(points[i], previous[i]) / deltaSeconds);
            }
            ragdoll.stillTime = fastest < SettledSpeed ? ragdoll.stillTime + deltaSeconds : 0.0f;
            if (ragdoll.stillTime >= SettledSeconds)
            {
                ragdoll.asleep = true;
                ragdoll.drawFrom = points;
            }
        });
    }

    void RagdollModelSpace(const CharacterRig& rig, const Ragdoll& ragdoll, float alpha, std::vector<Matrix>& out)
    {
        const RagdollRig& definition = rig.ragdoll;
        const Skeleton& skeleton = rig.skeleton;
        const Matrix toModel = MatrixInvert(ragdoll.modelToWorld);
        std::array<Vector3, R::PointCount> points{};
        for (std::size_t i = 0; i < points.size(); ++i)
        {
            points[i] = Vector3Transform(Vector3Lerp(ragdoll.drawFrom[i], ragdoll.points[i], alpha), toModel);
        }
        std::array<Quaternion, R::FrameCount> frames{};
        for (std::size_t f = 0; f < frames.size(); ++f)
        {
            frames[f] = FrameRotation(Frames[f], points.data());
        }

        out.resize(skeleton.Count());
        for (const int bone : skeleton.order)
        {
            const std::size_t b = static_cast<std::size_t>(bone);
            const int parent = skeleton.parents[b];
            Matrix model = MatrixMultiply(ToMatrix(ragdoll.pose[b]), parent >= 0 ? out[static_cast<std::size_t>(parent)] : skeleton.root);
            const int frame = definition.boneFrame[b];
            if (frame >= 0)
            {
                // Turned by its frame, where the bones above put it (the hips: at the pelvis).
                const Vector3 position = bone == definition.hips ? points[R::Pelvis] : Origin(model);
                const float scale = Vector3Length({ model.m0, model.m1, model.m2 });
                model = MatrixMultiply(MatrixScale(scale, scale, scale),
                                       QuaternionToMatrix(QuaternionMultiply(frames[static_cast<std::size_t>(frame)], definition.boneInFrame[b])));
                model.m12 = position.x;
                model.m13 = position.y;
                model.m14 = position.z;
            }
            out[b] = model;
        }
    }
}
