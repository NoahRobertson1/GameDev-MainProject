#include "TestFramework.h"
#include "SampleRegion.h"

#include "animation/Animator.h"
#include "animation/CharacterAnimation.h"
#include "animation/CharacterRig.h"
#include "animation/Skeleton.h"
#include "world/CollisionWorld.h"
#include "world/World.h"

#include <raymath.h>

#include <cmath>
#include <optional>

namespace game
{
    namespace
    {
        bool Near(float a, float b, float tolerance = 1e-3f)
        {
            return std::fabs(a - b) <= tolerance;
        }

        bool NearIdentity(const Matrix& m, float tolerance = 1e-3f)
        {
            const Matrix i = MatrixIdentity();
            const float* a = &m.m0;
            const float* b = &i.m0;
            for (int k = 0; k < 16; ++k)
            {
                if (!Near(a[k], b[k], tolerance))
                {
                    return false;
                }
            }
            return true;
        }

        // The stand-in mannequin made by the asset pipeline.
        const CharacterRig* Mannequin()
        {
            static const std::optional<CharacterRig> rig = [] {
                const auto& data = testdata::SampleRegion();
                std::optional<CharacterRig> loaded = LoadCharacterRig(
                    (data.dataRoot.parent_path() / "assets" / "models" / "mannequin" / "mannequin.gltf").string(), "mannequin");
                if (loaded)
                {
                    PrepareLocomotion(*loaded, { "DEF-foot.L", "DEF-toe.L", "DEF-foot.R", "DEF-toe.R" });
                }
                return loaded;
            }();
            return rig ? &*rig : nullptr;
        }

        // Two bones in a line along +Y, the second turning about Z over one second.
        CharacterRig TwoBoneRig()
        {
            CharacterRig rig;
            rig.name = "test";
            rig.skeleton.names = { "base", "tip" };
            rig.skeleton.parents = { -1, 0 };
            SortBones(rig.skeleton);
            rig.skeleton.root = MatrixIdentity();
            rig.skeleton.rest = { BoneTransform{}, BoneTransform{ { 0.0f, 1.0f, 0.0f } } };
            rig.skeleton.inverseBind = { MatrixIdentity(), MatrixTranslate(0.0f, -1.0f, 0.0f) };
            AnimationClip clip;
            clip.name = "bend";
            clip.frameRate = 2.0f;
            clip.frameCount = 3;
            for (int frame = 0; frame < 3; ++frame)
            {
                clip.frames.push_back(BoneTransform{});
                clip.frames.push_back(BoneTransform{ { 0.0f, 1.0f, 0.0f },
                                                     QuaternionFromAxisAngle({ 0.0f, 0.0f, 1.0f }, 0.5f * static_cast<float>(frame)) });
            }
            rig.clips.push_back(clip);
            return rig;
        }
    }

    TEST_CASE(ClipsAreSampledBetweenFramesAndWrapWhenLooping)
    {
        const CharacterRig rig = TwoBoneRig();
        Pose pose;
        SampleClip(rig.clips[0], 2, 0.25f, false, pose); // Halfway between frames 0 and 1
        CHECK(Near(QuaternionToEuler(pose[1].rotation).z, 0.25f));
        SampleClip(rig.clips[0], 2, 5.0f, false, pose); // Held at the end
        CHECK(Near(QuaternionToEuler(pose[1].rotation).z, 1.0f));
        SampleClip(rig.clips[0], 2, 1.25f, true, pose); // Wrapped round to 0.25 s
        CHECK(Near(QuaternionToEuler(pose[1].rotation).z, 0.25f));
    }

    TEST_CASE(PosesBlendAndChainThroughTheSkeleton)
    {
        const CharacterRig rig = TwoBoneRig();
        Pose straight;
        Pose bent;
        SampleClip(rig.clips[0], 2, 0.0f, false, straight);
        SampleClip(rig.clips[0], 2, 1.0f, false, bent);
        Pose half;
        BlendPoses(straight, bent, 0.5f, half);
        CHECK(Near(QuaternionToEuler(half[1].rotation).z, 0.5f));

        // In the rest pose every skinning matrix leaves the mesh where it is.
        std::vector<Matrix> model;
        std::vector<Matrix> skinning;
        ModelSpacePose(rig.skeleton, rig.skeleton.rest, model);
        SkinningMatrices(rig.skeleton, model, skinning);
        CHECK(NearIdentity(skinning[0]) && NearIdentity(skinning[1]));

        // Turning the base carries the tip with it.
        Pose turned = rig.skeleton.rest;
        turned[0].rotation = QuaternionFromAxisAngle({ 0.0f, 0.0f, 1.0f }, PI / 2.0f);
        ModelSpacePose(rig.skeleton, turned, model);
        const Vector3 tip = Vector3Transform(Vector3Zero(), model[1]);
        CHECK(Near(tip.x, -1.0f) && Near(tip.y, 0.0f));
    }

    TEST_CASE(MannequinRigLoadsWithItsClips)
    {
        const CharacterRig* rig = Mannequin();
        CHECK(rig != nullptr);
        if (rig == nullptr)
        {
            return;
        }
        CHECK(rig->skeleton.Count() == 53);
        CHECK(rig->skeleton.order.size() == 53);
        CHECK(rig->skeleton.Find("DEF-head") >= 0);
        for (const char* clip : { "idle", "walk", "jog", "sprint", "crouch_idle", "crouch_walk", "death" })
        {
            CHECK(rig->Clip(clip) != nullptr);
        }
        CHECK(Near(rig->Clip("walk")->Duration(), 1.333f, 0.05f));

        // The mesh was bound in the rest pose: skinning it there changes nothing.
        std::vector<Matrix> model;
        std::vector<Matrix> skinning;
        ModelSpacePose(rig->skeleton, rig->skeleton.rest, model);
        SkinningMatrices(rig->skeleton, model, skinning);
        bool identity = true;
        for (const Matrix& matrix : skinning)
        {
            identity = identity && NearIdentity(matrix, 2e-3f);
        }
        CHECK(identity);

        // Standing: the head is about 1.6-1.75 m up (Y is up).
        const int head = rig->skeleton.Find("DEF-head");
        const Vector3 headPosition = Vector3Transform(Vector3Zero(), model[static_cast<std::size_t>(head)]);
        CHECK(headPosition.y > 1.5f && headPosition.y < 1.8f);
        // The rest pose holds the arms out; standing idle, the hands hang down by the hips.
        const int hand = rig->skeleton.Find("DEF-hand.L");
        const float restHand = Vector3Transform(Vector3Zero(), model[static_cast<std::size_t>(hand)]).y;
        AnimatorState idle;
        Pose pose;
        EvaluateAnimator(*rig, idle, pose);
        ModelSpacePose(rig->skeleton, pose, model);
        const float idleHand = Vector3Transform(Vector3Zero(), model[static_cast<std::size_t>(hand)]).y;
        CHECK(restHand > 1.3f);
        CHECK(idleHand < 1.1f);
    }

    TEST_CASE(MannequinWalkingClipsAreMeasuredFromTheirFeet)
    {
        const CharacterRig* rig = Mannequin();
        CHECK(rig != nullptr);
        if (rig == nullptr)
        {
            return;
        }
        const Locomotion& locomotion = rig->locomotion;
        CHECK(locomotion.idle >= 0 && locomotion.crouchIdle >= 0);
        CHECK(locomotion.walk.speed > 0.8f && locomotion.walk.speed < 2.0f); // A walk: about 1 m/s
        CHECK(locomotion.jog.speed > locomotion.walk.speed);
        CHECK(locomotion.sprint.speed > locomotion.jog.speed && locomotion.sprint.speed < 12.0f);
        CHECK(locomotion.crouchWalk.speed > 0.3f && locomotion.crouchWalk.speed < locomotion.jog.speed);
    }

    TEST_CASE(AnimatorStepsWithTheGroundAndPlaysActionsOverIt)
    {
        const CharacterRig* rig = Mannequin();
        CHECK(rig != nullptr);
        if (rig == nullptr)
        {
            return;
        }
        // Walking at the walk clip's own speed for one of its cycles comes back round to the same phase.
        AnimatorState state;
        const StrideClip& walk = rig->locomotion.walk;
        const float cycle = walk.stride / walk.speed;
        for (int i = 0; i < 100; ++i)
        {
            UpdateAnimator(*rig, state, walk.speed, 0.0f, cycle / 100.0f);
        }
        CHECK(Near(state.phase, 0.0f, 0.02f) || Near(state.phase, 1.0f, 0.02f));

        // Standing still: the stride stops (the idle plays on its own clock).
        const float phase = state.phase;
        UpdateAnimator(*rig, state, 0.0f, 0.0f, 0.5f);
        CHECK(Near(state.phase, phase));

        Pose pose;
        EvaluateAnimator(*rig, state, pose);
        CHECK(pose.size() == rig->skeleton.Count());

        // A death plays over everything and is held at its end.
        PlayAction(*rig, state, "death", true);
        for (int i = 0; i < 300; ++i)
        {
            UpdateAnimator(*rig, state, 0.0f, 0.0f, 1.0f / 60.0f);
        }
        CHECK(state.action == rig->ClipIndex("death"));
        CHECK(Near(state.actionWeight, 1.0f));

        // A hit plays and ends by itself.
        AnimatorState hit;
        PlayAction(*rig, hit, "hit_chest", false);
        for (int i = 0; i < 120; ++i)
        {
            UpdateAnimator(*rig, hit, 0.0f, 0.0f, 1.0f / 60.0f);
        }
        CHECK(hit.action == -1);
        PlayAction(*rig, hit, "no_such_clip", false);
        CHECK(hit.action == -1);
    }

    TEST_CASE(CatalogueCharactersHaveTheirClipsAndFeet)
    {
        const auto& data = testdata::SampleRegion();
        CHECK(data.loaded);
        CHECK(!data.catalogue.characters.empty());
        for (const CharacterDefinition& definition : data.catalogue.characters)
        {
            std::optional<CharacterRig> rig =
                LoadCharacterRig((data.dataRoot.parent_path() / "assets" / definition.file).string(), definition.name);
            CHECK(rig.has_value());
            if (!rig)
            {
                continue;
            }
            CHECK(rig->skeleton.Count() <= 128); // The skinning shaders' limit
            for (const std::string* bone : { &definition.leftAnkle, &definition.leftToe, &definition.rightAnkle, &definition.rightToe })
            {
                CHECK(rig->skeleton.Find(*bone) >= 0);
            }
            PrepareLocomotion(*rig, { definition.leftAnkle, definition.leftToe, definition.rightAnkle, definition.rightToe });
            CHECK(rig->locomotion.idle >= 0 && rig->locomotion.walk.speed > 0.0f && rig->locomotion.crouchWalk.speed > 0.0f);
        }
    }

    TEST_CASE(TestWalkersGoRoundTheirCirclesOnTheGround)
    {
        const CharacterRig* mannequin = Mannequin();
        CHECK(mannequin != nullptr);
        if (mannequin == nullptr)
        {
            return;
        }
        CharacterRigLibrary rigs;
        rigs.Add(*mannequin);

        World world;
        CollisionWorld collision; // Flat ground at height 0
        const EntityID walker = world.CreateEntity();
        world.Transforms().Set(walker, Transform{ { 0.0f, 0.0f, 2.0f } });
        CharacterBody body;
        body.character = ModelIdFromName("mannequin");
        world.Characters().Set(walker, body);
        world.WalkCircles().Set(walker, WalkCircle{ { 0.0f, 0.0f, 0.0f }, 2.0f, 1.0f, 0.0f });

        // A quarter of the way round a 2 m circle at 1 m/s: pi seconds.
        const float step = 1.0f / 60.0f;
        for (int i = 0; i < static_cast<int>(PI / step); ++i)
        {
            UpdateCharacters(world, rigs, collision, step);
        }
        const Vector3 position = world.Transforms().Get(walker)->position;
        CHECK(Near(position.x, 2.0f, 0.05f) && Near(position.z, 0.0f, 0.05f) && Near(position.y, 0.0f));
        const CharacterBody& moved = *world.Characters().Get(walker);
        CHECK(Near(moved.animator.speed, 1.0f));
        // Facing along the circle (-Z here): its +Z turned by the yaw.
        CHECK(Near(std::sin(moved.yaw), 0.0f, 0.05f) && Near(std::cos(moved.yaw), -1.0f, 0.05f));

        std::vector<CharacterDraw> draws;
        CollectCharacterDraws(world, rigs, 0.5f, step, draws);
        CHECK(draws.size() == 1 && draws[0].bones.size() == mannequin->skeleton.Count());
    }
}
