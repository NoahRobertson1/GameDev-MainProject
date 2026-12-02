#include "ai/Behaviour.h"

#include "ai/Groups.h"
#include "ai/Perception.h"
#include "combat/Firearms.h"
#include "core/Log.h"
#include "health/BodyHealth.h"
#include "items/Items.h"
#include "navigation/NavAgent.h"
#include "navigation/NavGrid.h"
#include "world/World.h"
#include "world/WorldQuery.h"

#include <raymath.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace game
{
    namespace
    {
        constexpr float Pi = 3.14159265359f;
        constexpr float TwoPi = 2.0f * Pi;
        constexpr Vector3 Up{ 0.0f, 1.0f, 0.0f };
        constexpr float CrouchedEye = 1.0f;   // Heights for judging cover (metres above the feet)
        constexpr float StandingEye = 1.6f;
        constexpr float ThreatEye = 1.5f;
        constexpr float PlayerChest = 0.65f;  // Share of the player's height aimed at
        constexpr float FirstShotAfter = 0.4f; // Seconds aiming (after reacting) before it will fire at all
        constexpr float RecoilLoss = 0.7f;    // Seconds of settled aim a shot's recoil costs
        constexpr float LostInOpen = 1.5f;    // Seconds without seeing the player, standing in the open, before it takes cover
        constexpr float GiveUpOnCover = 15.0f; // Seconds running to cover before it settles where it is
        constexpr float FallBackFor = 90.0f;   // ...and running home, its group having fallen back

        float NextRandom(std::uint32_t& state)
        {
            state ^= state << 13;
            state ^= state >> 17;
            state ^= state << 5;
            return static_cast<float>(state >> 8) / static_cast<float>(1u << 24);
        }

        float Flat(Vector3 a, Vector3 b)
        {
            return Vector2Distance({ a.x, a.z }, { b.x, b.z });
        }

        // Whether something solid is between two points.
        bool Blocked(const WorldQuery& query, Vector3 from, Vector3 to)
        {
            const Vector3 ray = Vector3Subtract(to, from);
            const float length = Vector3Length(ray);
            return length > 0.1f && query.Raycast(from, ray, length - 0.1f).has_value();
        }

        // Turns the body towards `target` at the scavenger's turning speed.
        void Face(CharacterBody& body, Vector3 position, Vector3 target, float turnSpeed, float deltaSeconds)
        {
            if (Flat(position, target) < 0.3f)
            {
                return;
            }
            const float facing = std::atan2(target.x - position.x, target.z - position.z);
            const float turn = std::remainder(facing - body.yaw, TwoPi);
            const float most = turnSpeed * deltaSeconds;
            body.yaw = std::remainder(body.yaw + std::clamp(turn, -most, most), TwoPi);
        }

        // `direction` turned a random way by up to `error` radians.
        Vector3 Scatter(Vector3 direction, float error, std::uint32_t& random)
        {
            const Vector3 side = Vector3Normalize(Vector3CrossProduct(direction, Up));
            const Vector3 up = Vector3CrossProduct(side, direction);
            const float angle = error * std::sqrt(NextRandom(random));
            const float around = NextRandom(random) * TwoPi;
            return Vector3Normalize(Vector3Add(direction, Vector3Add(Vector3Scale(side, std::tan(angle) * std::cos(around)),
                                                                     Vector3Scale(up, std::tan(angle) * std::sin(around)))));
        }

        // Its rifle falls where it died, lying on its side, with the rounds still in it: there to be taken.
        void DropRifle(World& world, EntityID entity)
        {
            const Transform* transform = world.Transforms().Get(entity);
            const CharacterBody* body = world.Characters().Get(entity);
            if (transform == nullptr)
            {
                return;
            }
            const float yaw = body != nullptr ? body->yaw + 0.8f : 0.0f;
            const Vector3 at{ transform->position.x + std::sin(yaw) * 0.6f, transform->position.y,
                              transform->position.z + std::cos(yaw) * 0.6f };
            if (LayDownWeapon(world, entity, at, yaw) != InvalidEntity)
            {
                world.EmitSound("rifle_drop", at);
            }
        }

        struct Context
        {
            World& world;
            const NavGrid& grid;
            const WorldQuery& query;
            EntityID entity;
            Brain& brain;
            Perception& perception;
            NavAgent& agent;
            CharacterBody& body;
            Vector3 position;
            float deltaSeconds;
        };

        std::string_view StateName(BrainState state)
        {
            switch (state)
            {
            case BrainState::Calm: return "calm";
            case BrainState::Investigate: return "investigating";
            case BrainState::Engage: return "fighting";
            case BrainState::ToCover: return "taking cover";
            case BrainState::InCover: return "in cover";
            case BrainState::Search: return "searching";
            case BrainState::FallBack: return "falling back";
            case BrainState::Dead: return "dead";
            }
            return "?";
        }

        // `point`, or if that is further than it will go from where it was disturbed, as far that way as it will.
        Vector3 Leashed(const Context& c, Vector3 point)
        {
            const float limit = c.brain.definition.chaseRadius;
            const Vector3 anchor = c.brain.anchor;
            const float distance = Flat(point, anchor);
            if (distance <= limit)
            {
                return point;
            }
            const float share = limit / distance;
            const Vector3 pulled{ anchor.x + (point.x - anchor.x) * share, point.y, anchor.z + (point.z - anchor.z) * share };
            const int cell = c.grid.NearestWalkable(pulled, 5.0f);
            return cell >= 0 ? c.grid.CellCentre(cell) : pulled;
        }

        // Says a line (shouted, heard from where it stands), if it is that kind and has not just spoken
        // (seeing the player, pain and a kill come out regardless).
        void Say(Context& c, VoiceLine line)
        {
            Brain& brain = c.brain;
            const VoiceDefinition& voice = brain.definition.voice;
            const bool urgent = line == VoiceLine::Spotted || line == VoiceLine::Hurt || line == VoiceLine::Dying ||
                                line == VoiceLine::Killed;
            if (brain.voice.empty() || (brain.quietFor > 0.0f && !urgent) ||
                NextRandom(brain.randomState) >= voice.chance[static_cast<std::size_t>(line)])
            {
                return;
            }
            const std::string name = "voice_" + brain.voice + "_" + std::string(VoiceLineNames[static_cast<std::size_t>(line)]);
            c.world.EmitSound(name, EyeOf(c.world, c.entity));
            brain.quietFor = voice.quietTime;
        }

        void Enter(Context& c, BrainState state)
        {
            Brain& brain = c.brain;
            const BrainState from = brain.state;
            Log::Debug("Scavenger {}: {}", c.entity, StateName(state));
            brain.state = state;
            brain.stateTime = 0.0f;
            brain.pause = 0.0f;
            brain.peeking = false;
            c.agent.hold = false;
            if (from == BrainState::Calm && state != BrainState::Calm && state != BrainState::Dead)
            {
                brain.anchor = c.position; // Disturbed here
            }
            switch (state)
            {
            case BrainState::Calm:
                // Back to its patrol (from the nearest point), or to wandering.
                brain.flanked = false;
                brain.fellBack = false;
                c.agent.route = brain.route;
                c.agent.running = false;
                c.agent.crouched = false;
                c.agent.hasDestination = false;
                c.agent.path.clear();
                c.agent.pauseLeft = 1.0f;
                if (!brain.route.empty())
                {
                    std::size_t nearest = 0;
                    for (std::size_t i = 1; i < brain.route.size(); ++i)
                    {
                        if (Flat(brain.route[i], c.position) < Flat(brain.route[nearest], c.position))
                        {
                            nearest = i;
                        }
                    }
                    c.agent.routeIndex = nearest;
                }
                break;
            case BrainState::Investigate:
                SendTo(c.world, c.entity, Leashed(c, c.perception.known.position), false);
                brain.pause = brain.definition.investigateLook;
                break;
            case BrainState::Engage:
                brain.aim = 0.0f;
                brain.shotsInOpen = 0;
                break;
            case BrainState::ToCover:
            {
                const float radius = brain.definition.coverRadius * (brain.retreating ? 1.6f : 1.0f);
                // A flanker, once in each fight, goes for cover off to one side of them instead of the nearest.
                Vector3 coverFrom = c.position;
                if (RoleOf(c.world, c.entity) == GroupRole::Flanker && !brain.flanked && !brain.retreating)
                {
                    brain.flanked = true;
                    const Vector3 side = FlankPoint(c.world, c.entity, c.perception.known.position);
                    if (const int cell = c.grid.NearestWalkable(side, 6.0f); cell >= 0)
                    {
                        coverFrom = c.grid.CellCentre(cell);
                    }
                }
                if (const std::optional<CoverSpot> cover = FindCover(c.grid, c.query, coverFrom, c.perception.known.position, radius,
                                                                     brain.definition.coverMinDistance, brain.lastCover,
                                                                     brain.retreating))
                {
                    brain.cover = cover->hide;
                    brain.peekFrom = cover->peek;
                    brain.canPeek = cover->canPeek;
                    SendTo(c.world, c.entity, cover->hide, true);
                }
                else if (c.perception.seesTarget)
                {
                    Enter(c, BrainState::Engage); // Nowhere to hide from them: it fights on where it stands
                }
                else
                {
                    // Nowhere better: it gets down where it is.
                    brain.cover = c.position;
                    brain.peekFrom = c.position;
                    brain.canPeek = true;
                    c.agent.hasDestination = false;
                    c.agent.path.clear();
                }
                break;
            }
            case BrainState::InCover:
                brain.peeks = 0;
                brain.pause = brain.definition.hideTime;
                brain.shotsInOpen = 0;
                c.agent.hasDestination = false;
                c.agent.path.clear();
                break;
            case BrainState::Search:
            {
                // Where they are expected to have got to (on the way they were
                // seen going), then round about it: wider the less sure it is.
                const double now = c.world.GetSimulationTime();
                const Vector3 expected = Leashed(c, Expected(c.perception.known, c.perception.definition, now));
                const float unsure = Uncertainty(c.perception.known, c.perception.definition, now);
                const float radius = std::clamp(unsure, brain.definition.searchRadius, brain.definition.searchRadius * 3.0f);
                brain.searchPoints.clear();
                for (int i = 0; i < brain.definition.searchPoints; ++i)
                {
                    const float angle = NextRandom(brain.randomState) * TwoPi;
                    const float distance = radius * (0.4f + 0.6f * NextRandom(brain.randomState));
                    const Vector3 near{ expected.x + std::cos(angle) * distance, expected.y, expected.z + std::sin(angle) * distance };
                    const int cell = c.grid.NearestWalkable(near, 3.0f);
                    if (cell >= 0)
                    {
                        brain.searchPoints.push_back(Leashed(c, c.grid.CellCentre(cell)));
                    }
                }
                if (const int cell = c.grid.NearestWalkable(expected, 3.0f); cell >= 0)
                {
                    brain.searchPoints.insert(brain.searchPoints.begin(), c.grid.CellCentre(cell));
                }
                else
                {
                    brain.searchPoints.insert(brain.searchPoints.begin(), expected);
                }
                brain.searchStarted = false;
                std::reverse(brain.searchPoints.begin(), brain.searchPoints.end()); // Taken from the back
                break;
            }
            case BrainState::FallBack:
            {
                // Home, to cover there from where they are thought to be (each to its own side of home).
                const Group* group = GroupOf(c.world, c.entity);
                Vector3 home = group != nullptr ? group->home : brain.home;
                const float angle = static_cast<float>(c.entity) * 2.4f;
                if (const int cell = c.grid.NearestWalkable({ home.x + std::cos(angle) * 4.0f, home.y, home.z + std::sin(angle) * 4.0f }, 5.0f);
                    cell >= 0)
                {
                    home = c.grid.CellCentre(cell);
                }
                brain.cover = home;
                brain.peekFrom = home;
                brain.canPeek = true;
                if (const std::optional<CoverSpot> cover = FindCover(c.grid, c.query, home, c.perception.known.position, brain.definition.coverRadius,
                                                                     brain.definition.coverMinDistance, std::nullopt, false))
                {
                    brain.cover = cover->hide;
                    brain.peekFrom = cover->peek;
                    brain.canPeek = cover->canPeek;
                }
                brain.lastCover.reset();
                SendTo(c.world, c.entity, brain.cover, true);
                break;
            }
            case BrainState::Dead:
                c.agent.hasDestination = false;
                c.agent.route.clear();
                c.agent.path.clear();
                break;
            }

            // What it says about it (unless it has already moved on: no cover, so it fights on).
            if (brain.state != state)
            {
                return;
            }
            switch (state)
            {
            case BrainState::Investigate:
                Say(c, VoiceLine::Suspicious);
                break;
            case BrainState::Engage:
                if (from == BrainState::Calm || from == BrainState::Investigate || from == BrainState::Search)
                {
                    Say(c, VoiceLine::Spotted);
                }
                break;
            case BrainState::ToCover:
                if (from == BrainState::InCover || from == BrainState::Engage)
                {
                    Say(c, VoiceLine::Moving);
                }
                break;
            case BrainState::FallBack:
                Say(c, VoiceLine::Moving);
                break;
            case BrainState::Search:
                Say(c, VoiceLine::Searching);
                break;
            case BrainState::Calm:
                if (from == BrainState::Investigate || from == BrainState::InCover || from == BrainState::ToCover ||
                    from == BrainState::Search)
                {
                    Say(c, VoiceLine::GivingUp);
                }
                break;
            case BrainState::Dead:
                if (const BodyHealth* health = c.world.BodyHealths().Get(c.entity); health == nullptr || health->fatalPart != BodyPart::Head)
                {
                    Say(c, VoiceLine::Dying); // Not a word from a shot through the head
                }
                break;
            default:
                break;
            }
        }

        // Aiming at the player it sees: its aim settles, then it fires when the rifle is ready.
        void Shoot(Context& c, Firearm& firearm, Vector3 target, bool& wantFire)
        {
            Brain& brain = c.brain;
            const BehaviourDefinition& behaviour = brain.definition;
            brain.aim += c.deltaSeconds;
            const float settled = brain.aim - behaviour.reactionTime;
            const Vector3 eye = EyeOf(c.world, c.entity);
            if (settled < FirstShotAfter || firearm.action != FirearmAction::Ready || !firearm.chambered ||
                Vector3Distance(eye, target) > behaviour.engageRange)
            {
                return;
            }
            // Facing the target closely enough to have it in the sights.
            const float facing = std::atan2(target.x - c.position.x, target.z - c.position.z);
            if (std::fabs(std::remainder(facing - c.body.yaw, TwoPi)) > 0.15f)
            {
                return;
            }
            wantFire = true;
        }
    }

    std::optional<Vector3> FindPeekSpot(const NavGrid& grid, const WorldQuery& query, Vector3 hide, Vector3 threat)
    {
        const Vector3 threatEye{ threat.x, threat.y + ThreatEye, threat.z };
        const auto sees = [&](Vector3 point) { return !Blocked(query, threatEye, { point.x, point.y + StandingEye, point.z }); };
        if (sees(hide))
        {
            return hide;
        }
        // A step or two aside: round the corner, or past the end of what it hides behind.
        constexpr int Directions = 12;
        for (const float step : { 0.8f, 1.4f, 2.0f })
        {
            for (int d = 0; d < Directions; ++d)
            {
                const float angle = TwoPi * static_cast<float>(d) / static_cast<float>(Directions);
                const int cell = grid.NearestWalkable({ hide.x + std::cos(angle) * step, hide.y, hide.z + std::sin(angle) * step }, 0.3f);
                if (cell < 0)
                {
                    continue;
                }
                const Vector3 point = grid.CellCentre(cell);
                if (std::fabs(point.y - hide.y) < 0.5f && grid.StraightWalk(grid.CellAt(hide.x, hide.z), cell) && sees(point))
                {
                    return point;
                }
            }
        }
        return std::nullopt;
    }

    std::optional<CoverSpot> FindCover(const NavGrid& grid, const WorldQuery& query, Vector3 from, Vector3 threat, float radius,
                                       float coverMinDistance, std::optional<Vector3> avoid, bool preferFar)
    {
        const Vector3 threatEye{ threat.x, threat.y + ThreatEye, threat.z };
        struct Candidate
        {
            Vector3 point;
            float score;
        };
        std::vector<Candidate> candidates;
        constexpr int Directions = 16;
        for (float ring = 2.0f; ring <= radius + 0.01f; ring += std::max(2.0f, radius / 6.0f))
        {
            for (int d = 0; d < Directions; ++d)
            {
                const float angle = TwoPi * static_cast<float>(d) / static_cast<float>(Directions);
                const Vector3 probe{ from.x + std::cos(angle) * ring, from.y, from.z + std::sin(angle) * ring };
                const int cell = grid.NearestWalkable(probe, 1.0f);
                if (cell < 0)
                {
                    continue;
                }
                const Vector3 point = grid.CellCentre(cell);
                const float fromThreat = Flat(point, threat);
                if (fromThreat < coverMinDistance || (avoid && Flat(point, *avoid) < 2.0f))
                {
                    continue;
                }
                // Hidden crouched: the threat cannot see its head, nor a little to either side of it.
                const Vector3 across = Vector3Scale(Vector3Normalize(Vector3CrossProduct(Vector3Subtract(point, threat), Up)), 0.25f);
                const Vector3 head{ point.x, point.y + CrouchedEye, point.z };
                if (!Blocked(query, threatEye, head) || !Blocked(query, threatEye, Vector3Add(head, across)) ||
                    !Blocked(query, threatEye, Vector3Subtract(head, across)))
                {
                    continue;
                }
                float score = Flat(point, from);
                if (preferFar)
                {
                    score -= fromThreat * 1.5f;
                }
                else if (fromThreat < Flat(from, threat) - 1.0f)
                {
                    score += 4.0f; // Not towards the threat
                }
                candidates.push_back({ point, score });
            }
        }
        std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) { return a.score < b.score; });

        // The best that can be reached, preferably with somewhere to look out from.
        std::optional<CoverSpot> fallback;
        int reachable = 0;
        for (std::size_t i = 0; i < candidates.size() && reachable < 6; ++i)
        {
            const std::optional<std::vector<Vector3>> path = grid.FindPath(from, candidates[i].point);
            if (!path)
            {
                continue;
            }
            ++reachable;
            CoverSpot spot;
            spot.hide = path->back();
            spot.peek = spot.hide;
            if (const std::optional<Vector3> peek = FindPeekSpot(grid, query, spot.hide, threat))
            {
                spot.peek = *peek;
                spot.canPeek = true;
                return spot;
            }
            if (!fallback)
            {
                fallback = spot;
            }
        }
        return fallback;
    }

    void PrepareScavengers(World& world, const EnemyDefinitions& enemies, const FirearmDefinition& rifle)
    {
        const std::vector<std::string>& voices = enemies.behaviour.voice.voices;
        std::size_t speaker = 0;
        world.Brains().ForEach([&](EntityID entity, Brain& brain) {
            brain.definition = enemies.behaviour;
            if (const GroupMember* member = world.GroupMembers().Get(entity))
            {
                if (Group* group = world.Groups().Get(member->group))
                {
                    group->definition = enemies.group;
                    group->waitLeft = enemies.group.homeWait; // At home to begin with
                }
            }
            brain.voice = voices.empty() ? std::string() : voices[speaker++ % voices.size()];
            Perception perception;
            perception.definition = enemies.perception;
            perception.nextLook = enemies.perception.updateInterval * static_cast<float>(entity % 10) / 10.0f;
            world.Perceptions().Set(entity, perception);
            Firearm firearm = MakeFirearm(rifle, enemies.behaviour.reserveRounds);
            firearm.randomState = (0x85EBCA6Bu ^ (static_cast<std::uint32_t>(entity) * 2246822519u)) | 1u;
            world.Firearms().Set(entity, firearm);
        });
    }

    bool PlayerHunted(const World& world)
    {
        bool hunted = false;
        world.Brains().ForEach([&](EntityID entity, const Brain& brain) {
            const BodyHealth* health = world.BodyHealths().Get(entity);
            if (brain.state == BrainState::Dead || (health != nullptr && health->dead))
            {
                return;
            }
            const Perception* perception = world.Perceptions().Get(entity);
            hunted = hunted || brain.state != BrainState::Calm || (perception != nullptr && perception->level == Awareness::Alert);
        });
        return hunted;
    }

    void UpdateBehaviour(World& world, const NavGrid& grid, const WorldQuery& query, float deltaSeconds)
    {
        const EntityID player = world.FindPlayer();
        const Transform* playerTransform = player != InvalidEntity ? world.Transforms().Get(player) : nullptr;
        const PlayerController* controller = player != InvalidEntity ? world.Players().Get(player) : nullptr;
        const BodyHealth* playerHealth = player != InvalidEntity ? world.BodyHealths().Get(player) : nullptr;

        std::vector<EntityID> scavengers;
        world.Brains().ForEach([&](EntityID entity, const Brain&) { scavengers.push_back(entity); });
        for (const EntityID entity : scavengers)
        {
            Brain* brainPointer = world.Brains().Get(entity);
            Perception* perception = world.Perceptions().Get(entity);
            NavAgent* agent = world.NavAgents().Get(entity);
            CharacterBody* body = world.Characters().Get(entity);
            Transform* transform = world.Transforms().Get(entity);
            if (brainPointer == nullptr || perception == nullptr || agent == nullptr || body == nullptr || transform == nullptr)
            {
                continue;
            }
            Brain& brain = *brainPointer;
            Context c{ world, grid, query, entity, brain, *perception, *agent, *body, transform->position, deltaSeconds };
            const BehaviourDefinition& behaviour = brain.definition;
            const BodyHealth* health = world.BodyHealths().Get(entity);

            if ((health != nullptr && health->dead) || world.Ragdolls().Has(entity))
            {
                if (brain.state != BrainState::Dead)
                {
                    Enter(c, BrainState::Dead);
                    DropRifle(world, entity);
                }
                continue;
            }
            if (brain.state == BrainState::Dead)
            {
                Enter(c, BrainState::Calm); // Brought back (a test character)
            }
            brain.stateTime += deltaSeconds;
            brain.quietFor = std::max(0.0f, brain.quietFor - deltaSeconds);

            const bool alert = perception->level == Awareness::Alert && perception->knowsWhere;
            const bool sees = perception->seesTarget && alert && playerTransform != nullptr;
            brain.sinceSeen = sees ? 0.0f : brain.sinceSeen + deltaSeconds;
            bool hit = false;
            if (health != nullptr && health->hits != brain.hitsTaken)
            {
                brain.hitsTaken = health->hits;
                hit = true;
                Say(c, VoiceLine::Hurt);
            }
            if (playerHealth != nullptr && playerHealth->dead && playerHealth->lastAttacker == entity && !brain.boasted)
            {
                brain.boasted = true;
                Say(c, VoiceLine::Killed);
            }
            if (health != nullptr && TotalHealth(*health) < TotalMaximumHealth(*health) * behaviour.retreatHealth)
            {
                brain.retreating = true;
            }
            if (const Firearm* rifle = world.Firearms().Get(entity);
                rifle != nullptr && !rifle->chambered && rifle->magazine == 0 && rifle->reserve == 0 && rifle->action == FirearmAction::Ready)
            {
                brain.retreating = true; // Nothing left to shoot
            }

            // What it aims at: the player's chest when it sees them, otherwise where it thinks they are.
            Vector3 target = perception->known.position;
            target.y += 1.2f;
            if (sees && controller != nullptr)
            {
                const float height = 1.8f - 0.6f * controller->crouchBlend;
                target = { playerTransform->position.x, playerTransform->position.y + height * PlayerChest, playerTransform->position.z };
            }

            Firearm* firearm = world.Firearms().Get(entity);
            const bool outOfRounds = firearm != nullptr && !firearm->chambered && firearm->action == FirearmAction::Ready;
            const bool underFire = perception->shotAtTime >= 0.0 &&
                                   world.GetSimulationTime() - perception->shotAtTime < behaviour.underFireTime;
            bool aiming = false;
            bool wantFire = false;
            bool wantReload = false;
            const float turnSpeed = perception->definition.turnSpeed;

            // Its group has lost too many and fallen back: away from home, it breaks off and runs back there
            // (once in a fight); at home it holds, and does not go out looking.
            const Group* own = GroupOf(world, entity);
            const bool holding = own != nullptr && own->fallenBack;
            if (holding && alert && !brain.fellBack &&
                (brain.state == BrainState::Engage || brain.state == BrainState::ToCover || brain.state == BrainState::InCover ||
                 brain.state == BrainState::Search) &&
                Flat(c.position, own->home) > own->definition.fallBackRadius)
            {
                brain.fellBack = true;
                Enter(c, BrainState::FallBack);
            }

            switch (brain.state)
            {
            case BrainState::Calm:
            {
                if (alert)
                {
                    brain.sinceSeen = 0.0f; // Just found out: it gives them a while to show themselves
                    Enter(c, sees ? BrainState::Engage : BrainState::ToCover);
                    break;
                }
                if (perception->level == Awareness::Suspicious && perception->knowsWhere)
                {
                    if (perception->known.kind == InformationSource::Told && LeavesItToTheScout(world, entity))
                    {
                        // Only told of it, and the scout is going to look: it stops and watches that way.
                        agent->hold = true;
                        agent->hasDestination = false;
                        agent->path.clear();
                        Face(*body, c.position, perception->known.position, turnSpeed, deltaSeconds);
                        break;
                    }
                    Enter(c, BrainState::Investigate);
                    break;
                }
                // With its group: going where the group goes, and staying round where it has stopped.
                if (const Group* group = GroupOf(world, entity); group != nullptr && IsLiving(world, group->leader))
                {
                    const bool moving = group->state == GroupState::Traveling || group->state == GroupState::Regrouping;
                    const bool atHome = group->routeIndex == 0;
                    if (moving)
                    {
                        // To its place: the leader ahead, the others in a column behind (running if left behind).
                        bool wait = false;
                        const Vector3 place = PlaceInGroup(world, entity, wait);
                        agent->route.clear();
                        agent->hold = wait;
                        if (wait)
                        {
                            agent->hasDestination = false; // Standing till the others are up: nowhere to go meanwhile
                            agent->path.clear();
                        }
                        const float away = Flat(place, c.position);
                        const bool leads = group->leader == entity;
                        if (!wait && away > (leads ? 1.0f : 2.0f) && (!agent->hasDestination || Flat(agent->destination, place) > 2.5f))
                        {
                            if (const int cell = grid.NearestWalkable(place, 5.0f); cell >= 0)
                            {
                                SendTo(world, entity, grid.CellCentre(cell), !leads && away > group->definition.catchUpDistance);
                            }
                        }
                        break;
                    }
                    agent->hold = false;
                    if (atHome && !brain.route.empty())
                    {
                        if (agent->route.empty())
                        {
                            Enter(c, BrainState::Calm); // Home again: back to its own patrol
                        }
                    }
                    else
                    {
                        agent->route.clear(); // Stopped somewhere on the way: it wanders round there
                    }
                    brain.home = group->objective;
                }
                const bool stopped = agent->route.empty() && !brain.route.empty(); // On the group's round, away from its own patrol
                const Group* with = GroupOf(world, entity);
                const float wander = with != nullptr && with->routeIndex != 0 ? with->definition.stopRadius : behaviour.wanderRadius;
                if ((brain.route.empty() || stopped) && !agent->hasDestination)
                {
                    // Wandering: somewhere else round home, after a pause.
                    brain.pause -= deltaSeconds;
                    if (brain.pause <= 0.0f)
                    {
                        const float angle = NextRandom(brain.randomState) * TwoPi;
                        const float distance = wander * std::sqrt(NextRandom(brain.randomState));
                        const int cell = grid.NearestWalkable({ brain.home.x + std::cos(angle) * distance, brain.home.y,
                                                                brain.home.z + std::sin(angle) * distance }, 3.0f);
                        if (cell >= 0)
                        {
                            SendTo(world, entity, grid.CellCentre(cell), false);
                        }
                        brain.pause = behaviour.wanderPause * (0.6f + 0.8f * NextRandom(brain.randomState));
                    }
                }
                break;
            }

            case BrainState::Investigate:
                if (alert)
                {
                    brain.sinceSeen = 0.0f;
                    Enter(c, sees ? BrainState::Engage : BrainState::ToCover);
                    break;
                }
                if (const Vector3 look = Leashed(c, perception->known.position); agent->hasDestination && Flat(agent->destination, look) > 3.0f)
                {
                    SendTo(world, entity, look, false); // Heard something else
                }
                if (!agent->hasDestination)
                {
                    // There: looking round.
                    body->yaw = std::remainder(body->yaw + 0.9f * deltaSeconds * (std::fmod(brain.stateTime, 4.0f) < 2.0f ? 1.0f : -1.0f), TwoPi);
                    brain.pause -= deltaSeconds;
                    if (brain.pause <= 0.0f)
                    {
                        Enter(c, BrainState::Calm);
                    }
                }
                break;

            case BrainState::Engage:
                agent->hold = true;
                agent->crouched = false;
                aiming = true;
                Face(*body, c.position, target, turnSpeed, deltaSeconds);
                if (sees && firearm != nullptr)
                {
                    Shoot(c, *firearm, target, wantFire);
                }
                if ((brain.shotsInOpen >= behaviour.shotsBeforeCover && underFire) || hit || brain.retreating ||
                    brain.sinceSeen > LostInOpen || (outOfRounds && brain.stateTime > 1.0f))
                {
                    brain.lastCover.reset();
                    Enter(c, BrainState::ToCover);
                }
                else if (outOfRounds && firearm != nullptr && firearm->reserve > 0)
                {
                    wantReload = true; // Nowhere to go (it has just come from looking): reloads where it stands
                    Say(c, VoiceLine::Reloading);
                }
                else if (!alert)
                {
                    Enter(c, BrainState::Calm);
                }
                break;

            case BrainState::ToCover:
                agent->crouched = false;
                if (!agent->hasDestination || brain.stateTime > GiveUpOnCover)
                {
                    Enter(c, BrainState::InCover);
                }
                break;

            case BrainState::InCover:
            {
                // Stepping out to look, or back in to hide, it walks (standing); otherwise it keeps still.
                const bool moving = agent->hasDestination;
                agent->hold = !moving;
                if (!moving)
                {
                    Face(*body, c.position, target, turnSpeed, deltaSeconds);
                }
                if (!brain.peeking)
                {
                    agent->crouched = !moving;
                    // Reload while hidden.
                    if (!moving && firearm != nullptr && firearm->action == FirearmAction::Ready && firearm->reserve > 0 &&
                        RoomInMagazine(*firearm) > 0)
                    {
                        wantReload = true;
                        if (firearm->magazine == 0)
                        {
                            Say(c, VoiceLine::Reloading); // Topping up a magazine with rounds still in it goes unsaid
                        }
                    }
                    // Seen while hidden: the cover is no good.
                    if (!moving && sees && brain.stateTime > 1.0f)
                    {
                        brain.lastCover = brain.cover;
                        Enter(c, BrainState::ToCover);
                        break;
                    }
                    const bool busy = moving || (firearm != nullptr && firearm->action != FirearmAction::Ready);
                    brain.pause -= moving ? 0.0f : deltaSeconds;
                    if (brain.pause <= 0.0f && !busy)
                    {
                        ++brain.peeks;
                        if (brain.canPeek && !brain.retreating)
                        {
                            // Up to look (and shoot), from here or a step aside.
                            brain.peeking = true;
                            brain.pause = behaviour.peekTime;
                            brain.aim = behaviour.reactionTime; // It knows where to look
                            if (Flat(c.position, brain.peekFrom) > 0.3f)
                            {
                                SendTo(world, entity, brain.peekFrom, false);
                            }
                        }
                        else
                        {
                            // Nothing to be seen from here: it waits, then moves on (unless hiding from its wounds).
                            brain.pause = behaviour.hideTime;
                            if (!brain.retreating && brain.peeks >= behaviour.peeksBeforeMoving)
                            {
                                brain.lastCover = brain.cover;
                                Enter(c, BrainState::ToCover);
                                break;
                            }
                        }
                    }
                }
                else
                {
                    agent->crouched = false;
                    aiming = true;
                    if (!moving)
                    {
                        if (sees && firearm != nullptr)
                        {
                            Shoot(c, *firearm, target, wantFire);
                        }
                        brain.pause -= deltaSeconds;
                    }
                    if (brain.pause <= 0.0f || hit)
                    {
                        // Back down into hiding (or on to other cover after a few looks).
                        brain.peeking = false;
                        brain.pause = behaviour.hideTime;
                        if (brain.peeks >= behaviour.peeksBeforeMoving)
                        {
                            brain.lastCover = brain.cover;
                            Enter(c, BrainState::ToCover);
                            break;
                        }
                        if (Flat(c.position, brain.cover) > 0.3f)
                        {
                            SendTo(world, entity, brain.cover, false);
                        }
                    }
                }
                if (brain.sinceSeen > behaviour.lostSightTime && !brain.retreating && !holding)
                {
                    Enter(c, BrainState::Search);
                }
                else if (!alert)
                {
                    Enter(c, BrainState::Calm);
                }
                break;
            }

            case BrainState::Search:
                if (sees)
                {
                    Enter(c, BrainState::Engage);
                    break;
                }
                if (hit)
                {
                    Enter(c, BrainState::ToCover); // Shot at by someone it cannot see
                    break;
                }
                if (!alert)
                {
                    Enter(c, BrainState::Calm);
                    break;
                }
                aiming = !agent->hasDestination; // Rifle up while looking round
                if (!agent->hasDestination)
                {
                    brain.pause -= deltaSeconds;
                    body->yaw = std::remainder(body->yaw + 0.8f * deltaSeconds * (std::fmod(brain.stateTime, 3.0f) < 1.5f ? 1.0f : -1.0f), TwoPi);
                    if (brain.pause <= 0.0f)
                    {
                        if (brain.searchPoints.empty())
                        {
                            Enter(c, BrainState::Calm);
                            break;
                        }
                        // Running to where they were last seen, then walking round about.
                        const Vector3 next = brain.searchPoints.back();
                        SendTo(world, entity, next, !std::exchange(brain.searchStarted, true));
                        brain.searchPoints.pop_back();
                        brain.pause = behaviour.searchLook;
                    }
                }
                break;

            case BrainState::FallBack:
                agent->crouched = false;
                if (!alert)
                {
                    Enter(c, BrainState::Calm);
                }
                else if (!agent->hasDestination || brain.stateTime > FallBackFor)
                {
                    Enter(c, BrainState::InCover); // Home (or as near as it got)
                }
                break;

            case BrainState::Dead:
                break;
            }

            // Hold the rifle up while aiming (standing: its own clip), the upper body bent towards the target.
            body->animator.aiming = aiming && !agent->crouched;
            if (aiming)
            {
                const Vector3 eye = EyeOf(world, entity);
                body->aimPitch = std::atan2(target.y - eye.y, std::max(Flat(eye, target), 0.5f));
            }

            // The rifle: fired, reloaded, its bolt worked (its sounds heard where it stands).
            if (firearm != nullptr)
            {
                const Vector3 eye = EyeOf(world, entity);
                Vector3 look = Vector3Normalize(Vector3Subtract(target, eye));
                if (wantFire && sees && controller != nullptr)
                {
                    // Leading a moving target by where it will be when the bullet gets there, give or take.
                    const float flight = Vector3Distance(eye, target) / std::max(firearm->definition.muzzleVelocity, 1.0f);
                    const float lead = flight - behaviour.trackingLag * NextRandom(brain.randomState);
                    look = Vector3Normalize(Vector3Subtract(Vector3Add(target, Vector3Scale(controller->velocity, lead)), eye));
                }
                if (wantFire)
                {
                    const float settled = std::clamp((brain.aim - behaviour.reactionTime) / behaviour.aimTime, 0.0f, 1.0f);
                    const float fogged = behaviour.fogAimError * (1.0f - std::clamp(c.perception.clarity, 0.0f, 1.0f)); // A faint figure is hard to hit
                    look = Scatter(look, behaviour.aimErrorStart + (behaviour.aimErrorEnd - behaviour.aimErrorStart) * settled + fogged,
                                   brain.randomState);
                }
                FirearmCommand command;
                command.fire = wantFire;
                command.reload = wantReload;
                command.aim = aiming;
                FirearmHolder pose;
                pose.eye = eye;
                pose.look = look;
                pose.right = Vector3Normalize(Vector3CrossProduct(look, Up));
                pose.feet = transform->position;
                pose.velocity = agent->velocity;
                pose.movement = std::hypot(agent->velocity.x, agent->velocity.z) / 2.6f;
                pose.caseExit = Vector3Add(Vector3Add(eye, Vector3Scale(pose.right, 0.08f)), Vector3Add(Vector3Scale(look, 0.25f), { 0.0f, -0.12f, 0.0f }));
                pose.attached = false;
                UpdateFirearm(world, entity, command, pose, deltaSeconds);
                firearm = world.Firearms().Get(entity);
                if (firearm != nullptr && firearm->shotsFired != brain.shotsFired)
                {
                    brain.shotsFired = firearm->shotsFired;
                    ++brain.shotsInOpen;
                    brain.aim = std::max(behaviour.reactionTime, brain.aim - RecoilLoss);
                }
            }
        }
    }
}
