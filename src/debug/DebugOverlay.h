#pragma once

#include <raylib.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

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

        int modelInstances = 0;
        int culledInstances = 0;
        std::array<int, 3> instancesPerLod{};
        int impostors = 0;
        int terrainChunks = 0;
        int terrainChunkCount = 0;
        int grassTufts = 0;
        std::int64_t triangles = 0;
        int drawCalls = 0;
        std::string_view lodMode;

        bool shadows = false;
        int shadowCasters = 0;
        std::int64_t shadowTriangles = 0;
        int shadowDrawCalls = 0;

        bool flyCamera = false;
        float playerSpeed = 0.0f; // Horizontal, metres per second
        bool playerGrounded = false;
        bool playerCrouched = false;
        std::uint32_t playerFootsteps = 0;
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
