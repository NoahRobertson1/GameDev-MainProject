#include "animation/CharacterAnimation.h"

#include "animation/Animator.h"
#include "animation/Humanoid.h"
#include "animation/PoseEditor.h"
#include "animation/Ragdoll.h"
#include "health/BodyHealth.h"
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
        float LerpAngle(float from, float to, float t)
        {
            const float difference = std::remainder(to - from, 2.0f * PI);
            return from + difference * t;
        }

        // Flinching when hit, falling when killed, and (test characters)
        // getting back up a while later. False while dead.
        bool ReactToInjuries(World& world, EntityID entity, CharacterBody& body, const CharacterRig* rig, float deltaSeconds)
        {
            BodyHealth* health = world.BodyHealths().Get(entity);
            if (health == nullptr)
            {
                return true;
            }
            if (Revives* revives = world.Revivals().Get(entity); revives != nullptr && health->dead)
            {
                revives->deadTime += deltaSeconds;
                if (revives->deadTime >= revives->after)
                {
                    const std::uint32_t random = health->randomState;
                    *health = MakeBodyHealth(health->definition);
                    health->randomState = random;
                    body.hitsSeen = health->hits;
                    body.animator.action = -1;
                    body.animator.actionWeight = 0.0f;
                    body.animator.actionHold = false;
                    world.Ragdolls().Remove(entity);
                    revives->deadTime = 0.0f;
                    return true;
                }
            }
            if (rig != nullptr)
            {
                const bool fallen = world.Ragdolls().Has(entity) ||
                                    (body.animator.actionHold && body.animator.action == rig->ClipIndex("death"));
                if (health->dead && !fallen)
                {
                    // Shot dead, or bled out: the body goes limp (or, without a ragdoll, plays its death).
                    if (rig->ragdoll.valid)
                    {
                        StartCharacterRagdoll(world, *rig, entity, deltaSeconds);
                    }
                    else
                    {
                        PlayAction(*rig, body.animator, "death", true);
                    }
                }
                else if (!health->dead && health->hits != body.hitsSeen)
                {
                    PlayAction(*rig, body.animator, health->lastHitPart == BodyPart::Head ? "hit_head" : "hit_chest", false);
                }
            }
            SetLimp(body.animator, LimpingLeg(*health), deltaSeconds);
            body.hitsSeen = health->hits;
            return !health->dead;
        }
    }

    void UpdateCharacters(World& world, const CharacterRigLibrary& rigs, const WorldQuery& query, float deltaSeconds)
    {
        world.Characters().ForEach([&](EntityID entity, CharacterBody& body) {
            Transform* transform = world.Transforms().Get(entity);
            if (transform == nullptr || world.Players().Has(entity))
            {
                return; // The player's body follows the player (see player/PlayerBody)
            }
            body.previousPosition = transform->position;
            body.previousYaw = body.yaw;
            const CharacterRig* rig = rigs.Find(body.character);
            const bool alive = ReactToInjuries(world, entity, body, rig, deltaSeconds);

            if (!alive)
            {
                body.moveSpeed = 0.0f;
            }
            else if (WalkCircle* walk = world.WalkCircles().Get(entity))
            {
                // Injured legs limp along more slowly.
                const BodyHealth* health = world.BodyHealths().Get(entity);
                const float speed = walk->speed * (health != nullptr ? Effects(*health).moveSpeedScale : 1.0f);
                walk->angle += speed / walk->radius * deltaSeconds;
                const float x = walk->centre.x + walk->radius * std::sin(walk->angle);
                const float z = walk->centre.z + walk->radius * std::cos(walk->angle);
                transform->position = { x, query.GroundHeight(x, z), z };
                body.yaw = std::atan2(std::cos(walk->angle), -std::sin(walk->angle)); // Along the circle
                body.moveSpeed = speed;
            }

            if (rig != nullptr)
            {
                body.animator.armed = world.Firearms().Has(entity); // Walks and runs as one carrying a rifle
                UpdateAnimator(*rig, body.animator, body.moveSpeed, body.crouch, deltaSeconds);
            }
        });
    }

    void CollectCharacterDraws(const World& world, const CharacterRigLibrary& rigs, float alpha, float stepSeconds,
                               std::vector<CharacterDraw>& out)
    {
        thread_local Pose pose;
        thread_local std::vector<Matrix> modelSpace;
        std::size_t count = 0;
        world.Characters().ForEach([&](EntityID entity, const CharacterBody& body) {
            const Transform* transform = world.Transforms().Get(entity);
            const CharacterRig* rig = rigs.Find(body.character);
            if (transform == nullptr || rig == nullptr || world.Players().Has(entity))
            {
                return;
            }
            if (out.size() <= count)
            {
                out.emplace_back();
            }
            CharacterDraw& draw = out[count++];
            draw.character = body.character;
            draw.hidden.clear();
            draw.overlayHidden.clear();
            draw.held.clear();
            draw.cull = true;
            draw.position = Vector3Lerp(body.previousPosition, transform->position, alpha);
            const float yaw = LerpAngle(body.previousYaw, body.yaw, alpha);
            draw.transform = MatrixMultiply(MatrixRotateY(yaw), MatrixTranslate(draw.position.x, draw.position.y, draw.position.z));

            if (const Ragdoll* ragdoll = world.Ragdolls().Get(entity); ragdoll != nullptr && rig->ragdoll.valid)
            {
                // Gone limp: where the ragdoll's points have fallen.
                draw.transform = ragdoll->modelToWorld;
                RagdollModelSpace(*rig, *ragdoll, alpha, modelSpace);
                SkinningMatrices(rig->skeleton, modelSpace, draw.bones);
                return;
            }

            // The animation a little further on, matching the position.
            AnimatorState state = body.animator;
            UpdateAnimator(*rig, state, state.speed, state.crouch, alpha * stepSeconds);
            EvaluateAnimator(*rig, state, pose);
            PoseEditor editor(rig->skeleton, pose, modelSpace);

            // A rifle where the animation's hands hold it, the hands then right on its grips.
            const Firearm* firearm = world.Firearms().Get(entity);
            if (firearm != nullptr && rig->humanoid.valid && !firearm->definition.viewModel.empty())
            {
                if (body.animator.aiming)
                {
                    TurnUpperBody(editor, rig->humanoid, 0.0f, body.aimPitch); // Up or down at what it aims at
                }
                FirearmHold hold;
                hold.rifle = CarriedFirearm(editor, rig->humanoid, firearm->definition.hands, { 0.0f, 1.0f, 0.0f });
                hold.bolt = hold.rifle; // Closed
                hold.hands = &firearm->definition.hands;
                HoldFirearm(editor, rig->humanoid, hold, rig->skeleton.rest);
                const Matrix rifle = MatrixMultiply(hold.rifle, draw.transform);
                const std::string& name = firearm->definition.viewModel;
                for (const std::string& part : { name, name + "_bolt", name + "_sleeve" })
                {
                    draw.held.push_back({ ModelIdFromName(part), rifle });
                }
            }
            // The Stalker's knife: in its right hand at its side, brought up as it comes at them, thrust when it stabs.
            if (const Stalker* stalker = world.Stalkers().Get(entity); stalker != nullptr && rig->humanoid.valid && !stalker->blade.empty())
            {
                const ArmBones& arm = rig->humanoid.right;
                const float age = stalker->strikeAge + alpha * stepSeconds;
                const float thrust = age < 0.09f ? age / 0.09f : 1.0f - std::clamp((age - 0.2f) / 0.35f, 0.0f, 1.0f);
                const float up = std::clamp(std::max(stalker->bladeUp, thrust), 0.0f, 1.0f);
                Matrix knife{};
                if (up > 0.001f)
                {
                    // Where it holds the knife ready, and at the end of the thrust (characters face +Z; their right is -X):
                    // the knife's own frame turned round to face that way, point up and forward, level as it goes in.
                    const Vector3 shoulder = editor.Position(arm.upperArm);
                    const float t = thrust * thrust * (3.0f - 2.0f * thrust);
                    const Vector3 at = Vector3Add(shoulder, Vector3Lerp({ 0.03f, -0.36f, 0.24f }, { 0.12f, -0.10f, 0.52f }, t));
                    const float pitch = 0.75f + (0.05f - 0.75f) * t; // Radians the point is raised
                    const Matrix ready = MatrixMultiply(MatrixMultiply(MatrixRotateX(pitch), MatrixRotateY(PI)), MatrixTranslate(at.x, at.y, at.z));
                    const HandPlacement held = Blend(HandAsPlaced(editor, arm, stalker->bladeGrip), PlaceGrip(stalker->bladeGrip, ready),
                                                     up * up * (3.0f - 2.0f * up));
                    PlaceHand(editor, arm, held, rig->skeleton.rest);
                }
                knife = HoldInHand(editor, arm, stalker->bladeGrip, rig->skeleton.rest);
                draw.held.push_back({ ModelIdFromName(stalker->blade), MatrixMultiply(knife, draw.transform) });
            }
            SkinningMatrices(rig->skeleton, modelSpace, draw.bones);
        });
        out.resize(count);
    }
}
