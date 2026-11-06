#include "debug/DebugOverlay.h"

#include "ui/UiFont.h"

#include <algorithm>
#include <format>
#include <string>
#include <vector>

namespace game
{
    namespace
    {
        constexpr int FontSize = 18;
        constexpr int LineHeight = 22;
        constexpr int Padding = 10;
        constexpr int Margin = 10;

        constexpr Color PanelColor{ 0, 0, 0, 160 };
        constexpr Color TextColor{ 230, 230, 230, 255 };
        constexpr Color HintColor{ 170, 170, 170, 255 };
    }

    void DebugOverlay::Draw(const DebugStats& stats) const
    {
        if (!visible)
        {
            return;
        }

        const std::vector<std::string> lines{
            std::format("FPS {}  ({:.2f} ms)", stats.fps, stats.frameMilliseconds),
            std::format("Sim  {} ticks  {:.1f} s", stats.simulationTicks, stats.simulationSeconds),
            std::format("Entities {}  (drawn {})", stats.entityCount, stats.renderableCount),
            std::format("Camera  {:.1f}, {:.1f}, {:.1f}  ({})", stats.cameraPosition.x, stats.cameraPosition.y,
                        stats.cameraPosition.z, stats.flyCamera ? "fly camera" : "player"),
            std::format("Player  {:.1f} m/s  {}  {}  {} steps", stats.playerSpeed, stats.playerCrouched ? "crouched" : "standing",
                        stats.playerGrounded ? "on ground" : "in air", stats.playerFootsteps),
            std::format("Models {} drawn, {} culled  (detail 0: {}  1: {}  2+: {}  impostors: {})", stats.modelInstances,
                        stats.culledInstances, stats.instancesPerLod[0], stats.instancesPerLod[1], stats.instancesPerLod[2],
                        stats.impostors),
            std::format("Terrain chunks {} of {}   Grass tufts {}", stats.terrainChunks, stats.terrainChunkCount, stats.grassTufts),
            std::format("Triangles {:.2f} M  in {} draw calls", static_cast<double>(stats.triangles) / 1e6, stats.drawCalls),
            std::format("LOD mode: {}  (F4 to change)", stats.lodMode),
            stats.shadows ? std::format("Shadows on (F5): {} casters, {:.2f} M triangles, {} draw calls", stats.shadowCasters,
                                        static_cast<double>(stats.shadowTriangles) / 1e6, stats.shadowDrawCalls)
                          : std::string("Shadows off (F5)"),
        };
        const std::vector<std::string> hints{
            "WASD move   Shift run   Ctrl/C crouch   E interact",
            "F2 fly camera (E/Q up/down)   F3 overlay   F4 LOD   F5 shadows   F11 fullscreen   Esc menu",
        };

        int width = 0;
        for (const std::string& line : lines)
        {
            width = std::max(width, MeasureUiText(line.c_str(), FontSize));
        }
        for (const std::string& hint : hints)
        {
            width = std::max(width, MeasureUiText(hint.c_str(), FontSize));
        }

        const int lineCount = static_cast<int>(lines.size() + hints.size());
        DrawRectangle(Margin, Margin, width + Padding * 2, lineCount * LineHeight + Padding * 2, PanelColor);

        int y = Margin + Padding;
        for (const std::string& line : lines)
        {
            DrawUiText(line.c_str(), Margin + Padding, y, FontSize, TextColor);
            y += LineHeight;
        }
        for (const std::string& hint : hints)
        {
            DrawUiText(hint.c_str(), Margin + Padding, y, FontSize, HintColor);
            y += LineHeight;
        }
    }

    void DebugOverlay::Toggle()
    {
        visible = !visible;
    }

    bool DebugOverlay::IsVisible() const
    {
        return visible;
    }
}
