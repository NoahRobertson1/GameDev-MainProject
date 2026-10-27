#include "render/ImpactEffects.h"

#include <raymath.h>
#include <rlgl.h>

#include <algorithm>
#include <cmath>

namespace game
{
    namespace
    {
        // How each material reacts to a bullet.
        struct ImpactLook
        {
            Color dust;        // Puff colour (before lighting)
            int puffs;         // Dust puffs
            float puffSize;    // Metres
            int bits;          // Small debris (soil clods, splinters, straw)
            Color bitColor;
            int sparks;        // Bright sparks (stone, metal)
            Color hole;        // Colour of the hole left behind (alpha 0 = no hole)
            float holeSize;
        };

        ImpactLook LookFor(SurfaceMaterial material)
        {
            switch (material)
            {
            // Dry soil kicks up a pale spray; fresh wood is lighter than weathered wood.
            case SurfaceMaterial::Dirt:
            case SurfaceMaterial::Mud:
                return { { 150, 132, 108, 255 }, 6, 0.35f, 10, { 70, 56, 42, 255 }, 0, { 28, 22, 17, 230 }, 0.05f };
            case SurfaceMaterial::Forest:
                return { { 142, 126, 100, 255 }, 5, 0.32f, 12, { 80, 62, 40, 255 }, 0, { 30, 24, 18, 220 }, 0.05f };
            case SurfaceMaterial::Grass:
                return { { 150, 140, 108, 255 }, 5, 0.3f, 12, { 80, 98, 50, 255 }, 0, { 34, 30, 20, 210 }, 0.045f };
            case SurfaceMaterial::Rock:
                return { { 190, 186, 178, 255 }, 5, 0.28f, 7, { 130, 126, 120, 255 }, 6, { 42, 40, 38, 235 }, 0.045f };
            case SurfaceMaterial::Wood:
                return { { 214, 190, 150, 255 }, 4, 0.2f, 10, { 222, 196, 150, 255 }, 0, { 24, 18, 12, 240 }, 0.022f };
            case SurfaceMaterial::Metal:
                return { { 170, 168, 160, 255 }, 2, 0.14f, 0, { 0, 0, 0, 0 }, 10, { 40, 40, 42, 240 }, 0.016f };
            case SurfaceMaterial::Flesh: // The straw practice target: chaff and dust
                return { { 214, 190, 136, 255 }, 5, 0.26f, 14, { 220, 194, 128, 255 }, 0, { 0, 0, 0, 0 }, 0.0f };
            case SurfaceMaterial::Count:
                break;
            }
            return LookFor(SurfaceMaterial::Dirt);
        }

        // A person hit: a small dark-red mist and droplets, no hole.
        constexpr ImpactLook BloodLook{ { 120, 18, 16, 200 }, 3, 0.16f, 8, { 90, 10, 8, 255 }, 0, { 0, 0, 0, 0 }, 0.0f };

        Color Lit(Color color, const Lighting& lighting)
        {
            // Roughly how bright a matte surface facing up is in this light.
            // Dust is lit from all sides by the sun scattering through it.
            const float sun = std::max(lighting.sunDirection.y, 0.0f) * lighting.sunIntensity * 0.35f;
            const float light = std::clamp(sun + lighting.ambientIntensity, 0.3f, 1.3f);
            auto channel = [&](unsigned char c) { return static_cast<unsigned char>(std::min(255.0f, c * light)); };
            return { channel(color.r), channel(color.g), channel(color.b), color.a };
        }

        Texture2D MakeTexture(Image image)
        {
            Texture2D texture = LoadTextureFromImage(image);
            UnloadImage(image);
            GenTextureMipmaps(&texture);
            SetTextureFilter(texture, TEXTURE_FILTER_TRILINEAR);
            return texture;
        }

        // A camera-facing square of `size` metres.
        void BillboardQuad(Vector3 centre, Vector3 right, Vector3 up, float size, float angle, Color color)
        {
            const float c = std::cos(angle) * size * 0.5f;
            const float s = std::sin(angle) * size * 0.5f;
            const Vector3 a{ right.x * c + up.x * s, right.y * c + up.y * s, right.z * c + up.z * s };
            const Vector3 b{ -right.x * s + up.x * c, -right.y * s + up.y * c, -right.z * s + up.z * c };
            rlColor4ub(color.r, color.g, color.b, color.a);
            rlTexCoord2f(0.0f, 0.0f);
            rlVertex3f(centre.x - a.x + b.x, centre.y - a.y + b.y, centre.z - a.z + b.z);
            rlTexCoord2f(0.0f, 1.0f);
            rlVertex3f(centre.x - a.x - b.x, centre.y - a.y - b.y, centre.z - a.z - b.z);
            rlTexCoord2f(1.0f, 1.0f);
            rlVertex3f(centre.x + a.x - b.x, centre.y + a.y - b.y, centre.z + a.z - b.z);
            rlTexCoord2f(1.0f, 0.0f);
            rlVertex3f(centre.x + a.x + b.x, centre.y + a.y + b.y, centre.z + a.z + b.z);
        }
    }

    ImpactEffects::ImpactEffects()
    {
        // Soft round puff, dark hole with a ragged rim, hot spark.
        puffTexture = MakeTexture(GenImageGradientRadial(64, 64, 0.0f, WHITE, BLANK));
        holeTexture = MakeTexture(GenImageGradientRadial(32, 32, 0.45f, WHITE, BLANK));
        sparkTexture = MakeTexture(GenImageGradientRadial(32, 32, 0.15f, WHITE, BLANK));
        particles.reserve(MaxParticles);
        decals.reserve(MaxDecals);
    }

    ImpactEffects::~ImpactEffects()
    {
        UnloadTexture(puffTexture);
        UnloadTexture(holeTexture);
        UnloadTexture(sparkTexture);
    }

    float ImpactEffects::Random(float low, float high)
    {
        return std::uniform_real_distribution<float>(low, high)(random);
    }

    void ImpactEffects::Add(const ImpactEvent& impact)
    {
        const ImpactLook look = impact.blood ? BloodLook : LookFor(impact.material);
        const Vector3 n = Vector3Normalize(impact.normal);
        const Vector3 at = Vector3Add(impact.point, Vector3Scale(n, 0.02f));

        auto spray = [&](float speed, float spread) {
            const Vector3 random{ Random(-1.0f, 1.0f), Random(-1.0f, 1.0f), Random(-1.0f, 1.0f) };
            const Vector3 direction = Vector3Normalize(Vector3Add(n, Vector3Scale(random, spread)));
            return Vector3Scale(direction, speed * Random(0.5f, 1.0f));
        };
        auto add = [&](const Particle& particle) {
            if (particles.size() < MaxParticles)
            {
                particles.push_back(particle);
            }
        };

        for (int i = 0; i < look.puffs; ++i)
        {
            add({ at, spray(2.2f, 0.7f), 0.0f, Random(1.2f, 2.2f), look.puffSize * Random(0.5f, 1.0f),
                  look.puffSize * 1.1f, -0.1f, 2.5f, look.dust, false });
        }
        for (int i = 0; i < look.bits; ++i)
        {
            add({ at, spray(4.5f, 0.9f), 0.0f, Random(0.5f, 0.9f), Random(0.02f, 0.04f), 0.0f, 9.81f, 0.6f,
                  look.bitColor, false });
        }
        for (int i = 0; i < look.sparks; ++i)
        {
            add({ at, spray(7.0f, 1.0f), 0.0f, Random(0.08f, 0.22f), Random(0.012f, 0.022f), 0.0f, 9.81f, 1.5f,
                  { 255, 200, 120, 255 }, true });
        }

        if (look.hole.a > 0 && !impact.movable)
        {
            const Decal decal{ Vector3Add(impact.point, Vector3Scale(n, 0.008f)), n,
                               look.holeSize * Random(0.8f, 1.2f), Random(0.0f, 6.283f), look.hole };
            if (decals.size() < MaxDecals)
            {
                decals.push_back(decal);
            }
            else
            {
                decals[nextDecal] = decal;
                nextDecal = (nextDecal + 1) % MaxDecals;
            }
        }
    }

    void ImpactEffects::Update(float frameSeconds)
    {
        for (Particle& particle : particles)
        {
            particle.age += frameSeconds;
            const float drag = std::exp(-particle.drag * frameSeconds);
            particle.velocity = Vector3Scale(particle.velocity, drag);
            particle.velocity.y -= particle.gravity * frameSeconds;
            particle.position = Vector3Add(particle.position, Vector3Scale(particle.velocity, frameSeconds));
            particle.size += particle.growth * frameSeconds;
        }
        std::erase_if(particles, [](const Particle& particle) { return particle.age >= particle.life; });
    }

    void ImpactEffects::Draw(const Camera3D& camera, const Lighting& lighting) const
    {
        if (decals.empty() && particles.empty())
        {
            return;
        }

        const Matrix view = MatrixLookAt(camera.position, camera.target, camera.up);
        const Vector3 right{ view.m0, view.m4, view.m8 };
        const Vector3 up{ view.m1, view.m5, view.m9 };

        rlDrawRenderBatchActive();
        rlDisableDepthMask(); // Tested against the scene but never hide one another
        rlDisableBackfaceCulling();

        // Holes: flat on the surface they were made in.
        rlSetTexture(holeTexture.id);
        rlBegin(RL_QUADS);
        for (const Decal& decal : decals)
        {
            const Vector3 helper = std::fabs(decal.normal.y) < 0.9f ? Vector3{ 0.0f, 1.0f, 0.0f } : Vector3{ 1.0f, 0.0f, 0.0f };
            const Vector3 tangent = Vector3Normalize(Vector3CrossProduct(decal.normal, helper));
            const Vector3 bitangent = Vector3CrossProduct(decal.normal, tangent);
            BillboardQuad(decal.position, tangent, bitangent, decal.size, decal.angle, decal.color);
        }
        rlEnd();

        // Dust and debris, fading as they settle.
        rlSetTexture(puffTexture.id);
        rlBegin(RL_QUADS);
        for (const Particle& particle : particles)
        {
            if (particle.glowing)
            {
                continue;
            }
            const float t = particle.age / particle.life;
            Color color = Lit(particle.color, lighting);
            const float fade = particle.growth > 0.0f ? (1.0f - t) * (1.0f - t) * 0.85f : (1.0f - t * t);
            color.a = static_cast<unsigned char>(255.0f * std::clamp(fade, 0.0f, 1.0f));
            BillboardQuad(particle.position, right, up, particle.size, particle.age * 0.6f, color);
        }
        rlEnd();
        rlSetTexture(0);
        rlDrawRenderBatchActive();

        // Sparks glow: added to what is behind them.
        rlSetBlendMode(BLEND_ADDITIVE);
        rlSetTexture(sparkTexture.id);
        rlBegin(RL_QUADS);
        for (const Particle& particle : particles)
        {
            if (!particle.glowing)
            {
                continue;
            }
            const float t = particle.age / particle.life;
            const Color color{ particle.color.r, static_cast<unsigned char>(particle.color.g * (1.0f - 0.5f * t)),
                               static_cast<unsigned char>(particle.color.b * (1.0f - t)), 255 };
            BillboardQuad(particle.position, right, up, particle.size * (1.0f - 0.5f * t), 0.0f, color);
        }
        rlEnd();
        rlSetTexture(0);
        rlDrawRenderBatchActive();
        rlSetBlendMode(BLEND_ALPHA);

        rlEnableDepthMask();
        rlEnableBackfaceCulling();
    }

    void ImpactEffects::DrawMuzzleFlash(const Camera3D& camera, Vector3 position, float brightness, float size) const
    {
        if (brightness <= 0.0f)
        {
            return;
        }
        const Matrix view = MatrixLookAt(camera.position, camera.target, camera.up);
        const Vector3 right{ view.m0, view.m4, view.m8 };
        const Vector3 up{ view.m1, view.m5, view.m9 };

        rlDrawRenderBatchActive();
        rlDisableDepthMask();
        rlDisableBackfaceCulling();
        rlSetBlendMode(BLEND_ADDITIVE);
        rlSetTexture(sparkTexture.id);
        rlBegin(RL_QUADS);
        const auto level = [&](float scale) { return static_cast<unsigned char>(std::clamp(255.0f * brightness * scale, 0.0f, 255.0f)); };
        // A hot core and a wider orange bloom, at slightly different angles so it never looks the same twice.
        BillboardQuad(position, right, up, size * 1.6f, brightness * 3.0f, { level(1.0f), level(0.55f), level(0.2f), 255 });
        BillboardQuad(position, right, up, size * 0.7f, brightness * 5.0f, { level(1.0f), level(0.95f), level(0.75f), 255 });
        rlEnd();
        rlSetTexture(0);
        rlDrawRenderBatchActive();
        rlSetBlendMode(BLEND_ALPHA);
        rlEnableDepthMask();
        rlEnableBackfaceCulling();
    }
}
