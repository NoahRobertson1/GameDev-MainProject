#include "TestFramework.h"
#include "SampleRegion.h"

#include "combat/Ballistics.h"
#include "combat/CombatLoader.h"
#include "combat/Firearms.h"
#include "combat/PracticeTargets.h"
#include "combat/SpentCases.h"
#include "world/CollisionWorld.h"
#include "world/EntityFactory.h"
#include "world/World.h"

#include <raymath.h>

#include <algorithm>
#include <cmath>
#include <string>

// Inside namespace game (not `using namespace game`) so Transform does not
// clash with raylib's global ::Transform.
namespace game
{
    namespace
    {
        constexpr float Step = 1.0f / 60.0f;

        bool Near(float a, float b, float tolerance = 1e-3f)
        {
            return std::fabs(a - b) <= tolerance;
        }

        // A shooter at the origin, eye 1.65 m up, looking along -Z.
        FirearmHolder Shooter()
        {
            FirearmHolder pose;
            pose.eye = { 0.0f, 1.65f, 0.0f };
            pose.look = { 0.0f, 0.0f, -1.0f };
            pose.right = { 1.0f, 0.0f, 0.0f };
            pose.feet = { 0.0f, 0.0f, 0.0f };
            return pose;
        }

        // A perfectly accurate rifle, so tests know where shots go.
        FirearmDefinition AccurateRifle()
        {
            FirearmDefinition rifle;
            rifle.hipSpread = 0.0f;
            rifle.aimSpread = 0.0f;
            rifle.moveSpread = 0.0f;
            rifle.swayAmplitude = 0.0f;
            return rifle;
        }

        EntityID AddShooter(World& world, int reserve, const FirearmDefinition& rifle = AccurateRifle())
        {
            const EntityID shooter = world.CreateEntity();
            world.Firearms().Set(shooter, MakeFirearm(rifle, reserve));
            return shooter;
        }

        // Runs the firearm (and any cases it throws out) with no command for `seconds`.
        void Wait(World& world, EntityID shooter, const WorldQuery& query, float seconds)
        {
            for (int i = 0; i < static_cast<int>(std::ceil(seconds / Step)); ++i)
            {
                UpdateFirearm(world, shooter, {}, Shooter(), Step);
                UpdateSpentCases(world, query, Step);
            }
        }

        FirearmStep Press(World& world, EntityID shooter, const WorldQuery& query, bool fire, bool reload = false)
        {
            FirearmCommand command;
            command.fire = fire;
            command.reload = reload;
            const FirearmStep step = UpdateFirearm(world, shooter, command, Shooter(), Step);
            UpdateSpentCases(world, query, Step);
            return step;
        }

        int CountCues(const World& world, std::string_view name)
        {
            const SoundId id = SoundIdFromName(name);
            return static_cast<int>(std::count_if(world.PendingSoundCues().begin(), world.PendingSoundCues().end(),
                                                  [&](const SoundCue& cue) { return cue.sound == id; }));
        }

        // A solid wall across the -Z axis, `distance` metres away.
        EntityID AddWall(World& world, float distance, SurfaceMaterial material)
        {
            const EntityID wall = world.CreateEntity();
            world.Transforms().Set(wall, Transform{ { 0.0f, 2.0f, -distance } });
            world.Colliders().Set(wall, Collider{ ColliderShape::Box, { 20.0f, 4.0f, 0.2f }, {}, material });
            return wall;
        }

        // Steps bullets until none are left (or a time limit). Returns the time taken.
        float RunBullets(World& world, const WorldQuery& query, float limit = 3.0f)
        {
            float time = 0.0f;
            while (!world.Projectiles().empty() && time < limit)
            {
                UpdateProjectiles(world, query, Step);
                time += Step;
            }
            return time;
        }
    }

    TEST_CASE(FirearmStartsLoadedAndFires)
    {
        World world;
        CollisionWorld collision;
        const EntityID shooter = AddShooter(world, 15);
        const Firearm& firearm = *world.Firearms().Get(shooter);
        CHECK(firearm.chambered);
        CHECK(firearm.magazine == 4);

        const FirearmStep step = Press(world, shooter, collision, true);
        CHECK(step.fired);
        CHECK(step.pitch > 0.0f); // The muzzle climbs
        CHECK(!firearm.chambered);
        CHECK(firearm.action == FirearmAction::Recovering);
        CHECK(world.Projectiles().size() == 1);
        CHECK(CountCues(world, "rifle_shot") == 1);
        CHECK(world.Noises().size() == 1 && world.Noises().front().kind == NoiseKind::Gunshot);
    }

    TEST_CASE(FirearmBoltCycleChambersTheNextRoundAndThrowsTheCase)
    {
        World world;
        CollisionWorld collision;
        const EntityID shooter = AddShooter(world, 15);
        Press(world, shooter, collision, true);
        world.TakeSoundCues();

        // Fire again straight away: nothing happens while the bolt is worked.
        Press(world, shooter, collision, true);
        CHECK(world.Projectiles().size() == 1);

        Wait(world, shooter, collision, 1.2f);
        const Firearm& firearm = *world.Firearms().Get(shooter);
        CHECK(firearm.action == FirearmAction::Ready);
        CHECK(firearm.chambered);
        CHECK(firearm.magazine == 3);
        CHECK(CountCues(world, "rifle_bolt_open") == 1);
        CHECK(CountCues(world, "rifle_bolt_close") == 1);
        CHECK(world.SpentCases().size() == 1);

        // The case flies out to the right and lands on the ground, heard there.
        Wait(world, shooter, collision, 3.0f);
        const SpentCase& spent = world.SpentCases().front();
        CHECK(spent.resting);
        CHECK(spent.position.x > 0.5f && spent.position.x < 3.0f);
        CHECK(Near(spent.position.y, SpentCaseRadius, 0.003f));
        CHECK(CountCues(world, "casing_dirt") >= 1);
        CHECK(world.PendingSoundCues().size() > 0);
    }

    TEST_CASE(SpentCaseBouncesMoreOnRockAndComesToRestLyingDown)
    {
        // Two cases dropped from the same height, onto soft grass and onto rock
        // (a slab whose top is 0.3 m above the ground).
        const auto drop = [](SurfaceMaterial material, int& bounces) {
            World world;
            CollisionWorld collision;
            const EntityID floor = world.CreateEntity();
            world.Transforms().Set(floor, Transform{ { 0.0f, -0.2f, 0.0f } });
            world.Colliders().Set(floor, Collider{ ColliderShape::Box, { 10.0f, 1.0f, 10.0f }, {}, material });
            collision.Rebuild(world);

            SpentCase spent;
            spent.position = { 0.0f, 1.2f, 0.0f };
            spent.velocity = { 1.0f, 0.0f, 0.0f };
            spent.spin = { 0.0f, 30.0f, 10.0f };
            // Standing on end as it falls.
            spent.rotation = QuaternionFromAxisAngle({ 1.0f, 0.0f, 0.0f }, 1.5708f);
            EjectCase(world, spent);
            float time = 0.0f;
            while (!world.SpentCases().front().resting && time < 12.0f)
            {
                UpdateSpentCases(world, collision, Step);
                time += Step;
            }
            const std::string name = "casing_" + std::string(ToString(material));
            bounces = CountCues(world, name);
            CHECK(world.PendingSoundCues().size() == static_cast<std::size_t>(bounces)); // Only that surface is heard
            CHECK(world.PendingSoundCues().front().volume > 0.9f); // The first landing is the loudest
            return world.SpentCases().front();
        };

        int softBounces = 0;
        int hardBounces = 0;
        const SpentCase onGrass = drop(SurfaceMaterial::Grass, softBounces);
        const SpentCase onRock = drop(SurfaceMaterial::Rock, hardBounces);
        CHECK(softBounces >= 1);
        CHECK(hardBounces > softBounces);
        CHECK(onRock.position.x > onGrass.position.x); // Slides and rolls further on rock

        for (const SpentCase& spent : { onGrass, onRock })
        {
            CHECK(spent.resting);
            CHECK(spent.age < 10.0f); // Stopped by itself
            CHECK(spent.position.y > 0.3f && spent.position.y < 0.3f + SpentCaseRadius + 0.001f); // Lying on the slab (a little sunk into grass)
            const Vector3 axis = Vector3RotateByQuaternion({ 0.0f, 0.0f, -1.0f }, spent.rotation);
            CHECK(std::fabs(axis.y) < 0.01f); // On its side
        }
    }

    TEST_CASE(SpentCasesAreKeptUpToALimit)
    {
        World world;
        for (std::size_t i = 0; i < MaxSpentCases + 5; ++i)
        {
            SpentCase spent;
            spent.position = { static_cast<float>(i), 0.0f, 0.0f };
            spent.resting = i != 0; // The very first is still moving
            EjectCase(world, spent);
        }
        CHECK(world.SpentCases().size() == MaxSpentCases);
        // The oldest lying still went first; the one still moving stayed.
        CHECK(Near(world.SpentCases()[0].position.x, 0.0f));
        CHECK(Near(world.SpentCases()[1].position.x, 6.0f));
    }

    TEST_CASE(FirearmClicksWhenEmpty)
    {
        World world;
        CollisionWorld collision;
        const EntityID shooter = AddShooter(world, 0);
        Firearm& firearm = *world.Firearms().Get(shooter);
        firearm.magazine = 0;
        firearm.chambered = false;

        const FirearmStep step = Press(world, shooter, collision, true);
        CHECK(!step.fired);
        CHECK(world.Projectiles().empty());
        CHECK(CountCues(world, "rifle_dry_fire") == 1);

        // Nothing to load either.
        Press(world, shooter, collision, false, true);
        CHECK(firearm.action == FirearmAction::Ready);
    }

    TEST_CASE(FirearmReloadsOneRoundAtATime)
    {
        World world;
        CollisionWorld collision;
        const EntityID shooter = AddShooter(world, 7);
        Firearm& firearm = *world.Firearms().Get(shooter);
        firearm.magazine = 0;
        firearm.chambered = false;

        Press(world, shooter, collision, false, true);
        CHECK(firearm.reloading);
        CHECK(firearm.action == FirearmAction::OpeningBolt);

        // Bolt open, then one round per loadRoundTime.
        Wait(world, shooter, collision, firearm.definition.boltOpenTime + firearm.definition.loadRoundTime * 1.5f);
        CHECK(firearm.action == FirearmAction::Loading);
        CHECK(firearm.magazine == 1);
        CHECK(firearm.reserve == 6);

        Wait(world, shooter, collision, 5.0f);
        CHECK(firearm.action == FirearmAction::Ready);
        CHECK(firearm.chambered);
        CHECK(firearm.magazine == 4); // Five loaded, one of them chambered
        CHECK(firearm.reserve == 2);
        CHECK(CountCues(world, "rifle_load_round") == 5);
    }

    TEST_CASE(FirearmFiringWhileLoadingStopsAfterTheCurrentRound)
    {
        World world;
        CollisionWorld collision;
        const EntityID shooter = AddShooter(world, 10);
        Firearm& firearm = *world.Firearms().Get(shooter);
        firearm.magazine = 0;
        firearm.chambered = false;

        Press(world, shooter, collision, false, true);
        Wait(world, shooter, collision, firearm.definition.boltOpenTime + firearm.definition.loadRoundTime * 0.5f);
        CHECK(firearm.action == FirearmAction::Loading);
        Press(world, shooter, collision, true); // Stop loading: no shot while the bolt is open
        CHECK(world.Projectiles().empty());

        Wait(world, shooter, collision, 2.0f);
        CHECK(firearm.action == FirearmAction::Ready);
        CHECK(firearm.chambered);
        CHECK(firearm.magazine == 0); // The one round loaded went into the chamber
        CHECK(firearm.reserve == 9);
    }

    TEST_CASE(FirearmDoesNotReloadWhenFull)
    {
        World world;
        CollisionWorld collision;
        const EntityID shooter = AddShooter(world, 10);
        Firearm& firearm = *world.Firearms().Get(shooter);
        firearm.magazine = firearm.definition.magazineCapacity;
        Press(world, shooter, collision, false, true);
        CHECK(firearm.action == FirearmAction::Ready);
        CHECK(!firearm.reloading);
    }

    TEST_CASE(FirearmRecoilIsMostlyPulledBackDown)
    {
        World world;
        CollisionWorld collision;
        const EntityID shooter = AddShooter(world, 10);
        float pitch = Press(world, shooter, collision, true).pitch;
        for (int i = 0; i < 120; ++i)
        {
            pitch += UpdateFirearm(world, shooter, {}, Shooter(), Step).pitch;
        }
        const FirearmDefinition& rifle = world.Firearms().Get(shooter)->definition;
        CHECK(Near(pitch, rifle.recoilPitch * (1.0f - rifle.recoilRecovery), 0.002f));
    }

    TEST_CASE(FirearmAimingNarrowsTheSpread)
    {
        Firearm firearm = MakeFirearm(FirearmDefinition{}, 0);
        const float hip = CurrentSpread(firearm, 0.0f);
        firearm.aimBlend = 1.0f;
        const float aimed = CurrentSpread(firearm, 0.0f);
        CHECK(aimed < hip * 0.1f);
        CHECK(CurrentSpread(firearm, 1.0f) > aimed); // Moving makes it worse
    }

    TEST_CASE(FirearmShotsLandInsideTheSpreadCone)
    {
        World world;
        CollisionWorld collision;
        FirearmDefinition rifle;
        rifle.hipSpread = 0.03f;
        const EntityID shooter = AddShooter(world, 50, rifle);
        AddWall(world, 50.0f, SurfaceMaterial::Wood);
        collision.Rebuild(world);

        float widest = 0.0f;
        for (int shot = 0; shot < 10; ++shot)
        {
            Firearm& firearm = *world.Firearms().Get(shooter);
            firearm.chambered = true; // Topped up: this is about where shots go
            firearm.magazine = firearm.definition.magazineCapacity;
            Press(world, shooter, collision, true);
            RunBullets(world, collision);
            Wait(world, shooter, collision, 1.2f);
        }
        for (const ImpactEvent& impact : world.PendingImpacts())
        {
            widest = std::max(widest, std::atan2(std::fabs(impact.point.x), 50.0f));
        }
        CHECK(world.PendingImpacts().size() == 10);
        CHECK(widest <= rifle.hipSpread * 1.05f);
        CHECK(widest > 0.0f);
    }

    TEST_CASE(BulletsTakeTimeToArriveAndDrop)
    {
        World world;
        CollisionWorld collision;
        const EntityID wall = AddWall(world, 300.0f, SurfaceMaterial::Wood);
        collision.Rebuild(world);

        FirearmDefinition rifle;
        FireProjectile(world, InvalidEntity, { 0.0f, 1.65f, 0.0f }, { 0.0f, 0.0f, -1.0f }, rifle);
        const float time = RunBullets(world, collision);

        // ~0.45 s to cover 300 m (slowing down on the way), and a drop of
        // around a metre, as for a real full-power rifle round.
        CHECK(time > 300.0f / rifle.muzzleVelocity);
        CHECK(time < 0.6f);
        CHECK(world.PendingImpacts().size() == 1);
        const ImpactEvent& impact = world.PendingImpacts().front();
        CHECK(impact.entity == wall);
        CHECK(impact.material == SurfaceMaterial::Wood);
        const float drop = 1.65f - impact.point.y;
        CHECK(drop > 0.7f && drop < 1.6f);
        CHECK(CountCues(world, "impact_wood") == 1);
        CHECK(world.Noises().back().kind == NoiseKind::BulletImpact);
    }

    TEST_CASE(BulletsHitTheGroundWithItsMaterial)
    {
        World world;
        CollisionWorld collision;
        collision.SetGroundMaterial([](float x, float) { return x < 0.0f ? SurfaceMaterial::Grass : SurfaceMaterial::Rock; });
        FireProjectile(world, InvalidEntity, { -5.0f, 1.0f, 0.0f }, { 0.0f, -1.0f, -1.0f }, FirearmDefinition{});
        FireProjectile(world, InvalidEntity, { 5.0f, 1.0f, 0.0f }, { 0.0f, -1.0f, -1.0f }, FirearmDefinition{});
        RunBullets(world, collision);
        CHECK(world.PendingImpacts().size() == 2);
        CHECK(CountCues(world, "impact_grass") == 1);
        CHECK(CountCues(world, "impact_rock") == 1);
    }

    TEST_CASE(BulletsPassThroughTheEdgeOfTheMap)
    {
        World world;
        CollisionWorld collision;
        const EntityID edge = AddWall(world, 10.0f, SurfaceMaterial::Wood);
        world.Colliders().Get(edge)->playerOnly = true;
        AddWall(world, 20.0f, SurfaceMaterial::Metal);
        collision.Rebuild(world);

        FireProjectile(world, InvalidEntity, { 0.0f, 1.65f, 0.0f }, { 0.0f, 0.0f, -1.0f }, FirearmDefinition{});
        RunBullets(world, collision);
        CHECK(world.PendingImpacts().size() == 1);
        CHECK(world.PendingImpacts().front().material == SurfaceMaterial::Metal);
    }

    TEST_CASE(BulletDamageGoesThroughHitboxes)
    {
        World world;
        const EntityID body = world.CreateEntity();
        world.Healths().Set(body, Health{ 100.0f, 100.0f });
        const EntityID head = world.CreateEntity();
        world.Hitboxes().Set(head, Hitbox{ body, 2.5f });

        CHECK(!ApplyBulletDamage(world, body, 30.0f, { 0.0f, 0.0f, -1.0f }));
        CHECK(Near(world.Healths().Get(body)->current, 70.0f));
        CHECK(ApplyBulletDamage(world, head, 30.0f, { 1.0f, 0.0f, 0.0f })); // 75 damage: defeated
        const Health& health = *world.Healths().Get(body);
        CHECK(health.dead);
        CHECK(Near(health.current, 0.0f));
        CHECK(Near(health.lastHitDirection.x, 1.0f));
        CHECK(!ApplyBulletDamage(world, body, 30.0f, { 0.0f, 0.0f, -1.0f })); // Already down
        CHECK(!ApplyBulletDamage(world, world.CreateEntity(), 30.0f, { 0.0f, 0.0f, -1.0f })); // Cannot be hurt
    }

    TEST_CASE(PracticeTargetIsDefeatedByTwoBodyHitsOrOneHeadHit)
    {
        for (const bool headShot : { false, true })
        {
            World world;
            CollisionWorld collision;
            PracticeTargetDefinition definition;
            const EntityID target = CreatePracticeTarget(world, { 0.0f, 0.0f, -20.0f }, 0.0f, definition);
            collision.Rebuild(world);

            const float aimHeight = headShot ? 1.66f : 1.25f;
            for (int shot = 0; shot < 2; ++shot)
            {
                FireProjectile(world, InvalidEntity, { 0.0f, aimHeight, 0.0f }, { 0.0f, 0.0f, -1.0f }, FirearmDefinition{});
                RunBullets(world, collision);
                if (headShot)
                {
                    break;
                }
            }
            CHECK(world.Healths().Get(target)->dead);
            CHECK(world.PendingImpacts().back().material == SurfaceMaterial::Flesh);
            CHECK(CountCues(world, "impact_flesh") >= 1);
        }
    }

    TEST_CASE(PracticeTargetFallsAwayFromTheShotThenStandsBackUp)
    {
        World world;
        CollisionWorld collision;
        PracticeTargetDefinition definition;
        definition.resetTime = 2.0f;
        const EntityID target = CreatePracticeTarget(world, { 0.0f, 0.0f, -20.0f }, 0.0f, definition);
        collision.Rebuild(world);

        // Shot from in front (+Z side, bullet going -Z): it should fall backwards, towards -Z.
        ApplyBulletDamage(world, target, 200.0f, { 0.0f, 0.0f, -1.0f });
        for (int i = 0; i < 90; ++i)
        {
            UpdatePracticeTargets(world, Step);
            collision.UpdateMovable(world);
        }
        const PracticeTarget& state = *world.PracticeTargets().Get(target);
        CHECK(Near(std::fabs(state.fallAngle), PracticeTargetLyingAngle));
        CHECK(state.timesDefeated == 1);
        CHECK(CountCues(world, "target_fall") == 1);
        const Transform& head = *world.Transforms().Get(state.parts[2].entity);
        CHECK(head.position.y < 0.5f);   // Lying down...
        CHECK(head.position.z < -21.0f); // ...away from the shooter

        // Lying down it no longer stops bullets: they carry on until they reach the ground.
        FireProjectile(world, InvalidEntity, { 0.0f, 1.25f, 0.0f }, { 0.0f, 0.0f, -1.0f }, FirearmDefinition{});
        RunBullets(world, collision);
        for (const ImpactEvent& impact : world.TakeImpacts())
        {
            CHECK(impact.entity == InvalidEntity);
        }

        // After resetTime it stands back up, whole again and solid.
        for (int i = 0; i < 400; ++i)
        {
            UpdatePracticeTargets(world, Step);
        }
        collision.UpdateMovable(world);
        CHECK(Near(state.fallAngle, 0.0f));
        CHECK(!world.Healths().Get(target)->dead);
        CHECK(Near(world.Healths().Get(target)->current, definition.health));
        FireProjectile(world, InvalidEntity, { 0.0f, 1.25f, 0.0f }, { 0.0f, 0.0f, -1.0f }, FirearmDefinition{});
        RunBullets(world, collision);
        CHECK(world.PendingImpacts().size() == 1);
        CHECK(world.PendingImpacts().back().material == SurfaceMaterial::Flesh);
    }

    TEST_CASE(CombatLoaderReadsTheGameData)
    {
        const testdata::LoadedRegion& data = testdata::SampleRegion();
        CHECK(data.loaded);
        LoadMessages messages;
        const auto combat = LoadCombatDefinitions(data.dataRoot, "weapons.json", messages);
        CHECK(combat.has_value());
        CHECK(messages.warnings.empty());
        if (combat)
        {
            CHECK(combat->rifle.magazineCapacity == 5);
            CHECK(combat->rifle.viewModel == "k98k");
            CHECK(Near(combat->rifle.hipSpread, 2.0f * 3.14159265f / 180.0f, 1e-4f)); // Degrees in the file
            CHECK(combat->rifle.item == "k98k");
            // Two body hits defeat a practice target, one does not.
            CHECK(combat->rifle.damage < combat->target.health);
            CHECK(combat->rifle.damage * 2.0f >= combat->target.health);
            CHECK(combat->rifle.damage * combat->target.headDamageScale >= combat->target.health);
        }
    }

    TEST_CASE(CombatLoaderRejectsBadValues)
    {
        LoadMessages messages;
        CHECK(!ParseCombatDefinitions(R"({ "rifle": { "name": "x", "magazineCapacity": 0 } })", "weapons.json", messages));
        CHECK(messages.error.find("magazineCapacity") != std::string::npos);

        LoadMessages missing;
        CHECK(!ParseCombatDefinitions(R"({ "practiceTarget": {} })", "weapons.json", missing));
        CHECK(missing.error.find("rifle") != std::string::npos);

        LoadMessages typo;
        CHECK(ParseCombatDefinitions(R"({ "rifle": { "name": "x", "damge": 5 } })", "weapons.json", typo));
        CHECK(typo.warnings.size() == 1);
    }
}
