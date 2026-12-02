#include "ai/EnemyLoader.h"

#include "core/JsonReader.h"

#include <initializer_list>

namespace game
{
    namespace
    {
        using namespace datafile;

        BehaviourDefinition ReadBehaviour(const Json& value, const std::string& path, Context& context)
        {
            ObjectReader reader(value, path, context);
            BehaviourDefinition b;
            b.wanderRadius = reader.Number("wanderRadius", b.wanderRadius);
            b.wanderPause = reader.Number("wanderPause", b.wanderPause);
            b.investigateLook = reader.Number("investigateLook", b.investigateLook);
            b.engageRange = reader.Number("engageRange", b.engageRange);
            b.reactionTime = reader.Number("reactionTime", b.reactionTime);
            b.aimTime = reader.Number("aimTime", b.aimTime);
            b.aimErrorStart = reader.Angle("aimErrorStart", b.aimErrorStart);
            b.aimErrorEnd = reader.Angle("aimErrorEnd", b.aimErrorEnd);
            b.fogAimError = reader.Angle("fogAimError", b.fogAimError);
            b.trackingLag = reader.Number("trackingLag", b.trackingLag);
            b.shotsBeforeCover = reader.Integer("shotsBeforeCover", b.shotsBeforeCover);
            b.underFireTime = reader.Number("underFireTime", b.underFireTime);
            b.coverRadius = reader.Number("coverRadius", b.coverRadius);
            b.coverMinDistance = reader.Number("coverMinDistance", b.coverMinDistance);
            b.hideTime = reader.Number("hideTime", b.hideTime);
            b.peekTime = reader.Number("peekTime", b.peekTime);
            b.peeksBeforeMoving = reader.Integer("peeksBeforeMoving", b.peeksBeforeMoving);
            b.lostSightTime = reader.Number("lostSightTime", b.lostSightTime);
            b.searchRadius = reader.Number("searchRadius", b.searchRadius);
            b.searchPoints = reader.Integer("searchPoints", b.searchPoints);
            b.searchLook = reader.Number("searchLook", b.searchLook);
            b.chaseRadius = reader.Number("chaseRadius", b.chaseRadius);
            b.retreatHealth = reader.Number("retreatHealth", b.retreatHealth);
            b.reserveRounds = reader.Integer("reserveRounds", b.reserveRounds);
            if (!context.Failed())
            {
                for (const float positive : { b.aimTime, b.hideTime, b.peekTime, b.lostSightTime, b.coverRadius, b.engageRange, b.chaseRadius })
                {
                    if (positive <= 0.0f)
                    {
                        context.Fail(path, "aimTime, hideTime, peekTime, lostSightTime, coverRadius, engageRange and chaseRadius must be positive");
                        break;
                    }
                }
            }
            if (!context.Failed() && (b.shotsBeforeCover < 1 || b.peeksBeforeMoving < 1 || b.searchPoints < 0 || b.reserveRounds < 0))
            {
                context.Fail(path, "shotsBeforeCover and peeksBeforeMoving must be at least 1; searchPoints and reserveRounds not negative");
            }
            if (!context.Failed() && (b.retreatHealth < 0.0f || b.retreatHealth > 1.0f))
            {
                context.Fail(Join(path, "retreatHealth"), "must be between 0 and 1");
            }
            return b;
        }

        VoiceDefinition ReadVoice(const Json& value, const std::string& path, Context& context)
        {
            ObjectReader reader(value, path, context);
            VoiceDefinition v;
            if (const Json* voices = reader.Find("voices"))
            {
                if (!voices->is_array())
                {
                    context.Fail(Join(path, "voices"), "expected a list of names");
                }
                else
                {
                    for (std::size_t i = 0; i < voices->size(); ++i)
                    {
                        if (!(*voices)[i].is_string() || (*voices)[i].get<std::string>().empty())
                        {
                            context.Fail(Index(Join(path, "voices"), i), "expected a name");
                            break;
                        }
                        v.voices.push_back((*voices)[i].get<std::string>());
                    }
                }
            }
            v.quietTime = reader.Number("quietTime", v.quietTime);
            if (const Json* chances = reader.Find("chance"))
            {
                ObjectReader lines(*chances, Join(path, "chance"), context);
                for (std::size_t line = 0; line < VoiceLineCount; ++line)
                {
                    v.chance[line] = lines.Number(VoiceLineNames[line], v.chance[line]);
                    if (v.chance[line] < 0.0f || v.chance[line] > 1.0f)
                    {
                        context.Fail(Join(Join(path, "chance"), VoiceLineNames[line]), "must be between 0 and 1");
                    }
                }
            }
            if (!context.Failed() && v.quietTime < 0.0f)
            {
                context.Fail(Join(path, "quietTime"), "must not be negative");
            }
            return v;
        }

        CarriedDefinition ReadCarried(const Json& value, const std::string& path, Context& context)
        {
            ObjectReader reader(value, path, context);
            CarriedDefinition c;
            c.slots = reader.Integer("slots", c.slots);
            reader.ForEach("items", [&](const Json& element, const std::string& elementPath) {
                ObjectReader entry(element, elementPath, context);
                CarriedItem item;
                item.item = entry.String("item", "", true);
                item.chance = entry.Number("chance", item.chance);
                // "count": how many, or [least, most].
                if (const Json* count = entry.Find("count"))
                {
                    if (count->is_number_integer())
                    {
                        item.least = item.most = count->get<int>();
                    }
                    else if (count->is_array() && count->size() == 2 && (*count)[0].is_number_integer() && (*count)[1].is_number_integer())
                    {
                        item.least = (*count)[0].get<int>();
                        item.most = (*count)[1].get<int>();
                    }
                    else
                    {
                        context.Fail(Join(elementPath, "count"), "expected a number or [least, most]");
                    }
                }
                if (!context.Failed() && (item.least < 1 || item.most < item.least))
                {
                    context.Fail(Join(elementPath, "count"), "must be at least 1 (and most at least least)");
                }
                if (!context.Failed() && (item.chance < 0.0f || item.chance > 1.0f))
                {
                    context.Fail(Join(elementPath, "chance"), "must be between 0 and 1");
                }
                c.items.push_back(std::move(item));
            });
            if (!context.Failed() && c.slots < 1)
            {
                context.Fail(Join(path, "slots"), "must be at least 1");
            }
            return c;
        }

        // `base`: what it has where the file says nothing.
        PerceptionDefinition ReadPerception(const Json& value, const std::string& path, Context& context, const PerceptionDefinition& base = {})
        {
            ObjectReader reader(value, path, context);
            PerceptionDefinition p = base;
            p.eyeHeight = reader.Number("eyeHeight", p.eyeHeight);
            p.crouchedEyeHeight = reader.Number("crouchedEyeHeight", p.crouchedEyeHeight);
            p.viewAngle = reader.Angle("viewAngle", p.viewAngle);
            p.peripheralAngle = reader.Angle("peripheralAngle", p.peripheralAngle);
            p.peripheralRate = reader.Number("peripheralRate", p.peripheralRate);
            p.sightRange = reader.Number("sightRange", p.sightRange);
            p.minClarity = reader.Number("minClarity", p.minClarity);
            if (!context.Failed() && (p.minClarity < 0.0f || p.minClarity >= 1.0f))
            {
                context.Fail(Join(path, "minClarity"), "must be from 0 up to (not including) 1");
            }
            p.spotTime = reader.Number("spotTime", p.spotTime);
            p.spotTimePerMetre = reader.Number("spotTimePerMetre", p.spotTimePerMetre);
            p.stillRate = reader.Number("stillRate", p.stillRate);
            p.runningRate = reader.Number("runningRate", p.runningRate);
            p.crouchedRate = reader.Number("crouchedRate", p.crouchedRate);
            p.suspiciousAt = reader.Number("suspiciousAt", p.suspiciousAt);
            p.forgetRate = reader.Number("forgetRate", p.forgetRate);
            p.hearingScale = reader.Number("hearingScale", p.hearingScale);
            p.footstepSuspicion = reader.Number("footstepSuspicion", p.footstepSuspicion);
            p.doorSuspicion = reader.Number("doorSuspicion", p.doorSuspicion);
            p.heardError = reader.Number("heardError", p.heardError);
            p.gunshotAlertRange = reader.Number("gunshotAlertRange", p.gunshotAlertRange);
            p.distantShotSuspicion = reader.Number("distantShotSuspicion", p.distantShotSuspicion);
            p.driftSpeed = reader.Number("driftSpeed", p.driftSpeed);
            p.maxUncertainty = reader.Number("maxUncertainty", p.maxUncertainty);
            p.confidenceRange = reader.Number("confidenceRange", p.confidenceRange);
            p.toldError = reader.Number("toldError", p.toldError);
            p.teammateShotError = reader.Number("teammateShotError", p.teammateShotError);
            p.leadTime = reader.Number("leadTime", p.leadTime);
            if (!context.Failed() && (p.driftSpeed < 0.0f || p.maxUncertainty < 0.0f || p.confidenceRange <= 0.0f || p.toldError < 0.0f ||
                                      p.teammateShotError < 0.0f || p.leadTime < 0.0f))
            {
                context.Fail(path, "driftSpeed, maxUncertainty, toldError, teammateShotError and leadTime must not be negative, and "
                                   "confidenceRange must be more than 0");
            }
            p.bodySightRange = reader.Number("bodySightRange", p.bodySightRange);
            p.bodyError = reader.Number("bodyError", p.bodyError);
            if (!context.Failed() && (p.bodySightRange < 0.0f || p.bodyError < 0.0f))
            {
                context.Fail(path, "bodySightRange and bodyError must not be negative");
            }
            p.memory = reader.Number("memory", p.memory);
            p.updateInterval = reader.Number("updateInterval", p.updateInterval);
            p.turnSpeed = reader.Angle("turnSpeed", p.turnSpeed);
            if (!context.Failed())
            {
                for (const float positive : { p.sightRange, p.spotTime, p.memory, p.updateInterval, p.turnSpeed })
                {
                    if (positive <= 0.0f)
                    {
                        context.Fail(path, "sightRange, spotTime, memory, updateInterval and turnSpeed must be positive");
                        break;
                    }
                }
            }
            if (!context.Failed() && (p.viewAngle <= 0.0f || p.peripheralAngle < p.viewAngle))
            {
                context.Fail(path, "viewAngle must be positive and peripheralAngle at least as wide");
            }
            if (!context.Failed() && (p.suspiciousAt <= 0.0f || p.suspiciousAt >= 1.0f))
            {
                context.Fail(Join(path, "suspiciousAt"), "must be between 0 and 1");
            }
            return p;
        }

        // The Stalker's senses are the scavengers', but for what its own section gives.
        StalkerDefinition ReadStalker(const Json& value, const std::string& path, Context& context, const PerceptionDefinition& senses)
        {
            ObjectReader reader(value, path, context);
            StalkerDefinition s;
            s.perception = senses;
            if (const Json* perception = reader.Find("perception"))
            {
                s.perception = ReadPerception(*perception, Join(path, "perception"), context, senses);
            }
            s.viewAngle = reader.Angle("viewAngle", s.viewAngle);
            s.unseenClarity = reader.Number("unseenClarity", s.unseenClarity);
            s.firstAppearance = reader.Number("firstAppearance", s.firstAppearance);
            s.absenceMin = reader.Number("absenceMin", s.absenceMin);
            s.absenceMax = reader.Number("absenceMax", s.absenceMax);
            s.awayDistance = reader.Number("awayDistance", s.awayDistance);
            s.watchDistanceMin = reader.Number("watchDistanceMin", s.watchDistanceMin);
            s.watchDistanceMax = reader.Number("watchDistanceMax", s.watchDistanceMax);
            s.watchClarity = reader.Number("watchClarity", s.watchClarity);
            s.observeMax = reader.Number("observeMax", s.observeMax);
            s.repositionPause = reader.Number("repositionPause", s.repositionPause);
            s.stareTime = reader.Number("stareTime", s.stareTime);
            s.tooClose = reader.Number("tooClose", s.tooClose);
            s.hideRadius = reader.Number("hideRadius", s.hideRadius);
            s.visitSightings = reader.Integer("visitSightings", s.visitSightings);
            s.visitTime = reader.Number("visitTime", s.visitTime);
            s.attackCooldown = reader.Number("attackCooldown", s.attackCooldown);
            s.ambushAfterSightings = reader.Integer("ambushAfterSightings", s.ambushAfterSightings);
            s.ambushAfterVisits = reader.Integer("ambushAfterVisits", s.ambushAfterVisits);
            s.witnessDistance = reader.Number("witnessDistance", s.witnessDistance);
            s.ambushDistanceMin = reader.Number("ambushDistanceMin", s.ambushDistanceMin);
            s.ambushDistanceMax = reader.Number("ambushDistanceMax", s.ambushDistanceMax);
            s.distractedAfterShot = reader.Number("distractedAfterShot", s.distractedAfterShot);
            s.ambushThreshold = reader.Number("ambushThreshold", s.ambushThreshold);
            s.lungeDistance = reader.Number("lungeDistance", s.lungeDistance);
            s.ambushWait = reader.Number("ambushWait", s.ambushWait);
            s.ambushAbort = reader.Number("ambushAbort", s.ambushAbort);
            s.shotDraws = reader.Number("shotDraws", s.shotDraws);
            s.killDraws = reader.Number("killDraws", s.killDraws);
            s.arriveAfter = reader.Number("arriveAfter", s.arriveAfter);
            s.fightQuiet = reader.Number("fightQuiet", s.fightQuiet);
            s.absenceAfterAttack = reader.Number("absenceAfterAttack", s.absenceAfterAttack);
            s.bolderBy = reader.Number("bolderBy", s.bolderBy);
            s.snapChance = reader.Number("snapChance", s.snapChance);
            s.ambushSnapChance = reader.Number("ambushSnapChance", s.ambushSnapChance);
            s.hush = reader.Number("hush", s.hush);
            s.hushFade = reader.Number("hushFade", s.hushFade);
            s.strikeRange = reader.Number("strikeRange", s.strikeRange);
            s.strikeDamage = reader.Number("strikeDamage", s.strikeDamage);
            s.strikeKills = reader.Boolean("strikeKills", s.strikeKills);
            s.walkSpeed = reader.Number("walkSpeed", s.walkSpeed);
            s.runSpeed = reader.Number("runSpeed", s.runSpeed);
            s.attackSpeed = reader.Number("attackSpeed", s.attackSpeed);
            if (!context.Failed() && (s.walkSpeed <= 0.0f || s.runSpeed <= 0.0f || s.attackSpeed <= 0.0f))
            {
                context.Fail(path, "walkSpeed, runSpeed and attackSpeed must be positive");
            }
            s.strikeInterval = reader.Number("strikeInterval", s.strikeInterval);
            s.strikes = reader.Integer("strikes", s.strikes);
            s.attackTime = reader.Number("attackTime", s.attackTime);
            s.breakOffDistance = reader.Number("breakOffDistance", s.breakOffDistance);
            if (const Json* wounds = reader.Find("knifeWounds"))
            {
                ObjectReader chances(*wounds, Join(path, "knifeWounds"), context);
                s.knifeWounds.lightBleeding = chances.Number("lightBleeding", s.knifeWounds.lightBleeding);
                s.knifeWounds.heavyBleeding = chances.Number("heavyBleeding", s.knifeWounds.heavyBleeding);
                if (!context.Failed() && (s.knifeWounds.lightBleeding < 0.0f || s.knifeWounds.heavyBleeding < 0.0f ||
                                          s.knifeWounds.lightBleeding + s.knifeWounds.heavyBleeding > 1.0f))
                {
                    context.Fail(Join(path, "knifeWounds"), "chances must not be negative, nor come to more than 1");
                }
            }
            if (!context.Failed())
            {
                for (const float amount : { s.attackCooldown, s.witnessDistance, s.distractedAfterShot, s.ambushThreshold, s.lungeDistance,
                                            s.ambushWait, s.strikeDamage, s.attackTime })
                {
                    if (amount < 0.0f)
                    {
                        context.Fail(path, "its ambush and attack values must not be negative");
                        break;
                    }
                }
            }
            if (!context.Failed())
            {
                for (const float amount : { s.shotDraws, s.killDraws, s.arriveAfter, s.fightQuiet, s.absenceAfterAttack, s.bolderBy, s.hushFade })
                {
                    if (amount < 0.0f)
                    {
                        context.Fail(path, "its rhythm values must not be negative");
                        break;
                    }
                }
                for (const float chance : { s.snapChance, s.ambushSnapChance, s.hush })
                {
                    if (!context.Failed() && (chance < 0.0f || chance > 1.0f))
                    {
                        context.Fail(path, "snapChance, ambushSnapChance and hush must be between 0 and 1");
                    }
                }
            }
            if (!context.Failed() && (s.ambushAfterSightings < 0 || s.strikes < 1 || s.strikeRange <= 0.0f || s.strikeInterval <= 0.0f))
            {
                context.Fail(path, "ambushAfterSightings must not be negative, strikes at least 1, strikeRange and strikeInterval positive");
            }
            if (!context.Failed() && !(s.strikeRange < s.lungeDistance && s.lungeDistance <= s.ambushDistanceMin &&
                                       s.ambushDistanceMin <= s.ambushDistanceMax && s.ambushDistanceMax < s.breakOffDistance &&
                                       s.breakOffDistance <= s.ambushAbort))
            {
                context.Fail(path, "strikeRange < lungeDistance <= ambushDistanceMin <= ambushDistanceMax < breakOffDistance <= ambushAbort "
                                   "is required");
            }
            if (!context.Failed())
            {
                for (const float amount : { s.unseenClarity, s.firstAppearance, s.absenceMin, s.awayDistance, s.watchClarity, s.repositionPause,
                                            s.stareTime, s.hideRadius, s.visitTime })
                {
                    if (amount < 0.0f)
                    {
                        context.Fail(path, "its distances, times and clarities must not be negative");
                        break;
                    }
                }
            }
            if (!context.Failed() && (s.viewAngle <= 0.0f || s.visitSightings < 1 || s.absenceMax < s.absenceMin))
            {
                context.Fail(path, "viewAngle must be positive, visitSightings at least 1, and absenceMax no less than absenceMin");
            }
            if (!context.Failed() && !(s.tooClose > 0.0f && s.tooClose < s.watchDistanceMin && s.watchDistanceMin <= s.watchDistanceMax &&
                                       s.watchDistanceMax <= s.observeMax && s.observeMax < s.awayDistance))
            {
                context.Fail(path, "tooClose < watchDistanceMin <= watchDistanceMax <= observeMax < awayDistance is required");
            }
            return s;
        }
    }

    std::optional<EnemyDefinitions> ParseEnemyDefinitions(std::string_view json, std::string_view fileName, LoadMessages& messages)
    {
        Context context{ messages, std::string(fileName) };
        const std::optional<Json> document = Parse(json, context);
        if (!document)
        {
            return std::nullopt;
        }
        EnemyDefinitions definitions;
        {
            ObjectReader reader(*document, "", context);
            if (const Json* perception = reader.Find("perception", true))
            {
                definitions.perception = ReadPerception(*perception, "perception", context);
            }
            if (const Json* behaviour = reader.Find("behaviour", true))
            {
                definitions.behaviour = ReadBehaviour(*behaviour, "behaviour", context);
            }
            if (const Json* voice = reader.Find("voice"))
            {
                definitions.behaviour.voice = ReadVoice(*voice, "voice", context);
            }
            if (const Json* group = reader.Find("group"))
            {
                ObjectReader groupReader(*group, "group", context);
                GroupDefinition& g = definitions.group;
                g.shareRadius = groupReader.Number("shareRadius", g.shareRadius);
                g.formationSpacing = groupReader.Number("formationSpacing", g.formationSpacing);
                g.catchUpDistance = groupReader.Number("catchUpDistance", g.catchUpDistance);
                g.waitForDistance = groupReader.Number("waitForDistance", g.waitForDistance);
                g.arriveRadius = groupReader.Number("arriveRadius", g.arriveRadius);
                g.homeWait = groupReader.Number("homeWait", g.homeWait);
                g.stopWait = groupReader.Number("stopWait", g.stopWait);
                g.stopRadius = groupReader.Number("stopRadius", g.stopRadius);
                g.regroupRadius = groupReader.Number("regroupRadius", g.regroupRadius);
                g.regroupTime = groupReader.Number("regroupTime", g.regroupTime);
                g.scoutLead = groupReader.Number("scoutLead", g.scoutLead);
                g.flankDistance = groupReader.Number("flankDistance", g.flankDistance);
                g.fallBackLosses = groupReader.Number("fallBackLosses", g.fallBackLosses);
                g.fallBackRadius = groupReader.Number("fallBackRadius", g.fallBackRadius);
                for (const float value : { g.shareRadius, g.formationSpacing, g.catchUpDistance, g.waitForDistance, g.arriveRadius, g.homeWait,
                                           g.stopWait, g.stopRadius, g.regroupRadius, g.regroupTime, g.scoutLead, g.flankDistance,
                                           g.fallBackLosses, g.fallBackRadius })
                {
                    if (!context.Failed() && value < 0.0f)
                    {
                        context.Fail("group", "its distances and times must not be negative");
                    }
                }
            }
            if (const Json* carried = reader.Find("carried"))
            {
                definitions.carried = ReadCarried(*carried, "carried", context);
            }
            definitions.stalker.perception = definitions.perception;
            if (const Json* stalker = reader.Find("stalker"))
            {
                definitions.stalker = ReadStalker(*stalker, "stalker", context, definitions.perception);
            }
        }
        if (context.Failed())
        {
            return std::nullopt;
        }
        return definitions;
    }

    std::optional<EnemyDefinitions> LoadEnemyDefinitions(const std::filesystem::path& dataRoot, std::string_view file,
                                                         LoadMessages& messages)
    {
        const std::optional<std::string> text = ReadFile(dataRoot / file);
        if (!text)
        {
            messages.error = std::string(file) + ": could not be read";
            return std::nullopt;
        }
        return ParseEnemyDefinitions(*text, file, messages);
    }
}
