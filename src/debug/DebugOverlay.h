#pragma once

#include <raylib.h>

#include <cstddef>
#include <cstdint>

namespace game
{
    struct DebugStats
    {
        int fps = 0;
        float frameMilliseconds = 0.0f;
        std::uint64_t simulationTicks = 0;
        double simulationSeconds = 0.0;
        std::size_t entityCount = 0;
        std::size_t renderableCount = 0;
        Vector3 cameraPosition{ 0.0f, 0.0f, 0.0f };
    };

    // On-screen diagnostics panel, toggled with the ToggleDebugOverlay action.
    class DebugOverlay
    {
    public:
        void Draw(const DebugStats& stats) const;

        void Toggle();
        bool IsVisible() const;

    private:
#ifdef NDEBUG
        bool visible = false;
#else
        bool visible = true;
#endif
    };
}
