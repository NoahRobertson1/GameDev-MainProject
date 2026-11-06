#include "health/HealthLoader.h"

#include "core/JsonReader.h"
#include "health/BodyHealth.h"

#include <cstddef>
#include <initializer_list>

namespace game
{
    namespace
    {
        using namespace datafile;

        BodyPartDefinition ReadPart(const Json& value, const std::string& path, Context& context)
        {
            ObjectReader reader(value, path, context);
            BodyPartDefinition part;
            part.health = reader.Number("health", part.health, true);
            part.vital = reader.Boolean("vital", part.vital);
            part.spreadScale = reader.Number("spreadScale", part.spreadScale);
            part.hitRadius = reader.Number("hitRadius", part.hitRadius, true);
            if (!context.Failed())
            {
                if (part.health <= 0.0f)
                {
                    context.Fail(Join(path, "health"), "must be positive");
                }
                else if (part.spreadScale < 0.0f)
                {
                    context.Fail(Join(path, "spreadScale"), "must not be negative");
                }
                else if (part.hitRadius <= 0.0f)
                {
                    context.Fail(Join(path, "hitRadius"), "must be positive");
                }
            }
            return part;
        }

        void RequireNotNegative(Context& context, const std::string& path, std::initializer_list<float> values)
        {
            for (const float value : values)
            {
                if (!context.Failed() && value < 0.0f)
                {
                    context.Fail(path, "values must not be negative");
                }
            }
        }
    }

    std::optional<HealthDefinitions> ParseHealthDefinitions(std::string_view json, std::string_view fileName,
                                                            LoadMessages& messages)
    {
        Context context{ messages, std::string(fileName) };
        const std::optional<Json> document = Parse(json, context);
        if (!document)
        {
            return std::nullopt;
        }

        HealthDefinitions definitions;
        {
            ObjectReader reader(*document, "", context);
            if (const Json* parts = reader.Find("parts", true))
            {
                ObjectReader partsReader(*parts, "parts", context);
                for (std::size_t i = 0; i < BodyPartCount && !context.Failed(); ++i)
                {
                    const std::string_view name = ToString(static_cast<BodyPart>(i));
                    if (const Json* part = partsReader.Find(name, true))
                    {
                        definitions.parts[i] = ReadPart(*part, Join("parts", name), context);
                    }
                }
            }
            if (const Json* value = reader.Find("bleeding"))
            {
                ObjectReader bleeding(*value, "bleeding", context);
                BleedingDefinition& definition = definitions.bleeding;
                definition.lightRate = bleeding.Number("lightRate", definition.lightRate);
                definition.heavyRate = bleeding.Number("heavyRate", definition.heavyRate);
                definition.lightClotTime = bleeding.Number("lightClotTime", definition.lightClotTime);
                definition.heavyClotTime = bleeding.Number("heavyClotTime", definition.heavyClotTime);
                RequireNotNegative(context, "bleeding", { definition.lightRate, definition.heavyRate, definition.lightClotTime,
                                                          definition.heavyClotTime });
            }
            if (const Json* value = reader.Find("fall"))
            {
                ObjectReader fall(*value, "fall", context);
                FallDefinition& definition = definitions.fall;
                definition.safeHeight = fall.Number("safeHeight", definition.safeHeight);
                definition.damagePerMetre = fall.Number("damagePerMetre", definition.damagePerMetre);
                definition.fractureHeight = fall.Number("fractureHeight", definition.fractureHeight);
                definition.fractureChance = fall.Number("fractureChance", definition.fractureChance);
                RequireNotNegative(context, "fall", { definition.safeHeight, definition.damagePerMetre, definition.fractureHeight,
                                                      definition.fractureChance });
            }
            if (const Json* value = reader.Find("effects"))
            {
                ObjectReader effects(*value, "effects", context);
                InjuryEffectsDefinition& definition = definitions.effects;
                definition.oneLegSpeedScale = effects.Number("oneLegSpeedScale", definition.oneLegSpeedScale);
                definition.bothLegsSpeedScale = effects.Number("bothLegsSpeedScale", definition.bothLegsSpeedScale);
                definition.armSwayScale = effects.Number("armSwayScale", definition.armSwayScale);
                definition.armHandlingScale = effects.Number("armHandlingScale", definition.armHandlingScale);
                RequireNotNegative(context, "effects", { definition.oneLegSpeedScale, definition.bothLegsSpeedScale,
                                                         definition.armSwayScale, definition.armHandlingScale });
            }
            if (const Json* value = reader.Find("needs"))
            {
                ObjectReader needs(*value, "needs", context);
                NeedsDefinition& definition = definitions.needs;
                definition.energyStart = needs.Number("energyStart", definition.energyStart);
                definition.hydrationStart = needs.Number("hydrationStart", definition.hydrationStart);
                definition.energyPerMinute = needs.Number("energyPerMinute", definition.energyPerMinute);
                definition.hydrationPerMinute = needs.Number("hydrationPerMinute", definition.hydrationPerMinute);
                definition.runningScale = needs.Number("runningScale", definition.runningScale);
                definition.low = needs.Number("low", definition.low);
                definition.hungryHandlingScale = needs.Number("hungryHandlingScale", definition.hungryHandlingScale);
                definition.thirstySwayScale = needs.Number("thirstySwayScale", definition.thirstySwayScale);
                definition.starvingDamage = needs.Number("starvingDamage", definition.starvingDamage);
                definition.dehydratedDamage = needs.Number("dehydratedDamage", definition.dehydratedDamage);
                RequireNotNegative(context, "needs", { definition.energyStart, definition.hydrationStart, definition.energyPerMinute,
                                                       definition.hydrationPerMinute, definition.runningScale, definition.low,
                                                       definition.hungryHandlingScale, definition.thirstySwayScale,
                                                       definition.starvingDamage, definition.dehydratedDamage });
                if (definition.energyStart > 100.0f || definition.hydrationStart > 100.0f || definition.low > 100.0f)
                {
                    context.Fail("needs", "energyStart, hydrationStart and low are percentages (0..100)");
                }
            }
        }
        if (!context.Failed() && !definitions.parts[static_cast<std::size_t>(BodyPart::Head)].vital &&
            !definitions.parts[static_cast<std::size_t>(BodyPart::Thorax)].vital)
        {
            context.Warn("parts", "neither the head nor the thorax is vital: nothing can kill");
        }
        if (context.Failed())
        {
            return std::nullopt;
        }
        return definitions;
    }

    std::optional<HealthDefinitions> LoadHealthDefinitions(const std::filesystem::path& dataRoot, std::string_view file,
                                                           LoadMessages& messages)
    {
        const std::optional<std::string> text = ReadFile(dataRoot / file);
        if (!text)
        {
            messages.error = std::string(file) + ": could not be read";
            return std::nullopt;
        }
        return ParseHealthDefinitions(*text, file, messages);
    }
}
