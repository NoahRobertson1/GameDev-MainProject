#include "core/Application.h"
#include "core/AssetPaths.h"
#include "core/Log.h"

#include <array>
#include <charconv>
#include <cstdint>
#include <exception>
#include <iostream>
#include <optional>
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
                     "  --player X,Z,YAW,PITCH  Development: start the player here (degrees) instead of the spawn point\n"
                     "  --aim                   Development: keep the sights raised\n"
                     "  --fire-at F1,F2,...     Development: fire on these frames\n"
                     "  --reload-at F1,F2,...   Development: reload on these frames\n"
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
            else if (argument == "--aim")
            {
                config.scriptedAim = true;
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
