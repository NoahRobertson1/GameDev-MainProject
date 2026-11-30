#include "combat/CombatLoader.h"

#include "core/JsonReader.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>
#include <tuple>
#include <initializer_list>
#include <utility>

namespace game
{
    namespace
    {
        using namespace datafile;

        std::array<float, 3> ReadAngles(ObjectReader& reader, std::string_view key, std::array<float, 3> fallback)
        {
            std::array<float, 3> angles = reader.Numbers<3>(key, { fallback[0] / DegreesToRadians, fallback[1] / DegreesToRadians,
                                                                   fallback[2] / DegreesToRadians });
            for (float& angle : angles)
            {
                angle *= DegreesToRadians;
            }
            return angles;
        }

        HandGrip ReadGrip(const Json& value, const std::string& path, Context& context)
        {
            ObjectReader reader(value, path, context);
            HandGrip grip;
            grip.wrist = reader.Vec3("wrist", grip.wrist, true);
            grip.fingers = reader.Vec3("fingers", grip.fingers, true);
            grip.palm = reader.Vec3("palm", grip.palm, true);
            grip.elbow = reader.Vec3("elbow", grip.elbow);
            grip.curl = ReadAngles(reader, "curl", grip.curl);
            grip.index = ReadAngles(reader, "index", grip.curl);
            grip.ring = ReadAngles(reader, "ring", grip.curl);
            grip.pinky = ReadAngles(reader, "pinky", grip.ring);
            grip.thumb = ReadAngles(reader, "thumb", grip.thumb);
            grip.thumbAim = reader.Vec3("thumbAim", grip.thumbAim);
            grip.thumbTip = reader.Vec3("thumbTip", grip.thumbTip);
            grip.spread = reader.Number("spread", grip.spread);
            const auto length = [](Vector3 v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); };
            if (!context.Failed() && (length(grip.fingers) < 1e-4f || length(grip.palm) < 1e-4f || length(grip.elbow) < 1e-4f))
            {
                context.Fail(path, "fingers, palm and elbow must be directions (not zero)");
            }
            return grip;
        }

        constexpr std::array<std::pair<std::string_view, AttachmentKind>, AttachmentKindCount> AttachmentKeys{ {
            { "red_dot", AttachmentKind::RedDot }, { "scope_4x", AttachmentKind::Scope }, { "suppressor", AttachmentKind::Suppressor } } };

        // Only a rifle needs the bolt and loading grips; the right hand's is always needed.
        FirearmHands ReadHands(const Json& value, const std::string& path, Context& context, FirearmKind kind)
        {
            ObjectReader reader(value, path, context);
            FirearmHands hands;
            const bool rifle = kind == FirearmKind::BoltAction;
            for (const auto& [key, grip, required] : { std::tuple{ "right", &hands.right, true }, std::tuple{ "left", &hands.left, rifle },
                                                       std::tuple{ "bolt", &hands.bolt, rifle }, std::tuple{ "loading", &hands.loading, rifle } })
            {
                if (const Json* field = reader.Find(key, required))
                {
                    *grip = ReadGrip(*field, Join(path, key), context);
                }
            }
            if (const Json* field = reader.Find("free", false))
            {
                hands.free = ReadGrip(*field, Join(path, "free"), context);
                hands.hasFree = true;
            }
            hands.moveTime = reader.Number("moveTime", hands.moveTime);
            if (!context.Failed() && hands.moveTime <= 0.0f)
            {
                context.Fail(Join(path, "moveTime"), "must be positive");
            }
            return hands;
        }

        FirearmDefinition ReadFirearm(const Json& value, const std::string& path, Context& context)
        {
            ObjectReader reader(value, path, context);
            FirearmDefinition firearm;
            const std::string kind = reader.String("kind", "bolt");
            if (kind == "bolt")
            {
                firearm.kind = FirearmKind::BoltAction;
            }
            else if (kind == "semi")
            {
                firearm.kind = FirearmKind::SemiAuto;
            }
            else if (kind == "melee")
            {
                firearm.kind = FirearmKind::Melee;
            }
            else
            {
                context.Fail(Join(path, "kind"), "must be \"bolt\", \"semi\" or \"melee\"");
            }
            firearm.sounds = reader.String("sounds", firearm.sounds);
            firearm.boreHeight = reader.Number("boreHeight", firearm.boreHeight);
            firearm.muzzleZ = reader.Number("muzzleZ", firearm.muzzleZ);
            firearm.caseExit = reader.Vec3("caseExit", firearm.caseExit);
            firearm.boltTravel = reader.Number("boltTravel", firearm.boltTravel);
            firearm.aimOffset = reader.Vec3("aimOffset", firearm.aimOffset);
            firearm.hipOffset = reader.Vec3("hipOffset", firearm.hipOffset);
            firearm.gripPivot = reader.Vec3("gripPivot", firearm.gripPivot);
            firearm.opticMount = reader.Vec3("opticMount", firearm.opticMount);
            firearm.opticRail = reader.String("opticRail", firearm.opticRail);
            firearm.twoHanded = reader.Boolean("twoHanded", firearm.twoHanded);
            if (const Json* allowed = reader.Find("attachments"))
            {
                if (!allowed->is_array())
                {
                    context.Fail(Join(path, "attachments"), "expected a list of attachment keys");
                }
                else
                {
                    for (const Json& entry : *allowed)
                    {
                        const auto found = std::find_if(AttachmentKeys.begin(), AttachmentKeys.end(), [&](const auto& known) {
                            return entry.is_string() && entry.get<std::string>() == known.first;
                        });
                        if (found == AttachmentKeys.end())
                        {
                            context.Fail(Join(path, "attachments"), "each must be \"red_dot\", \"scope_4x\" or \"suppressor\"");
                            break;
                        }
                        firearm.allowedAttachments |= AttachmentBit(found->second);
                    }
                }
            }
            firearm.magazineOutTime = reader.Number("magazineOutTime", firearm.magazineOutTime);
            firearm.magazineInTime = reader.Number("magazineInTime", firearm.magazineInTime);
            firearm.rackTime = reader.Number("rackTime", firearm.rackTime);
            firearm.magazineDraw = reader.Vec3("magazineDraw", firearm.magazineDraw);
            firearm.strikeTime = reader.Number("strikeTime", firearm.strikeTime);
            firearm.strikeAt = reader.Number("strikeAt", firearm.strikeAt);
            firearm.reach = reader.Number("reach", firearm.reach);
            firearm.name = reader.String("name", {}, true);
            firearm.item = reader.String("item");
            firearm.viewModel = reader.String("viewModel");
            firearm.caseModel = reader.String("caseModel");
            firearm.magazineCapacity = reader.Integer("magazineCapacity", firearm.magazineCapacity);
            firearm.damage = reader.Number("damage", firearm.damage);
            if (const Json* wounds = reader.Find("wounds"))
            {
                ObjectReader chances(*wounds, Join(path, "wounds"), context);
                WoundChances& w = firearm.wounds;
                w.lightBleeding = chances.Number("lightBleeding", w.lightBleeding);
                w.heavyBleeding = chances.Number("heavyBleeding", w.heavyBleeding);
                w.fracture = chances.Number("fracture", w.fracture);
                for (const float chance : { w.lightBleeding, w.heavyBleeding, w.fracture })
                {
                    if (!context.Failed() && (chance < 0.0f || chance > 1.0f))
                    {
                        context.Fail(Join(path, "wounds"), "chances must be between 0 and 1");
                    }
                }
            }
            firearm.muzzleVelocity = reader.Number("muzzleVelocity", firearm.muzzleVelocity);
            firearm.velocityDecay = reader.Number("velocityDecay", firearm.velocityDecay);
            firearm.maxRange = reader.Number("maxRange", firearm.maxRange);
            firearm.hipSpread = reader.Angle("hipSpread", firearm.hipSpread);
            firearm.aimSpread = reader.Angle("aimSpread", firearm.aimSpread);
            firearm.moveSpread = reader.Angle("moveSpread", firearm.moveSpread);
            firearm.swayAmplitude = reader.Angle("swayAmplitude", firearm.swayAmplitude);
            firearm.swayRate = reader.Number("swayRate", firearm.swayRate);
            firearm.recoilPitch = reader.Angle("recoilPitch", firearm.recoilPitch);
            firearm.recoilYaw = reader.Angle("recoilYaw", firearm.recoilYaw);
            firearm.recoilRecovery = reader.Number("recoilRecovery", firearm.recoilRecovery);
            firearm.recoilRecoverySpeed = reader.Number("recoilRecoverySpeed", firearm.recoilRecoverySpeed);
            firearm.fireRecovery = reader.Number("fireRecovery", firearm.fireRecovery);
            firearm.boltOpenTime = reader.Number("boltOpenTime", firearm.boltOpenTime);
            firearm.boltCloseTime = reader.Number("boltCloseTime", firearm.boltCloseTime);
            firearm.loadRoundTime = reader.Number("loadRoundTime", firearm.loadRoundTime);
            firearm.caseEjectSpeed = reader.Number("caseEjectSpeed", firearm.caseEjectSpeed);
            firearm.aimTime = reader.Number("aimTime", firearm.aimTime);
            firearm.lowerTime = reader.Number("lowerTime", firearm.lowerTime);
            firearm.aimFieldOfView = reader.Number("aimFieldOfView", firearm.aimFieldOfView);
            firearm.aimMoveSpeedScale = reader.Number("aimMoveSpeedScale", firearm.aimMoveSpeedScale);
            firearm.shotNoiseRadius = reader.Number("shotNoiseRadius", firearm.shotNoiseRadius);
            if (const Json* hands = reader.Find("hands"))
            {
                firearm.hands = ReadHands(*hands, Join(path, "hands"), context, firearm.kind);
            }

            if (!context.Failed())
            {
                if (firearm.magazineCapacity < 1)
                {
                    context.Fail(Join(path, "magazineCapacity"), "must be at least 1");
                }
                else if (firearm.muzzleVelocity <= 0.0f || firearm.maxRange <= 0.0f)
                {
                    context.Fail(path, "muzzleVelocity and maxRange must be positive");
                }
                else if (firearm.boltOpenTime <= 0.0f || firearm.boltCloseTime <= 0.0f || firearm.loadRoundTime <= 0.0f ||
                         firearm.fireRecovery <= 0.0f)
                {
                    context.Fail(path, "handling times must be positive");
                }
                else if (firearm.caseEjectSpeed < 0.0f)
                {
                    context.Fail(Join(path, "caseEjectSpeed"), "must not be negative");
                }
                else if (firearm.magazineOutTime <= 0.0f || firearm.magazineInTime <= 0.0f || firearm.rackTime <= 0.0f ||
                         firearm.strikeTime <= 0.0f)
                {
                    context.Fail(path, "magazineOutTime, magazineInTime, rackTime and strikeTime must be positive");
                }
                else if (firearm.strikeAt < 0.0f || firearm.strikeAt > 1.0f || firearm.reach <= 0.0f)
                {
                    context.Fail(path, "strikeAt must be between 0 and 1, and reach positive");
                }
                else if (firearm.kind == FirearmKind::Melee && firearm.allowedAttachments != 0)
                {
                    context.Fail(Join(path, "attachments"), "nothing can be fitted to a knife");
                }
            }
            return firearm;
        }

        AttachmentDefinition ReadAttachment(const Json& value, const std::string& path, Context& context, AttachmentKind kind,
                                            std::string_view key)
        {
            ObjectReader reader(value, path, context);
            AttachmentDefinition attachment;
            attachment.kind = kind;
            attachment.key = std::string(key);
            attachment.name = reader.String("name", {}, true);
            attachment.item = reader.String("item");
            attachment.model = reader.String("model");
            attachment.zoom = reader.Number("zoom", attachment.zoom);
            attachment.axisHeight = reader.Number("axisHeight", attachment.axisHeight);
            attachment.eyepieceZ = reader.Number("eyepieceZ", attachment.eyepieceZ);
            attachment.eyeRelief = reader.Number("eyeRelief", attachment.eyeRelief);
            attachment.aimTimeScale = reader.Number("aimTimeScale", attachment.aimTimeScale);
            attachment.swayScale = reader.Number("swayScale", attachment.swayScale);
            attachment.length = reader.Number("length", attachment.length);
            attachment.noiseScale = reader.Number("noiseScale", attachment.noiseScale);
            attachment.velocityScale = reader.Number("velocityScale", attachment.velocityScale);
            attachment.recoilScale = reader.Number("recoilScale", attachment.recoilScale);
            if (!context.Failed() && (attachment.zoom < 1.0f || attachment.eyeRelief < 0.0f || attachment.aimTimeScale <= 0.0f ||
                                      attachment.swayScale < 0.0f || attachment.length < 0.0f || attachment.noiseScale < 0.0f ||
                                      attachment.velocityScale <= 0.0f || attachment.recoilScale < 0.0f))
            {
                context.Fail(path, "zoom must be at least 1; aimTimeScale and velocityScale positive; the rest not negative");
            }
            return attachment;
        }

        PracticeTargetDefinition ReadTarget(const Json& value, const std::string& path, Context& context)
        {
            ObjectReader reader(value, path, context);
            PracticeTargetDefinition target;
            target.health = reader.Number("health", target.health);
            target.headDamageScale = reader.Number("headDamageScale", target.headDamageScale);
            target.resetTime = reader.Number("resetTime", target.resetTime);
            target.fallSpeed = reader.Angle("fallSpeed", target.fallSpeed);
            if (!context.Failed() && target.health <= 0.0f)
            {
                context.Fail(Join(path, "health"), "must be positive");
            }
            return target;
        }
    }

    std::optional<CombatDefinitions> ParseCombatDefinitions(std::string_view json, std::string_view fileName,
                                                            LoadMessages& messages)
    {
        Context context{ messages, std::string(fileName) };
        const std::optional<Json> document = Parse(json, context);
        if (!document)
        {
            return std::nullopt;
        }

        CombatDefinitions definitions;
        {
            ObjectReader reader(*document, "", context);
            if (const Json* rifle = reader.Find("rifle", true))
            {
                definitions.rifle = ReadFirearm(*rifle, "rifle", context);
            }
            if (const Json* pistol = reader.Find("pistol"))
            {
                definitions.pistol = ReadFirearm(*pistol, "pistol", context);
            }
            if (const Json* knife = reader.Find("knife"))
            {
                definitions.knife = ReadFirearm(*knife, "knife", context);
            }
            for (std::size_t i = 0; i < AttachmentKeys.size(); ++i)
            {
                definitions.attachments[i].kind = AttachmentKeys[i].second;
                definitions.attachments[i].key = std::string(AttachmentKeys[i].first);
            }
            if (const Json* attachments = reader.Find("attachments"))
            {
                ObjectReader each(*attachments, "attachments", context);
                for (std::size_t i = 0; i < AttachmentKeys.size(); ++i)
                {
                    if (const Json* attachment = each.Find(AttachmentKeys[i].first))
                    {
                        definitions.attachments[i] = ReadAttachment(*attachment, Join("attachments", AttachmentKeys[i].first), context,
                                                                    AttachmentKeys[i].second, AttachmentKeys[i].first);
                    }
                }
            }
            if (const Json* target = reader.Find("practiceTarget"))
            {
                definitions.target = ReadTarget(*target, "practiceTarget", context);
            }
        }
        if (context.Failed())
        {
            return std::nullopt;
        }
        return definitions;
    }

    std::optional<CombatDefinitions> LoadCombatDefinitions(const std::filesystem::path& dataRoot, std::string_view file,
                                                           LoadMessages& messages)
    {
        const std::optional<std::string> text = ReadFile(dataRoot / file);
        if (!text)
        {
            messages.error = std::string(file) + ": could not be read";
            return std::nullopt;
        }
        return ParseCombatDefinitions(*text, file, messages);
    }
}
