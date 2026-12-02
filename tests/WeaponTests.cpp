#include "TestFramework.h"
#include "SampleRegion.h"

#include "combat/Ballistics.h"
#include "combat/CombatLoader.h"
#include "combat/Firearms.h"
#include "items/Inventory.h"
#include "items/ItemLoader.h"
#include "items/Items.h"
#include "render/ViewModel.h"
#include "ui/HandEditor.h"
#include "world/CollisionWorld.h"
#include "world/EntityFactory.h"
#include "world/World.h"

#include <raymath.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>

// The pistol, the knife, what can be fitted to a weapon, and carrying more
// than one. (The rifle's own tests are in CombatTests.)
namespace game
{
    namespace
    {
        constexpr float Step = 1.0f / 60.0f;

        bool Near(float a, float b, float tolerance = 1e-3f)
        {
            return std::fabs(a - b) <= tolerance;
        }

        // The game's own weapons.json and items.json, linked.
        struct Data
        {
            CombatDefinitions combat;
            ItemDefinitions items;
        };

        const Data& GameData()
        {
            static const Data data = [] {
                Data loaded;
                LoadMessages messages;
                if (const auto combat = LoadCombatDefinitions(testdata::SampleRegion().dataRoot, "weapons.json", messages))
                {
                    loaded.combat = *combat;
                }
                if (const auto items = LoadItemDefinitions(testdata::SampleRegion().dataRoot, "items.json", messages))
                {
                    loaded.items = *items;
                }
                LinkCombat(loaded.items, loaded.combat);
                return loaded;
            }();
            return data;
        }

        FirearmHolder Shooter()
        {
            FirearmHolder pose;
            pose.eye = { 0.0f, 1.65f, 0.0f };
            pose.look = { 0.0f, 0.0f, -1.0f };
            pose.right = { 1.0f, 0.0f, 0.0f };
            return pose;
        }

        FirearmStep Press(World& world, EntityID holder, bool fire, bool reload = false, bool aim = false)
        {
            FirearmCommand command;
            command.fire = fire;
            command.reload = reload;
            command.aim = aim;
            return UpdateFirearm(world, holder, command, Shooter(), Step);
        }

        void Wait(World& world, EntityID holder, float seconds)
        {
            for (int i = 0; i < static_cast<int>(std::ceil(seconds / Step)); ++i)
            {
                Press(world, holder, false);
            }
        }

        int CountCues(const World& world, std::string_view name)
        {
            const SoundId id = SoundIdFromName(name);
            return static_cast<int>(std::count_if(world.PendingSoundCues().begin(), world.PendingSoundCues().end(),
                                                  [&](const SoundCue& cue) { return cue.sound == id; }));
        }

        ItemID Id(std::string_view key)
        {
            return ItemIdFromName(key);
        }
    }

    TEST_CASE(WeaponsFileHasThePistolTheKnifeAndTheAttachments)
    {
        const Data& data = GameData();
        const FirearmDefinition& pistol = data.combat.pistol;
        CHECK(pistol.kind == FirearmKind::SemiAuto && pistol.item == "pm" && pistol.sounds == "pistol" && pistol.magazineCapacity == 8);
        CHECK(pistol.muzzleVelocity < data.combat.rifle.muzzleVelocity && pistol.damage < data.combat.rifle.damage);
        CHECK(data.combat.knife.kind == FirearmKind::Melee && !data.combat.knife.twoHanded && data.combat.knife.reach > 0.5f);
        // Anything on anything, but nothing on the knife, and no scope on the pistol.
        const Attachments all = AttachmentBit(AttachmentKind::RedDot) | AttachmentBit(AttachmentKind::Scope) |
                                AttachmentBit(AttachmentKind::Suppressor);
        CHECK(data.combat.rifle.allowedAttachments == all);
        CHECK(pistol.allowedAttachments == (AttachmentBit(AttachmentKind::RedDot) | AttachmentBit(AttachmentKind::Suppressor)));
        CHECK(data.combat.knife.allowedAttachments == 0);
        CHECK(data.combat.Attachment(AttachmentKind::Scope).zoom == 4.0f && data.combat.Attachment(AttachmentKind::RedDot).zoom == 1.0f);
        CHECK(data.combat.Attachment(AttachmentKind::Suppressor).noiseScale < 0.5f);
        // Each is something that can be carried.
        for (const char* key : { "pm", "knife", "ammo_9x18", "red_dot", "scope_4x", "suppressor" })
        {
            CHECK(data.items.Find(Id(key)) != nullptr);
        }
        CHECK(data.items.Find(Id("pm"))->firearm && data.items.Find(Id("knife"))->firearm);
        CHECK(data.items.Find(Id("scope_4x"))->attachment == AttachmentKind::Scope);

        LoadMessages messages;
        CHECK(!ParseCombatDefinitions(R"({ "rifle": { "name": "r", "kind": "lever" } })", "weapons.json", messages));
        LoadMessages knife;
        CHECK(!ParseCombatDefinitions(R"({ "rifle": { "name": "r" }, "knife": { "name": "k", "kind": "melee", "attachments": ["red_dot"],
                                         "hands": { "right": { "wrist": [0,0,0], "fingers": [0,0,-1], "palm": [1,0,0] } } } })",
                                      "weapons.json", knife));
    }

    TEST_CASE(ThePistolFiresEachPullAndChangesItsMagazine)
    {
        const Data& data = GameData();
        World world;
        CollisionWorld collision;
        const EntityID holder = world.CreateEntity();
        world.Firearms().Set(holder, MakeFirearm(data.combat.pistol, 20));
        Firearm& pistol = *world.Firearms().Get(holder);
        CHECK(pistol.magazine == 8 && pistol.chambered && LoadedRounds(pistol) == 9);

        // A shot: the case is thrown out at once and the next round chambered; no bolt to work.
        const FirearmStep shot = Press(world, holder, true);
        CHECK(shot.fired && shot.pitch > 0.0f && world.Projectiles().size() == 1 && world.SpentCases().size() == 1);
        CHECK(pistol.chambered && pistol.magazine == 7 && !pistol.caseInChamber && pistol.action == FirearmAction::Recovering);
        CHECK(CountCues(world, "pistol_shot") == 1 && CountCues(world, "rifle_shot") == 0);
        Wait(world, holder, data.combat.pistol.fireRecovery + 0.05f);
        CHECK(pistol.action == FirearmAction::Ready);
        CHECK(Press(world, holder, true).fired); // And again, straight away

        // Emptied: the last shot leaves nothing chambered, and then it only clicks.
        for (int i = 0; i < 20 && pistol.chambered; ++i)
        {
            Wait(world, holder, data.combat.pistol.fireRecovery + 0.05f);
            Press(world, holder, true);
        }
        Wait(world, holder, 0.5f);
        CHECK(pistol.magazine == 0 && !pistol.chambered && pistol.shotsFired == 9);
        CHECK(!Press(world, holder, true).fired && CountCues(world, "pistol_dry_fire") == 1);

        // A new magazine: out, in (eight of the twenty carried), and the slide racked.
        Press(world, holder, false, true);
        CHECK(pistol.action == FirearmAction::MagazineOut && CountCues(world, "pistol_magazine_out") == 1);
        Wait(world, holder, data.combat.pistol.magazineOutTime + 0.02f);
        CHECK(pistol.action == FirearmAction::MagazineIn && pistol.magazine == 0);
        Wait(world, holder, data.combat.pistol.magazineInTime);
        CHECK(pistol.action == FirearmAction::Racking && pistol.magazine == 8 && pistol.reserve == 12);
        Wait(world, holder, data.combat.pistol.rackTime + 0.02f);
        CHECK(pistol.action == FirearmAction::Ready && pistol.chambered && pistol.magazine == 7);

        // Topped up with a round still chambered: no racking.
        Press(world, holder, false, true);
        Wait(world, holder, data.combat.pistol.magazineOutTime + data.combat.pistol.magazineInTime + 0.05f);
        CHECK(pistol.action == FirearmAction::Ready && pistol.magazine == 8 && pistol.reserve == 11 && pistol.chambered);
        CHECK(CountCues(world, "pistol_slide") == 1);
    }

    TEST_CASE(TheKnifeWoundsWhoeverIsWithinReachAndNobodyBeyond)
    {
        const Data& data = GameData();
        const FirearmDefinition& knife = data.combat.knife;
        World world;
        CollisionWorld collision;
        const EntityID holder = world.CreateEntity();
        world.Firearms().Set(holder, MakeFirearm(knife, 0));
        Firearm& held = *world.Firearms().Get(holder);
        CHECK(LoadedRounds(held) == 0);

        // Someone standing `distance` in front: a hit there wounds them (the first within reach).
        std::optional<float> standing;
        int wounded = 0;
        const CharacterRaycast people = [&](Vector3 origin, Vector3 direction, float maxDistance, EntityID) -> std::optional<CharacterHit> {
            if (!standing || *standing > maxDistance + 1e-4f)
            {
                return std::nullopt;
            }
            ++wounded;
            CharacterHit hit;
            hit.entity = InvalidEntity;
            hit.part = BodyPart::Thorax;
            hit.point = Vector3Add(origin, Vector3Scale(direction, *standing));
            hit.distance = *standing;
            return hit;
        };
        const auto strike = [&] {
            Press(world, holder, true);
            CHECK(held.action == FirearmAction::Striking);
            bool thrust = false;
            for (int i = 0; i < 90 && held.action != FirearmAction::Ready; ++i)
            {
                Press(world, holder, false);
                thrust = thrust || !world.Projectiles().empty();
                if (!world.Projectiles().empty())
                {
                    CHECK(world.Projectiles().front().blade && ActionProgress(held) >= knife.strikeAt - 0.05f);
                }
                UpdateProjectiles(world, collision, Step, people);
            }
            CHECK(thrust && held.action == FirearmAction::Ready && world.Projectiles().empty());
        };

        standing = knife.reach - 0.3f;
        strike();
        CHECK(wounded == 1);
        CHECK(CountCues(world, "knife_swing") == 1 && CountCues(world, "knife_hit_flesh") == 1);
        standing = knife.reach + 0.3f;
        strike();
        CHECK(wounded == 1); // Out of reach
        // No shot was heard, no case thrown out, nothing aimed.
        CHECK(world.Noises().empty() && world.SpentCases().empty());
        Press(world, holder, false, false, true);
        CHECK(held.aimBlend == 0.0f);
    }

    TEST_CASE(AttachmentsFitWhereThereIsAPlaceAndChangeTheWeapon)
    {
        const Data& data = GameData();
        World world;
        const EntityID holder = world.CreateEntity();
        world.Firearms().Set(holder, MakeFirearm(data.combat.rifle, 5));
        Firearm& rifle = *world.Firearms().Get(holder);
        CHECK(CanFit(rifle, AttachmentKind::Scope) && CanFit(rifle, AttachmentKind::RedDot) && CanFit(rifle, AttachmentKind::Suppressor));
        const float plain = AimFieldOfView(rifle, 65.0f);
        CHECK(Near(plain, data.combat.rifle.aimFieldOfView));

        FitAttachments(rifle, AttachmentBit(AttachmentKind::Scope) | AttachmentBit(AttachmentKind::Suppressor), data.combat.attachments);
        CHECK(IsFitted(rifle, AttachmentKind::Scope) && rifle.suppressed && rifle.zoom == 4.0f);
        CHECK(!CanFit(rifle, AttachmentKind::RedDot) && !CanFit(rifle, AttachmentKind::Scope)); // One sight, and it is on
        // Four times nearer: a quarter of the picture's height.
        const float scoped = AimFieldOfView(rifle, 65.0f);
        CHECK(Near(std::tan(scoped * DEG2RAD * 0.5f) * 4.0f, std::tan(65.0f * DEG2RAD * 0.5f), 1e-3f));

        // Suppressed: its own sound, heard from far less far, and a little less kick.
        const FirearmStep shot = Press(world, holder, true);
        CHECK(shot.fired && CountCues(world, "rifle_shot_suppressed") == 1 && CountCues(world, "rifle_shot") == 0);
        CHECK(world.Noises().size() == 1 && world.Noises().front().radius < data.combat.rifle.shotNoiseRadius * 0.5f);
        CHECK(shot.pitch < data.combat.rifle.recoilPitch);
        CHECK(Vector3Length(world.Projectiles().front().velocity) < data.combat.rifle.muzzleVelocity);

        // Taken off again: as it was.
        FitAttachments(rifle, 0, data.combat.attachments);
        CHECK(!rifle.suppressed && rifle.zoom == 1.0f && rifle.noiseScale == 1.0f && Near(AimFieldOfView(rifle, 65.0f), plain));

        // The pistol takes no scope; the knife nothing.
        Firearm pistol = MakeFirearm(data.combat.pistol, 0);
        FitAttachments(pistol, 0xFF, data.combat.attachments);
        CHECK(!IsFitted(pistol, AttachmentKind::Scope) && IsFitted(pistol, AttachmentKind::RedDot) && pistol.suppressed);
        Firearm knife = MakeFirearm(data.combat.knife, 0);
        FitAttachments(knife, 0xFF, data.combat.attachments);
        CHECK(knife.fitted == 0 && !CanFit(knife, AttachmentKind::Suppressor));
    }

    TEST_CASE(WeaponsGoIntoThePackAndComeBackAsTheyWere)
    {
        const Data& data = GameData();
        const ItemDefinitions& items = data.items;
        World world;
        const EntityID player = CreatePlayer(world, { 0.0f, 0.0f, 0.0f }, 0.0f);
        world.Inventories().Set(player, MakeStartingInventory(items));
        Inventory& inventory = *world.Inventories().Get(player);
        world.Firearms().Set(player, MakeFirearm(*items.Find(inventory.weapon)->firearm, 0));
        CHECK(inventory.weapon == Id("k98k") && CountItem(inventory, Id("knife")) == 1);
        const int knifeSlot = FindWeaponSlot(inventory, items, FirearmKind::Melee);
        CHECK(knifeSlot >= 0 && FindWeaponSlot(inventory, items, FirearmKind::SemiAuto) == -1);

        // A scope and a suppressor from the pack onto the rifle; a second sight will not go on.
        for (const char* key : { "scope_4x", "suppressor", "red_dot" })
        {
            CHECK(AddToInventory(inventory, items, { Id(key), 1 }) == 0);
        }
        const auto slotOf = [&](std::string_view key) {
            for (std::size_t i = 0; i < inventory.slots.size(); ++i)
            {
                if (inventory.slots[i].item == Id(key))
                {
                    return static_cast<int>(i);
                }
            }
            return -1;
        };
        CHECK(TakeToWeapon(world, player, slotOf("scope_4x"), items).empty());
        CHECK(TakeToWeapon(world, player, slotOf("suppressor"), items).empty());
        CHECK(!TakeToWeapon(world, player, slotOf("red_dot"), items).empty());
        CHECK(slotOf("scope_4x") == -1 && slotOf("suppressor") == -1 && slotOf("red_dot") >= 0);
        Firearm* held = world.Firearms().Get(player);
        CHECK(held->zoom == 4.0f && held->suppressed);
        held->magazine = 2; // Three rounds in it

        // The knife into the hands: the rifle takes its slot, as it is.
        CHECK(TakeToWeapon(world, player, knifeSlot, items).empty());
        held = world.Firearms().Get(player);
        CHECK(inventory.weapon == Id("knife") && held->definition.kind == FirearmKind::Melee && held->fitted == 0 && held->lowered == 1.0f);
        const ItemStack& stowed = inventory.slots[static_cast<std::size_t>(knifeSlot)];
        CHECK(stowed.item == Id("k98k") && stowed.loaded == 3 && stowed.fitted != 0);
        CHECK(!TakeToWeapon(world, player, slotOf("red_dot"), items).empty()); // Nothing goes on a knife

        // Laid on the ground and picked up again (hands full, room in the pack): still as it was.
        const ItemStack dropped = DropFromInventory(world, player, knifeSlot, { 1.0f, 0.0f, 0.0f }, 0.0f);
        CHECK(dropped.item == Id("k98k"));
        EntityID lying = InvalidEntity;
        world.ItemPickups().ForEach([&](EntityID entity, const ItemPickup&) { lying = entity; });
        CHECK(lying != InvalidEntity && world.ItemPickups().Get(lying)->loadedRounds == 3);
        PickUp(world, player, lying, items);
        const int rifleSlot = FindWeaponSlot(inventory, items, FirearmKind::BoltAction);
        CHECK(rifleSlot >= 0 && inventory.weapon == Id("knife"));

        // And back into the hands, the knife into the pack.
        CHECK(TakeToWeapon(world, player, rifleSlot, items).empty());
        held = world.Firearms().Get(player);
        CHECK(inventory.weapon == Id("k98k") && held->chambered && held->magazine == 2 && held->zoom == 4.0f && held->suppressed);
        CHECK(inventory.slots[static_cast<std::size_t>(rifleSlot)].item == Id("knife"));

        // The scope off again into the pack, and the red dot on in its place.
        held->lowered = 0.0f;
        CHECK(TakeOffWeapon(world, player, AttachmentKind::Scope, items).empty());
        CHECK(slotOf("scope_4x") >= 0 && held->zoom == 1.0f && held->suppressed);
        CHECK(!TakeOffWeapon(world, player, AttachmentKind::Scope, items).empty());
        CHECK(TakeToWeapon(world, player, slotOf("red_dot"), items).empty() && IsFitted(*held, AttachmentKind::RedDot));

        // Put away with nothing to take its place: empty hands.
        CHECK(PutAwayWeapon(world, player, -1, items).empty());
        CHECK(inventory.weapon == InvalidItem && !world.Firearms().Has(player));
        CHECK(!PutAwayWeapon(world, player, -1, items).empty());
    }

    TEST_CASE(HandEditorExportsAWeaponsGripsAsTheDataFileWritesThem)
    {
        const Data& data = GameData();
        const std::string knife = HandPoseJson(data.combat.knife);
        const auto has = [](const std::string& text, const char* what) { return text.find(what) != std::string::npos; };
        // The knife: its item, where it is held, the right hand and the free one (no left: it holds nothing).
        CHECK(has(knife, "\"item\": \"knife\"") && has(knife, "\"hipOffset\""));
        CHECK(has(knife, "\"right\"") && has(knife, "\"free\"") && !has(knife, "\"left\""));
        CHECK(has(knife, "\"thumbAim\"") && has(knife, "\"thumbTip\""));
        // The rifle: both hands on it, and angles written in degrees as they are read.
        const std::string rifle = HandPoseJson(data.combat.rifle);
        CHECK(has(rifle, "\"left\"") && !has(rifle, "\"free\""));
        CHECK(has(rifle, "\"curl\": [ 35.0, 86.0, 39.0 ]"));
    }

    TEST_CASE(ViewModelPlacesThePistolsPartsAndWhatIsFitted)
    {
        const Data& data = GameData();
        ViewModelInput input;
        input.camera.position = { 0.0f, 1.65f, 0.0f };
        input.camera.target = { 0.0f, 1.65f, -10.0f };
        input.camera.up = { 0.0f, 1.0f, 0.0f };
        input.weapon = &data.combat.pistol;
        input.aim = 1.0f;
        const auto inWeapon = [](const ViewModelPose& pose, const Matrix& part, Vector3 point) {
            return Vector3Transform(Vector3Transform(point, part), MatrixInvert(pose.rifle));
        };

        // On its own sights the rear sight is on the view's centre line; slide and magazine sit home.
        ViewModelPose pose = ComputeViewModelPose(input);
        CHECK(pose.parts.size() == 2 && pose.model == ModelIdFromName("pm") && pose.parts[0].model == ModelIdFromName("pm_slide"));
        const Vector3 rear = Vector3Transform({ 0.0f, 0.0f, 0.0f }, pose.rifle);
        CHECK(Near(rear.x, 0.0f) && Near(rear.y, 1.65f) && Near(rear.z, data.combat.pistol.aimOffset.z));
        CHECK(Vector3Length(inWeapon(pose, pose.parts[0].transform, { 0.0f, 0.0f, 0.0f })) < 1e-4f);

        // Just fired: the slide is back; the magazine out part-way through a change; locked back when empty.
        input.timeSinceShot = 0.036f;
        pose = ComputeViewModelPose(input);
        CHECK(inWeapon(pose, pose.parts[0].transform, { 0.0f, 0.0f, 0.0f }).z > data.combat.pistol.boltTravel * 0.5f);
        input.timeSinceShot = 100.0f;
        input.action = FirearmAction::MagazineOut;
        input.actionProgress = 1.0f;
        pose = ComputeViewModelPose(input);
        CHECK(Near(Vector3Length(inWeapon(pose, pose.parts[1].transform, { 0.0f, 0.0f, 0.0f })), Vector3Length(data.combat.pistol.magazineDraw)));
        input.action = FirearmAction::Ready;
        input.slideLocked = true;
        CHECK(Near(SlideBack(FirearmAction::Ready, 1.0f, 100.0f, true), 1.0f));

        // With the red dot on, the eye looks along the sight's line instead, and the muzzle is the suppressor's end.
        input.slideLocked = false;
        input.sight = &data.combat.Attachment(AttachmentKind::RedDot);
        input.suppressor = &data.combat.Attachment(AttachmentKind::Suppressor);
        pose = ComputeViewModelPose(input);
        CHECK(pose.hasSight && pose.parts.size() == 5); // Slide, magazine, rail, sight, suppressor
        CHECK(Near(pose.sightEye.x, 0.0f) && Near(pose.sightEye.y, 1.65f) && pose.sightAhead.z < -0.999f);
        const Vector3 muzzle = Vector3Transform(Vector3Transform(pose.muzzle, MatrixInvert(pose.rifle)), MatrixIdentity());
        CHECK(muzzle.z < data.combat.pistol.muzzleZ - input.suppressor->length + 0.001f);
        input.timeSinceShot = 0.01f;
        CHECK(ComputeViewModelPose(input).flash == 0.0f); // No flash through a suppressor

        // The rifle through the scope: the eye on its line, its eye relief behind the rear lens.
        ViewModelInput scoped = input;
        scoped.timeSinceShot = 100.0f;
        scoped.weapon = &data.combat.rifle;
        scoped.sight = &data.combat.Attachment(AttachmentKind::Scope);
        scoped.suppressor = nullptr;
        pose = ComputeViewModelPose(scoped);
        CHECK(Near(pose.sightEye.x, 0.0f) && Near(pose.sightEye.y, 1.65f) && Near(pose.sightEye.z, -scoped.sight->eyeRelief));
        CHECK(pose.boltModel == ModelIdFromName("k98k_bolt") && pose.parts.size() == 2); // Rail and scope

        // The knife: one piece, thrust forward as it strikes.
        ViewModelInput blade;
        blade.camera = input.camera;
        blade.weapon = &data.combat.knife;
        const Vector3 ready = Vector3Transform({ 0.0f, 0.0f, 0.0f }, ComputeViewModelPose(blade).rifle);
        blade.action = FirearmAction::Striking;
        blade.actionProgress = data.combat.knife.strikeAt;
        const ViewModelPose thrust = ComputeViewModelPose(blade);
        CHECK(thrust.parts.empty() && Vector3Transform({ 0.0f, 0.0f, 0.0f }, thrust.rifle).z < ready.z - 0.2f);
    }
}
