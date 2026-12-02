#include "core/Application.h"
#include "core/AssetPaths.h"
#include "core/Log.h"
#include "health/BodyHealth.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdlib>
#include <cstdint>
#include <exception>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace
{
    constexpr const char* LogFilePath = "logs/game.log";

    void PrintUsage()
    {
        std::cout << "Usage: game [--skip-menu] [--uncapped] [--quit-after-frames N] [--region FILE]\n"
                     "  --skip-menu             Start in the world instead of on the main menu\n"
                     "  --region FILE           Region to play, relative to data/ (default regions/sample_region/region.json)\n"
                     "  --view X,Y,Z,YAW,PITCH  Development: start with the fly camera here (degrees; yaw 0 looks north, -Z)\n"
                     "  --screenshot FILE       Development: save the last frame (with --quit-after-frames) as a PNG\n"
                     "  --screenshot-frames F1,F2,...\n"
                     "                          Development: with --screenshot, also save these frames (FILE_F1.png, ...)\n"
                     "  --fixed-frames          Development: every frame is one simulation step (1/60 s), for evenly spaced recordings\n"
                     "  --player X,Z,YAW,PITCH  Development: start the player here (degrees) instead of the spawn point\n"
                     "  --stalker X,Z           Development: start the Stalker here instead of where the region puts it\n"
                     "  --aim                   Development: keep the sights raised\n"
                     "  --fire-at F1,F2,...     Development: fire on these frames\n"
                     "  --reload-at F1,F2,...   Development: reload on these frames\n"
                     "  --stalker-attack FRAME  Development: the Stalker comes at the player on this frame (--watch -1,ANGLE,DISTANCE follows it)\n"
                     "  --hand-editor           Development: the hand editor, on the weapon held (use with --hold; tools/hand_editor.bat)\n"
                     "  --inspect-hands R,U,D   Development: see the held weapon and hands from R degrees round to the right, U up, D metres away\n"
                     "  --move F,R              Development: hold the movement keys (forward, right: -1..1)\n"
                     "  --run                   Development: hold the run key\n"
                     "  --crouch                Development: hold the crouch key\n"
                     "  --follow                Development: the --view camera follows the player\n"
                     "  --turn DEGREES          Development: keep turning the view (degrees per second, + left)\n"
                     "  --hurt PART:DAMAGE[:light|heavy|fracture],...\n"
                     "                          Development: start wounded (parts: head, thorax, stomach, leftArm, rightArm, leftLeg, rightLeg)\n"
                     "  --hurt-at FRAME         Development: give the --hurt wounds on this frame instead of at the start\n"
                     "  --watch N,ANGLE,DIST    Development: the fly camera follows the Nth character (not the player),\n"
                     "                          ANGLE degrees round from its front (+ its left), DIST metres away\n"
                     "  --hit-zones             Development: draw the people's hit zones\n"
                     "  --nav                   Development: show the navigation grid and the characters' paths (F9)\n"
                     "  --perception            Development: show what the scavengers have noticed of you (F10)\n"
                     "  --peaceful              Development: the scavengers never notice you\n"
                     "  --give KEY[:N],...      Development: start carrying these items too (keys from data/items.json)\n"
                     "  --hold WEAPON[+FITTED]  Development: start with this weapon in hand, loaded, with these fitted,\n"
                     "                          e.g. pm+red_dot+suppressor\n"
                     "  --inventory SLOT        Development: start with the inventory open, this slot chosen (-2 the rifle; +100 reads)\n"
                     "  --needs ENERGY,WATER    Development: start with this much energy and water (0..100)\n"
                     "  --save FILE             Save to (and load from) this file instead of saves/save.json\n"
                     "  --continue              Skip the main menu and start from the save, as Continue does\n"
                     "  --rest-at FRAME         Development: rest at the nearest safe location on this frame (saves)\n"
                     "  --uncapped              Benchmark: no V-Sync or frame cap; log frame times while playing\n"
                     "  --quit-after-frames N   Exit automatically after N frames (used by the smoke tests)\n"
                     "  --help                  Show this message\n";
    }

    std::optional<std::uint64_t> ParseCount(std::string_view text)
    {
        std::uint64_t value = 0;
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
        if (error != std::errc{} || end != text.data() + text.size() || value == 0)
        {
            return std::nullopt;
        }
        return value;
    }

    // N comma-separated numbers, e.g. "1.5,-2,3".
    template <std::size_t N>
    std::optional<std::array<float, N>> ParseNumbers(std::string_view text)
    {
        std::array<float, N> values{};
        const char* position = text.data();
        const char* end = text.data() + text.size();
        for (std::size_t i = 0; i < N; ++i)
        {
            const auto [next, error] = std::from_chars(position, end, values[i]);
            if (error != std::errc{} || (i + 1 < N && (next == end || *next != ',')) || (i + 1 == N && next != end))
            {
                return std::nullopt;
            }
            position = next + 1;
        }
        return values;
    }

    // Comma-separated frame numbers, e.g. "60,140,220".
    std::optional<std::vector<std::uint64_t>> ParseFrames(std::string_view text)
    {
        std::vector<std::uint64_t> frames;
        while (!text.empty())
        {
            const std::size_t comma = text.find(',');
            const std::optional<std::uint64_t> frame = ParseCount(text.substr(0, comma));
            if (!frame)
            {
                return std::nullopt;
            }
            frames.push_back(*frame);
            text = comma == std::string_view::npos ? std::string_view{} : text.substr(comma + 1);
        }
        return frames;
    }

    // Wounds such as "leftLeg:40:heavy,thorax:20" (part, damage, and optionally
    // a light or heavy bleed or a fracture).
    std::optional<std::vector<game::ScriptedInjury>> ParseInjuries(std::string_view text)
    {
        std::vector<game::ScriptedInjury> injuries;
        while (!text.empty())
        {
            const std::size_t comma = text.find(',');
            std::string_view entry = text.substr(0, comma);
            text = comma == std::string_view::npos ? std::string_view{} : text.substr(comma + 1);

            game::ScriptedInjury injury;
            const std::size_t first = entry.find(':');
            if (first == std::string_view::npos || !game::BodyPartFromString(entry.substr(0, first), injury.part))
            {
                return std::nullopt;
            }
            entry = entry.substr(first + 1);
            const std::size_t second = entry.find(':');
            const std::string_view damage = entry.substr(0, second);
            const auto [end, error] = std::from_chars(damage.data(), damage.data() + damage.size(), injury.damage);
            if (error != std::errc{} || end != damage.data() + damage.size() || injury.damage < 0.0f)
            {
                return std::nullopt;
            }
            if (second != std::string_view::npos)
            {
                const std::string_view effect = entry.substr(second + 1);
                if (effect == "light")
                {
                    injury.bleeding = game::Bleeding::Light;
                }
                else if (effect == "heavy")
                {
                    injury.bleeding = game::Bleeding::Heavy;
                }
                else if (effect == "fracture")
                {
                    injury.fracture = true;
                }
                else
                {
                    return std::nullopt;
                }
            }
            injuries.push_back(injury);
        }
        return injuries;
    }

    // Returns std::nullopt if the arguments are invalid or --help was requested.
    std::optional<game::ApplicationConfig> ParseArguments(int argc, char** argv)
    {
        game::ApplicationConfig config;

        for (int i = 1; i < argc; ++i)
        {
            const std::string_view argument = argv[i];

            if (argument == "--quit-after-frames" && i + 1 < argc)
            {
                const std::optional<std::uint64_t> frames = ParseCount(argv[++i]);
                if (!frames)
                {
                    std::cerr << "--quit-after-frames expects a positive whole number\n";
                    return std::nullopt;
                }
                config.quitAfterFrames = *frames;
            }
            else if (argument == "--view" && i + 1 < argc)
            {
                const std::optional<std::array<float, 5>> values = ParseNumbers<5>(argv[++i]);
                if (!values)
                {
                    std::cerr << "--view expects X,Y,Z,YAW,PITCH\n";
                    return std::nullopt;
                }
                config.startViewPosition = Vector3{ (*values)[0], (*values)[1], (*values)[2] };
                config.startViewYaw = (*values)[3];
                config.startViewPitch = (*values)[4];
            }
            else if (argument == "--menu-style" && i + 1 < argc)
            {
                config.menuStyle = std::atoi(argv[++i]);
            }
            else if (argument == "--pose-stalker")
            {
                config.poseStalker = true;
            }
            else if (argument == "--lighting" && i + 1 < argc)
            {
                config.lightingFile = argv[++i];
            }
            else if (argument == "--size" && i + 1 < argc)
            {
                const std::optional<std::array<float, 2>> values = ParseNumbers<2>(argv[++i]);
                if (!values || (*values)[0] < 320.0f || (*values)[1] < 200.0f)
                {
                    std::cerr << "--size expects WIDTH,HEIGHT\n";
                    return std::nullopt;
                }
                config.windowWidth = static_cast<int>((*values)[0]);
                config.windowHeight = static_cast<int>((*values)[1]);
            }
            else if (argument == "--player" && i + 1 < argc)
            {
                const std::optional<std::array<float, 4>> values = ParseNumbers<4>(argv[++i]);
                if (!values)
                {
                    std::cerr << "--player expects X,Z,YAW,PITCH\n";
                    return std::nullopt;
                }
                config.startPlayer = Vector3{ (*values)[0], (*values)[1], (*values)[2] };
                config.startPlayerPitch = (*values)[3];
            }
            else if (argument == "--stalker" && i + 1 < argc)
            {
                const std::optional<std::array<float, 2>> values = ParseNumbers<2>(argv[++i]);
                if (!values)
                {
                    std::cerr << "--stalker expects X,Z\n";
                    return std::nullopt;
                }
                config.startStalker = Vector2{ (*values)[0], (*values)[1] };
            }
            else if (argument == "--aim")
            {
                config.scriptedAim = true;
            }
            else if (argument == "--move" && i + 1 < argc)
            {
                const std::optional<std::array<float, 2>> values = ParseNumbers<2>(argv[++i]);
                if (!values)
                {
                    std::cerr << "--move expects FORWARD,RIGHT\n";
                    return std::nullopt;
                }
                config.scriptedMove = Vector2{ (*values)[0], (*values)[1] };
            }
            else if (argument == "--follow")
            {
                config.followPlayer = true;
            }
            else if (argument == "--watch" && i + 1 < argc)
            {
                const std::optional<std::array<float, 3>> values = ParseNumbers<3>(argv[++i]);
                if (!values)
                {
                    std::cerr << "--watch expects N,ANGLE,DISTANCE\n";
                    return std::nullopt;
                }
                config.watchCharacter = Vector3{ (*values)[0], (*values)[1], (*values)[2] };
            }
            else if (argument == "--hit-zones")
            {
                config.showHitZones = true;
            }
            else if (argument == "--nav")
            {
                config.showNavigation = true;
            }
            else if (argument == "--perception")
            {
                config.showPerception = true;
            }
            else if (argument == "--peaceful")
            {
                config.peaceful = true;
            }
            else if (argument == "--give" && i + 1 < argc)
            {
                const std::string_view list = argv[++i];
                for (std::size_t start = 0; start <= list.size();)
                {
                    const std::size_t end = std::min(list.find(',', start), list.size());
                    const std::string_view entry = list.substr(start, end - start);
                    const std::size_t colon = entry.find(':');
                    if (!entry.empty())
                    {
                        const int quantity = colon == std::string_view::npos ? 1 : std::atoi(std::string(entry.substr(colon + 1)).c_str());
                        config.givenItems.emplace_back(std::string(entry.substr(0, colon)), quantity);
                    }
                    start = end + 1;
                }
            }
            else if (argument == "--stalker-attack" && i + 1 < argc)
            {
                config.stalkerAttackFrame = std::atoi(argv[++i]);
            }
            else if (argument == "--hand-editor")
            {
                config.handEditor = true;
                config.skipMainMenu = true;
                config.peaceful = true;
            }
            else if (argument == "--inspect-hands" && i + 1 < argc)
            {
                const std::optional<std::array<float, 3>> values = ParseNumbers<3>(argv[++i]);
                if (!values)
                {
                    std::cerr << "--inspect-hands expects RIGHT,UP,DISTANCE\n";
                    return std::nullopt;
                }
                config.inspectHands = Vector3{ (*values)[0], (*values)[1], (*values)[2] };
            }
            else if (argument == "--hold" && i + 1 < argc)
            {
                // WEAPON[+ATTACHMENT...], e.g. pm+red_dot+suppressor
                const std::string_view list = argv[++i];
                for (std::size_t start = 0; start <= list.size();)
                {
                    const std::size_t end = std::min(list.find('+', start), list.size());
                    if (end > start)
                    {
                        config.heldWeapon.emplace_back(list.substr(start, end - start));
                    }
                    start = end + 1;
                }
            }
            else if (argument == "--inventory" && i + 1 < argc)
            {
                config.openInventory = std::atoi(argv[++i]);
            }
            else if (argument == "--save" && i + 1 < argc)
            {
                config.saveFile = argv[++i];
            }
            else if (argument == "--rest-at" && i + 1 < argc)
            {
                config.restAtFrame = static_cast<std::uint64_t>(std::atoll(argv[++i]));
            }
            else if (argument == "--continue")
            {
                config.continueSave = true;
                config.skipMainMenu = true;
            }
            else if (argument == "--needs" && i + 1 < argc)
            {
                const std::string_view pair = argv[++i];
                const std::size_t comma = pair.find(',');
                if (comma == std::string_view::npos)
                {
                    std::cerr << "--needs expects ENERGY,WATER (0..100), e.g. 15,0\n";
                    return std::nullopt;
                }
                config.startNeeds = Vector2{ static_cast<float>(std::atof(std::string(pair.substr(0, comma)).c_str())),
                                             static_cast<float>(std::atof(std::string(pair.substr(comma + 1)).c_str())) };
            }
            else if (argument == "--hurt" && i + 1 < argc)
            {
                const std::optional<std::vector<game::ScriptedInjury>> injuries = ParseInjuries(argv[++i]);
                if (!injuries)
                {
                    std::cerr << "--hurt expects PART:DAMAGE[:light|heavy|fracture],... e.g. leftLeg:40:heavy,thorax:20\n";
                    return std::nullopt;
                }
                config.scriptedInjuries = *injuries;
            }
            else if (argument == "--hurt-at" && i + 1 < argc)
            {
                const std::optional<std::uint64_t> frame = ParseCount(argv[++i]);
                if (!frame)
                {
                    std::cerr << "--hurt-at expects a frame number\n";
                    return std::nullopt;
                }
                config.scriptedInjuryFrame = *frame;
            }
            else if (argument == "--crouch")
            {
                config.scriptedCrouch = true;
            }
            else if (argument == "--run")
            {
                config.scriptedRun = true;
            }
            else if (argument == "--turn" && i + 1 < argc)
            {
                const std::optional<std::array<float, 1>> values = ParseNumbers<1>(argv[++i]);
                if (!values)
                {
                    std::cerr << "--turn expects degrees per second\n";
                    return std::nullopt;
                }
                config.scriptedTurn = (*values)[0];
            }
            else if ((argument == "--fire-at" || argument == "--reload-at") && i + 1 < argc)
            {
                const std::optional<std::vector<std::uint64_t>> frames = ParseFrames(argv[++i]);
                if (!frames)
                {
                    std::cerr << argument << " expects frame numbers, e.g. 60,140\n";
                    return std::nullopt;
                }
                (argument == "--fire-at" ? config.scriptedFireFrames : config.scriptedReloadFrames) = *frames;
            }
            else if (argument == "--screenshot" && i + 1 < argc)
            {
                config.screenshotFile = argv[++i];
            }
            else if (argument == "--fixed-frames")
            {
                config.fixedFrames = true;
            }
            else if (argument == "--screenshot-frames" && i + 1 < argc)
            {
                const std::optional<std::vector<std::uint64_t>> frames = ParseFrames(argv[++i]);
                if (!frames)
                {
                    std::cerr << "--screenshot-frames expects frame numbers, e.g. 60,90,120\n";
                    return std::nullopt;
                }
                config.screenshotFrames = *frames;
            }
            else if (argument == "--region" && i + 1 < argc)
            {
                config.regionFile = argv[++i];
            }
            else if (argument == "--skip-menu")
            {
                config.skipMainMenu = true;
            }
            else if (argument == "--uncapped")
            {
                config.uncappedFrameRate = true;
            }
            else if (argument == "--help")
            {
                return std::nullopt;
            }
            else
            {
                std::cerr << "Unknown argument: " << argument << '\n';
                return std::nullopt;
            }
        }

        return config;
    }
}

int main(int argc, char** argv)
{
    const std::optional<game::ApplicationConfig> config = ParseArguments(argc, argv);
    if (!config)
    {
        PrintUsage();
        for (int i = 1; i < argc; ++i)
        {
            if (std::string_view(argv[i]) == "--help")
            {
                return 0;
            }
        }
        return 2;
    }

    game::Log::Init(LogFilePath);
    game::Assets::Init(GetApplicationDirectory());

    int exitCode = 1;
    try
    {
        game::Application application(*config);
        exitCode = application.Run();
    }
    catch (const std::exception& exception)
    {
        game::Log::Error("Unhandled exception: {}", exception.what());
    }

    game::Log::Shutdown();
    return exitCode;
}
