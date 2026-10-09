#include "debug/DebugOverlay.h"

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
            std::format("Camera  {:.1f}, {:.1f}, {:.1f}", stats.cameraPosition.x, stats.cameraPosition.y, stats.cameraPosition.z),
        };
        const std::vector<std::string> hints{
            "WASD move   E/Q up/down   Shift fast",
            "Hold RMB look   F3 overlay   F11 fullscreen   Esc menu",
        };

        int width = 0;
        for (const std::string& line : lines)
        {
            width = std::max(width, MeasureText(line.c_str(), FontSize));
        }
        for (const std::string& hint : hints)
        {
            width = std::max(width, MeasureText(hint.c_str(), FontSize));
        }

        const int lineCount = static_cast<int>(lines.size() + hints.size());
        DrawRectangle(Margin, Margin, width + Padding * 2, lineCount * LineHeight + Padding * 2, PanelColor);

        int y = Margin + Padding;
        for (const std::string& line : lines)
        {
            DrawText(line.c_str(), Margin + Padding, y, FontSize, TextColor);
            y += LineHeight;
        }
        for (const std::string& hint : hints)
        {
            DrawText(hint.c_str(), Margin + Padding, y, FontSize, HintColor);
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
