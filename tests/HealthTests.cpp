#include "TestFramework.h"
#include "SampleRegion.h"

#include "animation/Animator.h"
#include "animation/CharacterAnimation.h"
#include "animation/CharacterRig.h"
#include "animation/HitZones.h"
#include "animation/Humanoid.h"
#include "animation/PoseEditor.h"
#include "animation/Ragdoll.h"
#include "combat/Ballistics.h"
#include "combat/Firearms.h"
#include "health/BodyHealth.h"
#include "health/HealthLoader.h"
#include "world/CollisionWorld.h"
#include "world/RegionLoader.h"
#include "world/World.h"

#include <raymath.h>

#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace game
{
    namespace
    {
        constexpr float Step = 1.0f / 60.0f;

        bool Near(float a, float b, float tolerance = 1e-3f)
        {
            return std::fabs(a - b) <= tolerance;
        }

        // The game's own data/health.json.
        const HealthDefinitions& Definitions()
        {
            static const HealthDefinitions definitions = [] {
                LoadMessages messages;
                const std::optional<HealthDefinitions> loaded =
                    LoadHealthDefinitions(testdata::SampleRegion().dataRoot, "health.json", messages);
                return loaded ? *loaded : HealthDefinitions{};
            }();
            return definitions;
        }

        // The mannequin with its bones found and hit zones made, in a library.
        const CharacterRigLibrary& Rigs()
        {
            static const CharacterRigLibrary library = [] {
                CharacterRigLibrary rigs;
                const auto& data = testdata::SampleRegion();
                const CharacterDefinition* definition = FindCharacter(data.catalogue, "mannequin");
                if (definition == nullptr)
                {
                    return rigs;
                }
                std::optional<CharacterRig> rig = LoadCharacterRig(
                    (data.dataRoot.parent_path() / "assets" / definition->file).string(), "mannequin");
                if (rig)
                {
                    const FootBones feet{ definition->leftAnkle, definition->leftToe, definition->rightAnkle, definition->rightToe };
                    PrepareLocomotion(*rig, feet);
                    PrepareHumanoid(*rig, { definition->spine, definition->neck, definition->head, definition->leftArm,
                                            definition->rightArm, definition->eye });
                    PrepareHitZones(*rig, feet, Definitions());
                    PrepareRagdoll(*rig, feet);
                    rigs.Add(std::move(*rig));
                }
                return rigs;
            }();
            return library;
        }

        // A mannequin standing at the origin, facing +Z (its left is +X).
        EntityID AddPerson(World& world)
        {
            const EntityID person = world.CreateEntity();
            world.Transforms().Set(person, Transform{});
            CharacterBody body;
            body.character = ModelIdFromName("mannequin");
            world.Characters().Set(person, body);
            world.BodyHealths().Set(person, MakeBodyHealth(Definitions()));
            return person;
        }

        float PartHealth(const BodyHealth& health, BodyPart part)
        {
            return CurrentHealth(health, part);
        }
    }

    TEST_CASE(HealthDataHasSevenPartsLikeTarkov)
    {
        const HealthDefinitions& definitions = Definitions();
        const BodyHealth health = MakeBodyHealth(definitions);
        CHECK(Near(TotalMaximumHealth(health), 440.0f));
        CHECK(Near(TotalHealth(health), 440.0f));
        CHECK(definitions.parts[static_cast<std::size_t>(BodyPart::Head)].vital);
        CHECK(definitions.parts[static_cast<std::size_t>(BodyPart::Thorax)].vital);
        CHECK(!definitions.parts[static_cast<std::size_t>(BodyPart::Stomach)].vital);
        CHECK(Near(MaximumHealth(health, BodyPart::Head), 35.0f));

        BodyPart part = BodyPart::Head;
        CHECK(BodyPartFromString("rightLeg", part) && part == BodyPart::RightLeg);
        CHECK(!BodyPartFromString("tail", part));
        CHECK(DisplayName(BodyPart::LeftArm) == "left arm");
    }

    TEST_CASE(HealthFileNeedsEveryPart)
    {
        LoadMessages missing;
        CHECK(!ParseHealthDefinitions(R"({ "parts": { "head": { "health": 35, "hitRadius": 0.1 } } })", "health.json", missing));
        CHECK(missing.error.find("thorax") != std::string::npos);

        std::string parts;
        for (std::size_t i = 0; i < BodyPartCount; ++i)
        {
            parts += std::string(i > 0 ? "," : "") + "\"" + std::string(ToString(static_cast<BodyPart>(i))) +
                     "\": { \"health\": 50, \"vital\": " + (i < 2 ? "true" : "false") + ", \"hitRadius\": 0.1 }";
        }
        LoadMessages good;
        const std::optional<HealthDefinitions> loaded = ParseHealthDefinitions("{ \"parts\": {" + parts + "} }", "health.json", good);
        CHECK(loaded.has_value() && Near(loaded->parts[3].health, 50.0f));

        LoadMessages negative;
        CHECK(!ParseHealthDefinitions("{ \"parts\": {" + parts + "}, \"bleeding\": { \"lightRate\": -1 } }", "health.json", negative));
    }

    TEST_CASE(DamageStaysInThePartUntilItIsDestroyedThenSpreads)
    {
        BodyHealth health = MakeBodyHealth(Definitions());
        CHECK(Near(DamageBodyPart(health, BodyPart::LeftLeg, 30.0f, DamageKind::Bullet), 30.0f));
        CHECK(Near(PartHealth(health, BodyPart::LeftLeg), 35.0f));
        CHECK(Near(PartHealth(health, BodyPart::Thorax), 85.0f));

        // 50 more: 35 destroys the leg, the other 15 is shared among the six other parts.
        CHECK(Near(DamageBodyPart(health, BodyPart::LeftLeg, 50.0f, DamageKind::Bullet), 50.0f));
        CHECK(IsDestroyed(health, BodyPart::LeftLeg));
        CHECK(Near(PartHealth(health, BodyPart::Thorax), 85.0f - 2.5f));
        CHECK(Near(PartHealth(health, BodyPart::RightLeg), 65.0f - 2.5f));
        CHECK(!health.dead);

        // A destroyed stomach passes on half as much again.
        BodyHealth belly = MakeBodyHealth(Definitions());
        DamageBodyPart(belly, BodyPart::Stomach, 70.0f, DamageKind::Bullet);
        CHECK(IsDestroyed(belly, BodyPart::Stomach) && !belly.dead);
        DamageBodyPart(belly, BodyPart::Stomach, 12.0f, DamageKind::Bullet);
        CHECK(Near(PartHealth(belly, BodyPart::Head), 35.0f - 3.0f)); // 12 x 1.5 / 6
    }

    TEST_CASE(LosingTheHeadOrThoraxKills)
    {
        BodyHealth head = MakeBodyHealth(Definitions());
        const WoundResult shot = Wound(head, BodyPart::Head, 70.0f, {}, DamageKind::Bullet);
        CHECK(shot.killed && head.dead);
        CHECK(head.fatalPart == BodyPart::Head && head.causeOfDeath == DamageKind::Bullet);
        CHECK(Near(PartHealth(head, BodyPart::Thorax), 85.0f)); // Nothing is shared out once dead
        CHECK(Wound(head, BodyPart::Thorax, 70.0f, {}, DamageKind::Bullet).damage == 0.0f); // The dead take no more

        BodyHealth chest = MakeBodyHealth(Definitions());
        CHECK(!Wound(chest, BodyPart::Thorax, 70.0f, {}, DamageKind::Bullet).killed); // One rifle round to the chest is survived...
        CHECK(Wound(chest, BodyPart::Thorax, 70.0f, {}, DamageKind::Bullet).killed);  // ...two are not
        CHECK(chest.fatalPart == BodyPart::Thorax && chest.hits == 2);
    }

    TEST_CASE(WoundsBleedAndBreakBonesByChance)
    {
        const WoundChances certain{ 0.0f, 1.0f, 1.0f };
        BodyHealth health = MakeBodyHealth(Definitions());
        const WoundResult arm = Wound(health, BodyPart::RightArm, 10.0f, certain, DamageKind::Bullet);
        CHECK(arm.bleeding == Bleeding::Heavy && arm.fracture);
        CHECK(health.parts[static_cast<std::size_t>(BodyPart::RightArm)].fractured);

        // Only limbs break, and a light bleed does not replace a heavy one.
        const WoundResult chest = Wound(health, BodyPart::Thorax, 10.0f, certain, DamageKind::Bullet);
        CHECK(!chest.fracture && !health.parts[static_cast<std::size_t>(BodyPart::Thorax)].fractured);
        const WoundResult again = Wound(health, BodyPart::RightArm, 1.0f, { 1.0f, 0.0f, 0.0f }, DamageKind::Bullet);
        CHECK(again.bleeding == Bleeding::None);
        CHECK(health.parts[static_cast<std::size_t>(BodyPart::RightArm)].bleeding == Bleeding::Heavy);

        BodyHealth clean = MakeBodyHealth(Definitions());
        const WoundResult graze = Wound(clean, BodyPart::LeftLeg, 10.0f, {}, DamageKind::Bullet);
        CHECK(graze.bleeding == Bleeding::None && !graze.fracture);
    }

    TEST_CASE(BleedingDrainsHealthUntilItStopsOrKills)
    {
        const BleedingDefinition& rates = Definitions().bleeding;
        BodyHealth light = MakeBodyHealth(Definitions());
        light.parts[static_cast<std::size_t>(BodyPart::LeftArm)].bleeding = Bleeding::Light;
        for (int i = 0; i < 600; ++i)
        {
            UpdateBodyHealth(light, Step);
        }
        CHECK(Near(PartHealth(light, BodyPart::LeftArm), 60.0f - rates.lightRate * 10.0f, 0.05f));
        for (int i = 0; i < static_cast<int>(rates.lightClotTime / Step) + 10; ++i)
        {
            UpdateBodyHealth(light, Step);
        }
        CHECK(light.parts[static_cast<std::size_t>(BodyPart::LeftArm)].bleeding == Bleeding::None); // Stopped by itself
        const float after = TotalHealth(light);
        UpdateBodyHealth(light, 1.0f);
        CHECK(Near(TotalHealth(light), after));

        // A heavy bleed does not stop: from a destroyed leg it drains the rest of the body until it kills.
        BodyHealth heavy = MakeBodyHealth(Definitions());
        DamageBodyPart(heavy, BodyPart::RightLeg, 65.0f, DamageKind::Bullet);
        heavy.parts[static_cast<std::size_t>(BodyPart::RightLeg)].bleeding = Bleeding::Heavy;
        float seconds = 0.0f;
        while (!heavy.dead && seconds < 3600.0f)
        {
            UpdateBodyHealth(heavy, Step);
            seconds += Step;
        }
        CHECK(heavy.dead && heavy.causeOfDeath == DamageKind::Bleeding);
        CHECK(seconds > 60.0f && seconds < 600.0f); // Minutes, not seconds or hours
    }

    TEST_CASE(InjuredLegsLimpAndInjuredArmsWaver)
    {
        BodyHealth health = MakeBodyHealth(Definitions());
        const InjuryEffects whole = Effects(health);
        CHECK(whole.canRun && Near(whole.moveSpeedScale, 1.0f) && Near(whole.swayScale, 1.0f) && Near(whole.handlingScale, 1.0f));

        DamageBodyPart(health, BodyPart::LeftLeg, 40.0f, DamageKind::Bullet);
        CHECK(Effects(health).canRun); // Hurt, but not broken or destroyed

        health.parts[static_cast<std::size_t>(BodyPart::LeftLeg)].fractured = true;
        const InjuryEffects limping = Effects(health);
        CHECK(!limping.canRun && Near(limping.moveSpeedScale, Definitions().effects.oneLegSpeedScale));
        DamageBodyPart(health, BodyPart::RightLeg, 65.0f, DamageKind::Bullet);
        CHECK(Near(Effects(health).moveSpeedScale, Definitions().effects.bothLegsSpeedScale));

        health.parts[static_cast<std::size_t>(BodyPart::RightArm)].fractured = true;
        CHECK(Near(Effects(health).swayScale, Definitions().effects.armSwayScale));
        CHECK(Near(Effects(health).handlingScale, Definitions().effects.armHandlingScale));

        // The rifle in injured hands: slower to work and aim.
        Firearm firearm = MakeFirearm(FirearmDefinition{}, 0);
        firearm.action = FirearmAction::OpeningBolt;
        const float normal = ActionDuration(firearm);
        firearm.handlingScale = 1.5f;
        CHECK(Near(ActionDuration(firearm), normal * 1.5f));
    }

    TEST_CASE(OnlyLongFallsHurtTheLegs)
    {
        const FallDefinition& fall = Definitions().fall;
        BodyHealth health = MakeBodyHealth(Definitions());
        CHECK(Fall(health, fall.safeHeight - 0.5f).damage == 0.0f);
        CHECK(health.hits == 0);

        const WoundResult hard = Fall(health, fall.safeHeight + 1.0f);
        CHECK(Near(hard.damage, fall.damagePerMetre * 2.0f));
        CHECK(Near(PartHealth(health, BodyPart::LeftLeg), 65.0f - fall.damagePerMetre));
        CHECK(Near(PartHealth(health, BodyPart::Thorax), 85.0f));

        BodyHealth cliff = MakeBodyHealth(Definitions());
        CHECK(Fall(cliff, 20.0f).killed && cliff.causeOfDeath == DamageKind::Fall);
    }

    TEST_CASE(MannequinHasHitZonesForEveryPart)
    {
        const CharacterRig* rig = Rigs().Find(ModelIdFromName("mannequin"));
        CHECK(rig != nullptr);
        if (rig == nullptr)
        {
            return;
        }
        std::array<int, BodyPartCount> zones{};
        for (const HitZone& zone : rig->hitZones)
        {
            ++zones[static_cast<std::size_t>(zone.part)];
        }
        for (const int count : zones)
        {
            CHECK(count > 0);
        }
    }

    TEST_CASE(BulletsFindTheBodyPartTheyPassThrough)
    {
        World world;
        const EntityID person = AddPerson(world);
        const CharacterRigLibrary& rigs = Rigs();
        const Vector3 back{ 0.0f, 0.0f, -1.0f };
        const auto shoot = [&](float x, float y) {
            return RaycastCharacters(world, rigs, { x, y, 5.0f }, back, 20.0f, InvalidEntity);
        };

        const std::optional<CharacterHit> head = shoot(0.0f, 1.65f);
        CHECK(head && head->entity == person && head->part == BodyPart::Head);
        CHECK(head && head->distance > 4.5f && head->distance < 5.0f && head->normal.z > 0.5f); // On its face, facing the shot
        const std::optional<CharacterHit> chest = shoot(0.0f, 1.35f);
        CHECK(chest && chest->part == BodyPart::Thorax);
        const std::optional<CharacterHit> belly = shoot(0.0f, 1.0f);
        CHECK(belly && belly->part == BodyPart::Stomach);
        const std::optional<CharacterHit> left = shoot(0.1f, 0.5f);
        CHECK(left && left->part == BodyPart::LeftLeg);
        const std::optional<CharacterHit> right = shoot(-0.1f, 0.5f);
        CHECK(right && right->part == BodyPart::RightLeg);
        CHECK(!shoot(1.0f, 1.0f));                       // Beside it
        CHECK(!shoot(0.0f, 2.2f));                       // Over its head
        CHECK(!RaycastCharacters(world, rigs, { 0.0f, 1.35f, 5.0f }, back, 20.0f, person)); // Its own shot
        CHECK(!RaycastCharacters(world, rigs, { 0.0f, 1.35f, 5.0f }, back, 4.0f, InvalidEntity)); // Too short

        // An arm, from the side: the outside of the left forearm comes first.
        std::vector<HitCapsule> capsules;
        CHECK(CharacterHitZones(world, rigs, person, capsules));
        for (const HitCapsule& capsule : capsules)
        {
            if (capsule.part == BodyPart::LeftArm)
            {
                const Vector3 middle = Vector3Lerp(capsule.from, capsule.to, 0.5f);
                const std::optional<CharacterHit> arm =
                    RaycastCharacters(world, rigs, { 5.0f, middle.y, middle.z }, { -1.0f, 0.0f, 0.0f }, 20.0f, InvalidEntity);
                CHECK(arm && arm->part == BodyPart::LeftArm);
                break;
            }
        }
    }

    TEST_CASE(ARifleBulletWoundsThePersonItHits)
    {
        World world;
        CollisionWorld collision;
        collision.Rebuild(world);
        const EntityID person = AddPerson(world);
        const CharacterRaycast people = [&](Vector3 origin, Vector3 direction, float maxDistance, EntityID ignore) {
            return RaycastCharacters(world, Rigs(), origin, direction, maxDistance, ignore);
        };
        FirearmDefinition rifle;
        rifle.wounds = {};
        const EntityID shooter = world.CreateEntity();

        // In the chest from 30 m: badly hurt, and the bullet stops in them.
        FireProjectile(world, shooter, { 0.0f, 1.35f, 30.0f }, { 0.0f, 0.0f, -1.0f }, rifle);
        for (int i = 0; i < 60 && !world.Projectiles().empty(); ++i)
        {
            UpdateProjectiles(world, collision, Step, people);
        }
        const BodyHealth& health = *world.BodyHealths().Get(person);
        CHECK(world.Projectiles().empty());
        CHECK(Near(PartHealth(health, BodyPart::Thorax), 85.0f - rifle.damage));
        CHECK(!health.dead && health.hits == 1 && health.lastAttacker == shooter);
        CHECK(world.PendingImpacts().size() == 1 && world.PendingImpacts().front().blood);

        // In the head: dead.
        FireProjectile(world, shooter, { 0.0f, 1.65f, 30.0f }, { 0.0f, 0.0f, -1.0f }, rifle);
        for (int i = 0; i < 60 && !world.Projectiles().empty(); ++i)
        {
            UpdateProjectiles(world, collision, Step, people);
        }
        CHECK(health.dead && health.fatalPart == BodyPart::Head);
    }

    TEST_CASE(BulletsDoNothingToTheStalkerUnlessItIsComingAtYou)
    {
        World world;
        CollisionWorld collision;
        collision.Rebuild(world);
        const EntityID person = AddPerson(world);
        world.Stalkers().Set(person, Stalker{});
        const CharacterRaycast people = [&](Vector3 origin, Vector3 direction, float maxDistance, EntityID ignore) {
            return RaycastCharacters(world, Rigs(), origin, direction, maxDistance, ignore);
        };
        FirearmDefinition rifle;
        rifle.wounds = {};
        const EntityID shooter = world.CreateEntity();
        const auto shoot = [&] {
            FireProjectile(world, shooter, { 0.0f, 1.35f, 30.0f }, { 0.0f, 0.0f, -1.0f }, rifle);
            for (int i = 0; i < 60 && !world.Projectiles().empty(); ++i)
            {
                UpdateProjectiles(world, collision, Step, people);
            }
        };
        const BodyHealth& health = *world.BodyHealths().Get(person);

        // Standing watching: the shot finds nothing (no wound, no blood), and it knows it was shot at.
        world.Stalkers().Get(person)->state = StalkerState::Observing;
        shoot();
        CHECK(health.hits == 0 && !health.dead && Near(PartHealth(health, BodyPart::Thorax), 85.0f));
        CHECK(world.PendingImpacts().empty() && world.Stalkers().Get(person)->shotAt);

        // Coming at them (or lying in wait): flesh like anyone.
        world.Stalkers().Get(person)->state = StalkerState::Attacking;
        shoot();
        CHECK(health.hits == 1 && Near(PartHealth(health, BodyPart::Thorax), 85.0f - rifle.damage));
        world.Stalkers().Get(person)->state = StalkerState::PreparingAmbush;
        shoot();
        CHECK(health.hits == 2);
    }

    TEST_CASE(CharactersFallWhenKilledAndTestOnesGetBackUp)
    {
        World world;
        CollisionWorld collision;
        collision.Rebuild(world);
        const EntityID person = AddPerson(world);
        world.Revivals().Set(person, Revives{ 2.0f });
        const CharacterRig& rig = *Rigs().Find(ModelIdFromName("mannequin"));

        // Hit but alive: a flinch.
        Wound(*world.BodyHealths().Get(person), BodyPart::LeftArm, 10.0f, {}, DamageKind::Bullet);
        UpdateCharacters(world, Rigs(), collision, Step);
        CHECK(world.Characters().Get(person)->animator.action == rig.ClipIndex("hit_chest"));

        // Killed: goes limp and stays down...
        Wound(*world.BodyHealths().Get(person), BodyPart::Head, 70.0f, {}, DamageKind::Bullet);
        UpdateCharacters(world, Rigs(), collision, Step);
        CHECK(world.Ragdolls().Has(person));
        for (int i = 0; i < 60; ++i)
        {
            UpdateCharacters(world, Rigs(), collision, Step);
            UpdateRagdolls(world, Rigs(), collision, Step);
        }
        CHECK(world.Ragdolls().Has(person));

        // ...until it revives, whole again and standing.
        for (int i = 0; i < 120; ++i)
        {
            UpdateCharacters(world, Rigs(), collision, Step);
        }
        const BodyHealth& health = *world.BodyHealths().Get(person);
        CHECK(!health.dead && Near(TotalHealth(health), 440.0f));
        CHECK(!world.Ragdolls().Has(person));
    }

    TEST_CASE(ARagdollFallsTheWayItIsShotAndSettlesOnTheGround)
    {
        World world;
        CollisionWorld collision;
        collision.Rebuild(world);
        const EntityID person = AddPerson(world);
        const CharacterRig& rig = *Rigs().Find(ModelIdFromName("mannequin"));
        CHECK(rig.ragdoll.valid);
        const auto lengths = [&](const Ragdoll& ragdoll) {
            std::vector<float> out;
            for (const RagdollRig::Link& link : rig.ragdoll.links)
            {
                out.push_back(Vector3Distance(ragdoll.points[static_cast<std::size_t>(link.a)], ragdoll.points[static_cast<std::size_t>(link.b)]));
            }
            return out;
        };

        // Shot in the face (the bullet going -Z; the mannequin faces +Z): it falls backwards.
        const Ragdoll start = StartRagdoll(rig, world.Characters().Get(person)->animator, MatrixIdentity(), {}, { 0.0f, 0.0f, -3.0f },
                                           BodyPart::Head, Step);
        CHECK(start.points.size() == RagdollRig::PointCount);
        CHECK(start.points[RagdollRig::HeadTop].y > 1.5f);
        const std::vector<float> standing = lengths(start);
        world.Ragdolls().Set(person, start);
        float seconds = 0.0f;
        while (!world.Ragdolls().Get(person)->asleep && seconds < 5.0f)
        {
            UpdateRagdolls(world, Rigs(), collision, Step);
            seconds += Step;
        }
        const Ragdoll& fallen = *world.Ragdolls().Get(person);
        CHECK(fallen.asleep && seconds > 0.4f && seconds < 3.0f); // Falls in moments, then lies still
        CHECK(fallen.points[RagdollRig::HeadTop].y < 0.25f);       // Lying down...
        CHECK(fallen.points[RagdollRig::Chest].y < 0.25f);
        CHECK(fallen.points[RagdollRig::HeadTop].z < -0.8f);       // ...on its back, behind where it stood
        for (const Vector3& point : fallen.points)
        {
            CHECK(point.y > 0.0f); // Nothing through the ground
        }

        // Still in one piece: the bones (rigid links) kept their lengths.
        const std::vector<float> after = lengths(fallen);
        for (std::size_t i = 0; i < rig.ragdoll.links.size(); ++i)
        {
            const RagdollRig::Link& link = rig.ragdoll.links[i];
            if (link.shortest == link.longest)
            {
                CHECK(Near(after[i], standing[i], 0.03f));
            }
        }

        // Drawn there: its head bone is where the ragdoll's head is.
        std::vector<Matrix> modelSpace;
        RagdollModelSpace(rig, fallen, 1.0f, modelSpace);
        const Matrix& head = modelSpace[static_cast<std::size_t>(rig.humanoid.head)];
        CHECK(Vector3Distance({ head.m12, head.m13, head.m14 }, fallen.points[RagdollRig::Chest]) < 0.4f);

        // Shot in the back instead, it falls forwards.
        World other;
        const EntityID second = AddPerson(other);
        other.Ragdolls().Set(second, StartRagdoll(rig, other.Characters().Get(second)->animator, MatrixIdentity(), {},
                                                  { 0.0f, 0.0f, 3.0f }, BodyPart::Thorax, Step));
        for (int i = 0; i < 180; ++i)
        {
            UpdateRagdolls(other, Rigs(), collision, Step);
        }
        CHECK(other.Ragdolls().Get(second)->points[RagdollRig::HeadTop].z > 0.8f);
    }

    TEST_CASE(ALimpLeansOverTheBadLegAndHurriesItsStep)
    {
        const CharacterRig& rig = *Rigs().Find(ModelIdFromName("mannequin"));
        AnimatorState state;
        CHECK(LimpLean(state) == 0.0f);
        for (int i = 0; i < 60; ++i)
        {
            SetLimp(state, 1.0f, Step); // The left leg
        }
        CHECK(Near(state.limp, 1.0f) && Near(state.limpSide, 1.0f));

        // Standing: off the bad (left, +X) leg, leaning to the right.
        CHECK(LimpLean(state) > 0.0f);

        // Walking: over the bad leg while it is down (the first half of the stride), upright on the good one.
        state.speed = 1.2f;
        state.phase = 0.25f;
        CHECK(LimpLean(state) < -0.2f);
        state.phase = 0.75f;
        CHECK(Near(LimpLean(state), 0.0f));

        // The stride hurries through the bad leg's half: less time on it than on the good one...
        float onBad = 0.0f;
        float total = 0.0f;
        state.phase = 0.0f;
        while (total < 20.0f)
        {
            UpdateAnimator(rig, state, 1.2f, 0.0f, Step);
            total += Step;
            onBad += state.phase < 0.5f ? Step : 0.0f;
        }
        CHECK(onBad / total < 0.45f);

        // ...yet a whole stride takes about as long as without the limp, so the feet keep pace.
        AnimatorState even;
        AnimatorState limping = state;
        limping.phase = even.phase = 0.0f;
        float evenTurns = 0.0f;
        float limpTurns = 0.0f;
        for (int i = 0; i < 1200; ++i)
        {
            const float a = even.phase;
            const float b = limping.phase;
            UpdateAnimator(rig, even, 1.2f, 0.0f, Step);
            UpdateAnimator(rig, limping, 1.2f, 0.0f, Step);
            evenTurns += even.phase < a ? 1.0f : 0.0f;
            limpTurns += limping.phase < b ? 1.0f : 0.0f;
        }
        CHECK(std::fabs(evenTurns - limpTurns) <= 1.0f);

        // Both legs hurt: no limp, a shuffle.
        BodyHealth health = MakeBodyHealth(Definitions());
        health.parts[static_cast<std::size_t>(BodyPart::RightLeg)].fractured = true;
        CHECK(Near(LimpingLeg(health), -1.0f));
        health.parts[static_cast<std::size_t>(BodyPart::LeftLeg)].fractured = true;
        CHECK(LimpingLeg(health) == 0.0f);
    }
}


namespace game
{
    namespace
    {
        // A character from the asset catalogue, prepared as the game does.
        std::optional<CharacterRig> LoadPrepared(std::string_view name)
        {
            const auto& data = testdata::SampleRegion();
            const CharacterDefinition* definition = FindCharacter(data.catalogue, name);
            if (definition == nullptr)
            {
                return std::nullopt;
            }
            std::optional<CharacterRig> rig =
                LoadCharacterRig((data.dataRoot.parent_path() / "assets" / definition->file).string(), name);
            if (rig)
            {
                const FootBones feet{ definition->leftAnkle, definition->leftToe, definition->rightAnkle, definition->rightToe };
                PrepareLocomotion(*rig, feet);
                PrepareHumanoid(*rig, { definition->spine, definition->neck, definition->head, definition->leftArm,
                                        definition->rightArm, definition->eye });
                PrepareHitZones(*rig, feet, Definitions());
                PrepareRagdoll(*rig, feet);
            }
            return rig;
        }
    }

    TEST_CASE(MakeHumanPeopleHaveEverythingTheGameUses)
    {
        for (const std::string_view name : { "player_body", "scavenger_a", "scavenger_b", "scavenger_c" })
        {
            const std::optional<CharacterRig> rig = LoadPrepared(name);
            CHECK(rig.has_value());
            if (!rig)
            {
                continue;
            }
            // Walking clips measured, bones found, eyes at a person's height.
            const Locomotion& steps = rig->locomotion;
            CHECK(steps.walk.speed > 0.8f && steps.walk.speed < 1.6f);
            CHECK(steps.jog.speed > steps.walk.speed && steps.crouchWalk.speed > 0.3f);
            const HumanoidBones& bones = rig->humanoid;
            CHECK(bones.valid);
            CHECK(bones.standingEyeHeight > 1.5f && bones.standingEyeHeight < 1.8f);
            CHECK(bones.crouchingEyeHeight < bones.standingEyeHeight - 0.4f);
            for (const ArmBones* arm : { &bones.left, &bones.right })
            {
                CHECK(arm->fingers.size() == 4 && arm->thumb.size() == 3);
                CHECK(Vector3Length(arm->hinge) > 0.9f); // Measured from the clips: the rest pose is a straight A-pose
            }
            CHECK(rig->ragdoll.valid);
            std::array<int, BodyPartCount> zones{};
            for (const HitZone& zone : rig->hitZones)
            {
                ++zones[static_cast<std::size_t>(zone.part)];
            }
            for (const int count : zones)
            {
                CHECK(count > 0);
            }

            // The arms reach a rifle-like hold from the straight rest pose: the
            // hand gets there and the elbow bends forwards, not backwards.
            Pose pose = rig->skeleton.rest;
            std::vector<Matrix> modelSpace;
            PoseEditor editor(rig->skeleton, pose, modelSpace);
            for (const ArmBones* arm : { &bones.left, &bones.right })
            {
                HandPlacement placement;
                placement.wrist = { -0.05f + 0.15f * arm->side, 1.35f, 0.35f };
                placement.fingers = { 0.0f, 0.0f, 1.0f };
                placement.palm = { -arm->side, 0.0f, 0.0f };
                placement.elbow = { arm->side, -1.0f, 0.0f };
                PlaceHand(editor, *arm, placement, rig->skeleton.rest);
                CHECK(Vector3Distance(editor.Position(arm->hand), placement.wrist) < 3e-3f);
                const Vector3 shoulder = editor.Position(arm->upperArm);
                const Vector3 elbow = editor.Position(arm->forearm);
                const Vector3 middle = Vector3Lerp(shoulder, placement.wrist, 0.5f);
                CHECK(elbow.y < middle.y); // Hanging below the line from shoulder to hand
            }
        }
    }
}

#include "combat/CombatLoader.h"
#include "player/PlayerBody.h"
#include "player/PlayerController.h"
#include "render/ViewModel.h"
#include "world/EntityFactory.h"

namespace game
{
    TEST_CASE(PlayerHandsStayOnTheRifleThroughEveryStride)
    {
        std::optional<CharacterRig> rig = LoadPrepared("player_body");
        LoadMessages messages;
        const auto combat = LoadCombatDefinitions(testdata::SampleRegion().dataRoot, "weapons.json", messages);
        CHECK(rig.has_value() && combat.has_value());
        if (!rig || !combat)
        {
            return;
        }
        CharacterRigLibrary rigs;
        rigs.Add(*rig);
        const HumanoidBones& bones = rigs.Find(ModelIdFromName("player_body"))->humanoid;
        const Skeleton& skeleton = rigs.Find(ModelIdFromName("player_body"))->skeleton;
        PlayerSettings settings;

        // Standing, walking, running and crouch-walking, at points all through the stride.
        for (const auto& [speed, crouch] : { std::pair{ 0.0f, 0.0f }, std::pair{ 2.6f, 0.0f }, std::pair{ 5.2f, 0.0f }, std::pair{ 1.4f, 1.0f } })
        {
            float worst = 0.0f;
            for (int i = 0; i < 12; ++i)
            {
                World world;
                const EntityID player = CreatePlayer(world, { 0.0f, 0.0f, 0.0f }, 0.0f);
                world.Players().Get(player)->crouchBlend = crouch;
                world.Players().Get(player)->previousCrouchBlend = crouch;
                CharacterBody body;
                body.character = ModelIdFromName("player_body");
                body.yaw = PI;
                body.previousYaw = body.yaw;
                body.scale = settings.standingEyeHeight / bones.standingEyeHeight;
                body.animator.speed = speed;
                body.animator.crouch = crouch;
                body.animator.phase = static_cast<float>(i) / 12.0f;
                world.Characters().Set(player, body);

                const Camera3D camera = PlayerCamera(world, player, settings, 1.0f);
                ViewModelInput input;
                input.camera = camera;
                const ViewModelPose held = ComputeViewModelPose(input);
                PlayerBodyView view;
                view.eye = camera.position;
                view.rifle = &held.rifle;
                view.bolt = &held.bolt;
                view.hands = &combat->rifle.hands;
                CharacterDraw draw;
                CHECK(PosePlayerBody(world, player, rigs, settings, view, draw));
                for (const auto& [arm, grip] : { std::pair{ &bones.right, &combat->rifle.hands.right }, std::pair{ &bones.left, &combat->rifle.hands.left } })
                {
                    const Matrix hand = MatrixMultiply(MatrixInvert(skeleton.inverseBind[static_cast<std::size_t>(arm->hand)]),
                                                       draw.bones[static_cast<std::size_t>(arm->hand)]);
                    const Vector3 wrist = Vector3Transform(Vector3Transform(Vector3Zero(), hand), draw.transform);
                    worst = std::max(worst, Vector3Distance(wrist, Vector3Transform(grip->wrist, held.rifle)));
                }
            }
            CHECK(worst < 0.003f); // Both hands on their grips, never short of them
        }
    }
}

#include "animation/CharacterAnimation.h"

namespace game
{
    TEST_CASE(ArmedCharactersWalkAndRunCarryingTheirRifles)
    {
        std::optional<CharacterRig> loaded = LoadPrepared("scavenger_a");
        LoadMessages messages;
        const auto combat = LoadCombatDefinitions(testdata::SampleRegion().dataRoot, "weapons.json", messages);
        CHECK(loaded.has_value() && combat.has_value());
        if (!loaded || !combat)
        {
            return;
        }
        // Its own clips for carrying a rifle, measured like the others.
        const Locomotion& armed = loaded->armed;
        CHECK(armed.idle >= 0 && armed.crouchIdle >= 0);
        CHECK(armed.walk.speed > 0.8f && armed.walk.speed < 2.0f);
        CHECK(armed.jog.speed > armed.walk.speed && armed.crouchWalk.speed > 0.3f);

        CharacterRigLibrary rigs;
        rigs.Add(*loaded);
        const CharacterRig& rig = *rigs.Find(ModelIdFromName("scavenger_a"));
        for (const float speed : { 0.0f, 1.2f, 4.5f })
        {
            World world;
            const EntityID person = world.CreateEntity();
            world.Transforms().Set(person, Transform{});
            CharacterBody body;
            body.character = ModelIdFromName("scavenger_a");
            body.moveSpeed = speed;
            world.Characters().Set(person, body);
            world.Firearms().Set(person, MakeFirearm(combat->rifle, 0));
            CollisionWorld collision;
            collision.Rebuild(world);
            for (int i = 0; i < 20; ++i)
            {
                world.Characters().Get(person)->moveSpeed = speed;
                UpdateCharacters(world, rigs, collision, Step);
            }
            CHECK(world.Characters().Get(person)->animator.armed);

            // Drawn with its rifle, both hands on the grips.
            std::vector<CharacterDraw> draws;
            CollectCharacterDraws(world, rigs, 0.0f, Step, draws);
            CHECK(draws.size() == 1 && draws[0].held.size() == 3);
            if (draws.size() != 1 || draws[0].held.empty())
            {
                continue;
            }
            const Matrix rifle = draws[0].held.front().transform;
            for (const auto& [arm, grip] : { std::pair{ &rig.humanoid.right, &combat->rifle.hands.right },
                                             std::pair{ &rig.humanoid.left, &combat->rifle.hands.left } })
            {
                const Matrix hand = MatrixMultiply(MatrixInvert(rig.skeleton.inverseBind[static_cast<std::size_t>(arm->hand)]),
                                                   draws[0].bones[static_cast<std::size_t>(arm->hand)]);
                const Vector3 wrist = Vector3Transform(Vector3Transform(Vector3Zero(), hand), draws[0].transform);
                CHECK(Vector3Distance(wrist, Vector3Transform(grip->wrist, rifle)) < 0.01f);
            }
        }
    }
}
