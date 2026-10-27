#include "animation/Animator.h"

#include "animation/PoseEditor.h"

#include <raymath.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

namespace game
{
    namespace
    {
        constexpr float ActionBlendSeconds = 0.15f; // Blending a one-off clip in and out
        constexpr float SlowestStepRate = 0.35f;    // Below this share of a clip's own speed, it is not slowed further
        constexpr float TwoPi = 6.28318530718f;

        // Limping: the stride hurries through the bad leg's step and lingers
        // on the good leg's (up to this much faster and slower), the upper
        // body leans over the bad leg as it takes the weight, and the head
        // stays a little more upright.
        constexpr float LimpRhythm = 0.55f;
        constexpr float LimpWalkLean = 0.25f;     // Radians (~14 degrees)
        constexpr float LimpStandLean = 0.07f;    // Standing, onto the good leg (~4 degrees)
        constexpr float LimpHeadKeepsLevel = 0.5f; // Share of the lean the neck takes back
        constexpr float LimpEaseSeconds = 0.5f;
        constexpr float LimpMovingSpeed = 0.5f;    // Metres per second: walking rather than standing

        float Wrap(float phase)
        {
            return phase - std::floor(phase);
        }

        bool Has(const StrideClip& clip)
        {
            return clip.clip >= 0 && clip.stride > 0.0f;
        }

        // The clip sets the character stands and crouches with: carrying a rifle, its own if the rig has them.
        const Locomotion& Steps(const CharacterRig& rig, const AnimatorState& state)
        {
            return state.armed && rig.armed.idle >= 0 ? rig.armed : rig.locomotion;
        }

        const Locomotion& CrouchedSteps(const CharacterRig& rig, const AnimatorState& state)
        {
            return state.armedCrouch && rig.armed.crouchIdle >= 0 ? Steps(rig, state) : rig.locomotion;
        }

        // How the standing (or crouched) clips mix at `speed`: two neighbours
        // and the share of the second, plus the stride the steps follow.
        struct Mix
        {
            int first = -1;       // Clip index, or -1
            int second = -1;
            bool firstStrides = false; // Sampled by the shared phase (a walking clip), not on its own clock
            bool secondStrides = false;
            float firstOffset = 0.0f;
            float secondOffset = 0.0f;
            float share = 0.0f;   // 0 = all first, 1 = all second
            float stride = 0.0f;  // Metres per cycle at this speed (0 = standing still)
        };

        Mix StandingMix(const Locomotion& locomotion, float speed, bool aiming)
        {
            std::array<const StrideClip*, 3> moving{ &locomotion.walk, &locomotion.jog, &locomotion.sprint };
            Mix mix;
            mix.first = aiming && locomotion.aimIdle >= 0 ? locomotion.aimIdle : locomotion.idle;
            const StrideClip* previous = nullptr;
            for (const StrideClip* clip : moving)
            {
                if (!Has(*clip))
                {
                    continue;
                }
                if (speed <= clip->speed)
                {
                    const float from = previous != nullptr ? previous->speed : 0.0f;
                    mix.share = std::clamp((speed - from) / (clip->speed - from), 0.0f, 1.0f);
                    mix.second = clip->clip;
                    mix.secondStrides = true;
                    mix.secondOffset = clip->offset;
                    if (previous != nullptr)
                    {
                        mix.first = previous->clip;
                        mix.firstStrides = true;
                        mix.firstOffset = previous->offset;
                        mix.stride = previous->stride + (clip->stride - previous->stride) * mix.share;
                    }
                    else
                    {
                        mix.stride = clip->stride;
                    }
                    return mix;
                }
                previous = clip;
            }
            if (previous != nullptr)
            {
                // Faster than the fastest clip: it plays faster still.
                mix.first = previous->clip;
                mix.firstStrides = true;
                mix.firstOffset = previous->offset;
                mix.stride = previous->stride;
            }
            return mix;
        }

        Mix CrouchedMix(const Locomotion& locomotion, float speed)
        {
            Mix mix;
            mix.first = locomotion.crouchIdle;
            if (Has(locomotion.crouchWalk))
            {
                mix.second = locomotion.crouchWalk.clip;
                mix.secondStrides = true;
                mix.secondOffset = locomotion.crouchWalk.offset;
                mix.share = std::clamp(speed / locomotion.crouchWalk.speed, 0.0f, 1.0f);
                mix.stride = locomotion.crouchWalk.stride;
            }
            return mix;
        }

        // The clip at the state's clocks: walking clips by the shared phase, others by the idle clock.
        void SampleOne(const CharacterRig& rig, int clipIndex, bool strides, float offset, const AnimatorState& state, Pose& out)
        {
            const AnimationClip& clip = rig.clips[static_cast<std::size_t>(clipIndex)];
            const float time = strides ? Wrap(state.phase + offset) * clip.Duration() : state.idleTime;
            SampleClip(clip, rig.skeleton.Count(), time, true, out);
        }

        // The mix's pose; false if it has no clips at all.
        bool SampleMix(const CharacterRig& rig, const Mix& mix, const AnimatorState& state, Pose& out, Pose& scratch)
        {
            const bool first = mix.first >= 0;
            const bool second = mix.second >= 0 && mix.share > 0.0f;
            if (first)
            {
                SampleOne(rig, mix.first, mix.firstStrides, mix.firstOffset, state, out);
            }
            if (second)
            {
                SampleOne(rig, mix.second, mix.secondStrides, mix.secondOffset, state, first ? scratch : out);
                if (first)
                {
                    BlendPoses(out, scratch, mix.share, out);
                }
            }
            return first || second;
        }
    }

    void UpdateAnimator(const CharacterRig& rig, AnimatorState& state, float speed, float crouch, float seconds)
    {
        state.speed = std::max(speed, 0.0f);
        state.crouch = std::clamp(crouch, 0.0f, 1.0f);
        state.idleTime += seconds;

        // The stride cycle advances with the ground covered, so feet match the speed.
        const Locomotion& locomotion = Steps(rig, state);
        const Locomotion& crouchedSteps = CrouchedSteps(rig, state);
        const Mix standing = StandingMix(locomotion, state.speed, state.aiming);
        const Mix crouched = CrouchedMix(crouchedSteps, state.speed);
        const auto rate = [&](const Mix& mix, const StrideClip& slowest) {
            if (mix.stride <= 0.0f || state.speed < 0.05f)
            {
                return 0.0f; // Standing still: the feet stay where they are in the stride
            }
            const float least = Has(slowest) ? slowest.speed * SlowestStepRate : 0.0f;
            return std::max(state.speed, least) / mix.stride;
        };
        float cycles = rate(standing, locomotion.walk) * (1.0f - state.crouch) + rate(crouched, crouchedSteps.crouchWalk) * state.crouch;
        if (state.limp > 0.0f)
        {
            // Faster while the bad leg is down (the left is down for the first
            // half of the stride), slower on the good one; scaled so a whole
            // stride takes as long as before and the feet keep pace.
            const float k = LimpRhythm * std::clamp(state.limp, 0.0f, 1.0f);
            cycles *= (1.0f + k * state.limpSide * std::sin(TwoPi * state.phase)) / std::sqrt(1.0f - k * k);
        }
        state.phase = Wrap(state.phase + (state.backwards ? -cycles : cycles) * seconds);

        if (state.action >= 0)
        {
            const float duration = rig.clips[static_cast<std::size_t>(state.action)].Duration();
            state.actionTime += seconds;
            const bool ending = !state.actionHold && state.actionTime > duration - ActionBlendSeconds;
            const float target = ending ? 0.0f : 1.0f;
            const float step = seconds / ActionBlendSeconds;
            state.actionWeight = state.actionWeight < target ? std::min(state.actionWeight + step, target)
                                                             : std::max(state.actionWeight - step, target);
            if (!state.actionHold && state.actionTime >= duration)
            {
                state.action = -1;
                state.actionWeight = 0.0f;
            }
        }
    }

    void PlayAction(const CharacterRig& rig, AnimatorState& state, std::string_view clip, bool hold)
    {
        const int index = rig.ClipIndex(clip);
        if (index < 0)
        {
            return;
        }
        if (state.action != index)
        {
            state.actionWeight = state.action >= 0 ? state.actionWeight : 0.0f;
        }
        state.action = index;
        state.actionTime = 0.0f;
        state.actionHold = hold;
    }

    void EvaluateAnimator(const CharacterRig& rig, const AnimatorState& state, Pose& out)
    {
        thread_local Pose scratch;
        thread_local Pose crouchedPose;
        out = rig.skeleton.rest;

        const Locomotion& locomotion = Steps(rig, state);
        const bool standing = state.crouch < 1.0f && SampleMix(rig, StandingMix(locomotion, state.speed, state.aiming), state, out, scratch);
        if (state.crouch > 0.0f && SampleMix(rig, CrouchedMix(CrouchedSteps(rig, state), state.speed), state, crouchedPose, scratch))
        {
            if (standing)
            {
                BlendPoses(out, crouchedPose, state.crouch, out);
            }
            else
            {
                out = crouchedPose;
            }
        }

        if (state.action >= 0 && state.actionWeight > 0.0f)
        {
            SampleClip(rig.clips[static_cast<std::size_t>(state.action)], rig.skeleton.Count(), state.actionTime, false, scratch);
            BlendPoses(out, scratch, state.actionWeight, out);
        }

        const float lean = LimpLean(state) * (1.0f - state.actionWeight);
        if (lean != 0.0f && rig.humanoid.valid)
        {
            thread_local std::vector<Matrix> modelSpace;
            PoseEditor editor(rig.skeleton, out, modelSpace);
            const Vector3 forward{ 0.0f, 0.0f, 1.0f };
            editor.Rotate(rig.humanoid.spine.front(), QuaternionFromAxisAngle(forward, lean));
            editor.Rotate(rig.humanoid.neck, QuaternionFromAxisAngle(forward, -lean * LimpHeadKeepsLevel));
        }
    }

    void SetLimp(AnimatorState& state, float side, float seconds)
    {
        const float target = side != 0.0f ? 1.0f : 0.0f;
        const float step = seconds / LimpEaseSeconds;
        state.limp = state.limp < target ? std::min(state.limp + step, target) : std::max(state.limp - step, target);
        if (side != 0.0f)
        {
            state.limpSide = side > 0.0f ? 1.0f : -1.0f;
        }
    }

    float LimpLean(const AnimatorState& state)
    {
        if (state.limp <= 0.0f)
        {
            return 0.0f;
        }
        const float side = state.limpSide;
        const float moving = std::clamp(state.speed / LimpMovingSpeed, 0.0f, 1.0f) * (1.0f - 0.5f * state.crouch);
        const float onBadLeg = std::max(0.0f, side * std::sin(TwoPi * state.phase)); // The bad leg carries the weight
        const float walking = -side * LimpWalkLean * onBadLeg; // Over the bad leg
        const float standing = side * LimpStandLean;           // Off it
        return std::clamp(state.limp, 0.0f, 1.0f) * (walking * moving + standing * (1.0f - moving));
    }

    void PrepareLocomotion(CharacterRig& rig, const FootBones& feet)
    {
        rig.locomotion = {};
        rig.armed = {};
        const std::array<int, 4> bones{ rig.skeleton.Find(feet.leftAnkle), rig.skeleton.Find(feet.leftToe),
                                        rig.skeleton.Find(feet.rightAnkle), rig.skeleton.Find(feet.rightToe) };
        const bool hasFeet = std::find(bones.begin(), bones.end(), -1) == bones.end();
        const auto measure = [&](std::string_view name) {
            StrideClip stride;
            stride.clip = rig.ClipIndex(name);
            if (stride.clip < 0)
            {
                return stride;
            }
            const AnimationClip& clip = rig.clips[static_cast<std::size_t>(stride.clip)];
            if (clip.frameCount < 3 || clip.Duration() <= 0.0f)
            {
                return stride;
            }

            // Where each foot touches the ground, frame by frame: the lower of
            // its ankle and toe (the heel lifts before the toe leaves).
            Pose pose;
            std::vector<Matrix> model;
            std::vector<Vector3> lefts;
            std::vector<Vector3> rights;
            std::vector<float> ahead;
            for (int frame = 0; frame < clip.frameCount; ++frame)
            {
                SampleClip(clip, rig.skeleton.Count(), static_cast<float>(frame) / clip.frameRate, false, pose);
                ModelSpacePose(rig.skeleton, pose, model);
                const auto at = [&](int bone) { return Vector3Transform(Vector3Zero(), model[static_cast<std::size_t>(bone)]); };
                const auto contact = [&](int ankle, int toe) {
                    const Vector3 a = at(ankle);
                    const Vector3 t = at(toe);
                    return a.y < t.y ? a : t;
                };
                lefts.push_back(contact(bones[0], bones[1]));
                rights.push_back(contact(bones[2], bones[3]));
                ahead.push_back(at(bones[0]).z - at(bones[2]).z); // Forward is +Z
            }

            // The clips walk on the spot: a foot on the ground slides back
            // under the body at the speed the clip walks at. Running has
            // moments with both feet in the air, which do not count.
            float lowest = 1e9f;
            for (std::size_t f = 0; f < lefts.size(); ++f)
            {
                lowest = std::min({ lowest, lefts[f].y, rights[f].y });
            }
            constexpr float OnTheGround = 0.02f; // Metres above the lowest the feet go
            std::vector<float> speeds;
            for (const std::vector<Vector3>* foot : { &lefts, &rights })
            {
                for (std::size_t f = 0; f + 1 < foot->size(); ++f)
                {
                    const Vector3 from = (*foot)[f];
                    const Vector3 to = (*foot)[f + 1];
                    if (from.y <= lowest + OnTheGround && to.y <= lowest + OnTheGround)
                    {
                        speeds.push_back(std::hypot(to.x - from.x, to.z - from.z) * clip.frameRate);
                    }
                }
            }
            if (speeds.empty())
            {
                return stride;
            }
            std::nth_element(speeds.begin(), speeds.begin() + static_cast<std::ptrdiff_t>(speeds.size() / 2), speeds.end());
            stride.speed = speeds[speeds.size() / 2];
            stride.stride = stride.speed * clip.Duration();
            stride.offset = static_cast<float>(std::max_element(ahead.begin(), ahead.end()) - ahead.begin()) /
                            static_cast<float>(clip.frameCount - 1);
            return stride;
        };
        for (Locomotion* set : { &rig.locomotion, &rig.armed })
        {
            const bool armed = set == &rig.armed;
            const std::string prefix = armed ? "rifle_" : "";
            Locomotion& locomotion = *set;
            locomotion.idle = rig.ClipIndex(prefix + "idle");
            locomotion.crouchIdle = rig.ClipIndex(prefix + "crouch_idle");
            locomotion.aimIdle = armed ? rig.ClipIndex("rifle_aim") : -1;
            if (hasFeet)
            {
                locomotion.walk = measure(prefix + "walk");
                locomotion.jog = measure(armed ? "rifle_run" : "jog");
                locomotion.sprint = measure(prefix + "sprint");
                locomotion.crouchWalk = measure(prefix + "crouch_walk");
            }
        }
    }
}
