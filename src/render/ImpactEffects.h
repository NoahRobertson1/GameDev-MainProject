#pragma once

#include "data/RenderTuning.h"
#include "world/Events.h"

#include <raylib.h>

#include <cstdint>
#include <random>
#include <vector>

namespace game
{
    // What a bullet strike looks like: a puff of dust (soil, bark, straw),
    // splinters or sparks depending on the material, and a small hole left
    // on whatever does not move. Visual only.
    //
    // Owns GPU textures: create after the window opens.
    class ImpactEffects
    {
    public:
        static constexpr std::size_t MaxDecals = 160;   // The oldest holes disappear first
        static constexpr std::size_t MaxParticles = 600;

        ImpactEffects();
        ~ImpactEffects();

        ImpactEffects(const ImpactEffects&) = delete;
        ImpactEffects& operator=(const ImpactEffects&) = delete;

        void Add(const ImpactEvent& impact);
        void Update(float frameSeconds);

        // Call inside BeginMode3D, after the opaque scene. `lighting` tints the
        // dust to match the light.
        void Draw(const Camera3D& camera, const Lighting& lighting) const;

        // A brief bright flash at the muzzle (`brightness` 0..1), drawn the same way as sparks.
        void DrawMuzzleFlash(const Camera3D& camera, Vector3 position, float brightness, float size) const;

        std::size_t ParticleCount() const { return particles.size(); }
        std::size_t DecalCount() const { return decals.size(); }

    private:
        struct Particle
        {
            Vector3 position;
            Vector3 velocity;
            float age;
            float life;
            float size;
            float growth;   // Metres per second the puff spreads
            float gravity;  // Metres per second squared (dust drifts, splinters fall)
            float drag;     // Per second
            Color color;
            bool glowing;   // Sparks: drawn additively, unlit
        };

        struct Decal
        {
            Vector3 position;
            Vector3 normal;
            float size;
            float angle;
            Color color;
        };

        float Random(float low, float high);

        std::vector<Particle> particles;
        std::vector<Decal> decals;
        std::size_t nextDecal = 0;
        Texture2D puffTexture{};
        Texture2D holeTexture{};
        Texture2D sparkTexture{};
        std::mt19937 random{ 4242u };
    };
}
