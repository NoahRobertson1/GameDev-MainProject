#include "combat/CombatLoader.h"

#include "core/JsonReader.h"

namespace game
{
    namespace
    {
        using namespace datafile;

        FirearmDefinition ReadFirearm(const Json& value, const std::string& path, Context& context)
        {
            ObjectReader reader(value, path, context);
            FirearmDefinition firearm;
            firearm.name = reader.String("name", {}, true);
            firearm.viewModel = reader.String("viewModel");
            firearm.caseModel = reader.String("caseModel");
            firearm.magazineCapacity = reader.Integer("magazineCapacity", firearm.magazineCapacity);
            firearm.damage = reader.Number("damage", firearm.damage);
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
            firearm.aimFieldOfView = reader.Number("aimFieldOfView", firearm.aimFieldOfView);
            firearm.aimMoveSpeedScale = reader.Number("aimMoveSpeedScale", firearm.aimMoveSpeedScale);
            firearm.shotNoiseRadius = reader.Number("shotNoiseRadius", firearm.shotNoiseRadius);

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
            }
            return firearm;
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
            definitions.startingReserve = reader.Integer("startingReserve", definitions.startingReserve);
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
