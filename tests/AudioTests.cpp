#include "TestFramework.h"
#include "SampleRegion.h"

#include "audio/AmbientEvents.h"
#include "audio/AudioMath.h"
#include "audio/SoundBank.h"
#include "world/Components.h"

#include <cmath>
#include <string>

// Inside namespace game (not `using namespace game`) so Transform does not
// clash with raylib's global ::Transform.
namespace game
{
    namespace
    {
        bool Near(float a, float b, float tolerance = 1e-3f)
        {
            return std::fabs(a - b) <= tolerance;
        }

        // At the origin, looking along -Z, right is +X.
        AudioListener Listener()
        {
            return AudioListener{};
        }

        SoundDefinition Sound(float minDistance, float maxDistance)
        {
            SoundDefinition sound;
            sound.name = "test";
            sound.folders = { "sounds/test" };
            sound.minDistance = minDistance;
            sound.maxDistance = maxDistance;
            return sound;
        }
    }

    TEST_CASE(SoundFallsOffWithDistance)
    {
        const SoundDefinition sound = Sound(2.0f, 100.0f);
        CHECK(Near(DistanceGain(sound, 0.5f), 1.0f));
        CHECK(Near(DistanceGain(sound, 2.0f), 1.0f));
        CHECK(Near(DistanceGain(sound, 4.0f), 0.5f));  // Inverse distance: -6 dB per doubling
        CHECK(Near(DistanceGain(sound, 8.0f), 0.25f));
        CHECK(DistanceGain(sound, 95.0f) < DistanceGain(sound, 85.0f));
        CHECK(Near(DistanceGain(sound, 100.0f), 0.0f));
        CHECK(Near(DistanceGain(sound, 150.0f), 0.0f));
    }

    TEST_CASE(SoundLayersFadeInAndOutWithDistance)
    {
        SoundDefinition sound = Sound(1.0f, 1000.0f);
        CHECK(Near(FadeGain(sound, 500.0f), 1.0f)); // No band: always on
        sound.fade = std::array<float, 4>{ 10.0f, 20.0f, 100.0f, 200.0f };
        CHECK(Near(FadeGain(sound, 5.0f), 0.0f));
        CHECK(Near(FadeGain(sound, 15.0f), 0.5f));
        CHECK(Near(FadeGain(sound, 50.0f), 1.0f));
        CHECK(Near(FadeGain(sound, 150.0f), 0.5f));
        CHECK(Near(FadeGain(sound, 250.0f), 0.0f));
    }

    TEST_CASE(SoundIsPlacedLeftAndRight)
    {
        const AudioListener listener = Listener();
        CHECK(Pan(listener, { 10.0f, 0.0f, 0.0f }) > 0.5f);   // Right
        CHECK(Pan(listener, { -10.0f, 0.0f, 0.0f }) < -0.5f); // Left
        CHECK(Near(Pan(listener, { 0.0f, 0.0f, -10.0f }), 0.0f)); // Ahead
        CHECK(std::fabs(Pan(listener, { 0.1f, 0.0f, 0.0f })) < 0.3f); // At the head: nearly centred

        CHECK(Near(DirectionGain(listener, { 0.0f, 0.0f, -10.0f }, 0.8f), 1.0f));
        CHECK(Near(DirectionGain(listener, { 10.0f, 0.0f, 0.0f }, 0.8f), 1.0f));
        CHECK(Near(DirectionGain(listener, { 0.0f, 0.0f, 10.0f }, 0.8f), 0.8f)); // Behind: a little quieter
    }

    TEST_CASE(DistantSoundsArriveLate)
    {
        SoundBankDefinition bank;
        const SoundDefinition sound = Sound(2.0f, 2000.0f);
        const SoundMix far = MixSound(bank, sound, Listener(), { 0.0f, 0.0f, -686.0f }, false);
        CHECK(Near(far.delay, 2.0f)); // 686 m at 343 m/s

        const SoundMix own = MixSound(bank, sound, Listener(), { 0.0f, 0.0f, -686.0f }, true);
        CHECK(Near(own.delay, 0.0f));
        CHECK(Near(own.pan, 0.0f));
        CHECK(Near(own.gain, 1.0f));

        SoundDefinition immediate = sound;
        immediate.delayed = false;
        CHECK(Near(MixSound(bank, immediate, Listener(), { 0.0f, 0.0f, -686.0f }, false).delay, 0.0f));
    }

    TEST_CASE(SoundBankChecksLayers)
    {
        LoadMessages ok;
        const auto bank = ParseSoundBank(R"({
            "sounds": {
                "shot": { "layers": ["near", "far"] },
                "near": { "folder": "sounds/a", "maxDistance": 100, "fade": [0, 0, 20, 50] },
                "far":  { "folder": "sounds/b", "minDistance": 50, "maxDistance": 900 }
            },
            "ambience": [ { "file": "sounds/wind.ogg", "volume": 0.3 } ]
        })", "sounds.json", ok);
        CHECK(bank.has_value());
        if (bank)
        {
            CHECK(bank->sounds.size() == 3);
            CHECK(FindSound(*bank, "shot")->layers.size() == 2);
            CHECK(FindSound(*bank, "near")->fade.has_value());
            CHECK(bank->ambience.size() == 1);
        }

        LoadMessages unknown;
        CHECK(!ParseSoundBank(R"({ "sounds": { "shot": { "layers": ["missing"] } } })", "sounds.json", unknown));
        CHECK(unknown.error.find("missing") != std::string::npos);

        LoadMessages nested;
        CHECK(!ParseSoundBank(R"({ "sounds": { "a": { "layers": ["b"] }, "b": { "layers": ["c"] },
                                               "c": { "folder": "x" } } })", "sounds.json", nested));

        LoadMessages empty;
        CHECK(!ParseSoundBank(R"({ "sounds": { "a": { "volume": 1 } } })", "sounds.json", empty));

        LoadMessages distances;
        CHECK(!ParseSoundBank(R"({ "sounds": { "a": { "folder": "x", "minDistance": 10, "maxDistance": 5 } } })",
                              "sounds.json", distances));
    }

    TEST_CASE(GameSoundsAllHaveClips)
    {
        const testdata::LoadedRegion& data = testdata::SampleRegion();
        CHECK(data.loaded);
        LoadMessages messages;
        const auto bank = LoadSoundBank(data.dataRoot, "sounds.json", messages);
        CHECK(bank.has_value());
        CHECK(messages.warnings.empty());
        if (!bank)
        {
            return;
        }

        const std::filesystem::path assets = data.dataRoot.parent_path() / "assets";
        for (const SoundDefinition& sound : bank->sounds)
        {
            if (sound.layers.empty() && ListSoundClips(sound, assets).empty())
            {
                std::cerr << "    sound '" << sound.name << "' has no clips\n";
                CHECK(false);
            }
        }
        for (const AmbienceDefinition& ambience : bank->ambience)
        {
            CHECK(std::filesystem::exists(assets / ambience.file));
        }

        // Gameplay builds these names from surface materials: every material needs one.
        for (int i = 0; i < static_cast<int>(SurfaceMaterial::Count); ++i)
        {
            const std::string material(ToString(static_cast<SurfaceMaterial>(i)));
            for (const char* prefix : { "footstep_", "impact_", "casing_" })
            {
                if (FindSound(*bank, prefix + material) == nullptr)
                {
                    std::cerr << "    no sound '" << prefix << material << "'\n";
                    CHECK(false);
                }
            }
        }
        for (const char* name : { "rifle_shot", "rifle_bolt_open", "rifle_bolt_close", "rifle_load_round", "rifle_dry_fire",
                                  "door_open", "door_close", "lid_open", "lid_close", "target_fall" })
        {
            CHECK(FindSound(*bank, name) != nullptr);
        }
    }

    TEST_CASE(RifleShotChangesCharacterWithDistance)
    {
        const testdata::LoadedRegion& data = testdata::SampleRegion();
        LoadMessages messages;
        const auto bank = LoadSoundBank(data.dataRoot, "sounds.json", messages);
        CHECK(bank.has_value());
        if (!bank)
        {
            return;
        }
        const SoundDefinition& close = *FindSound(*bank, "rifle_shot_close");
        const SoundDefinition& punch = *FindSound(*bank, "rifle_shot_punch");
        const SoundDefinition& middle = *FindSound(*bank, "rifle_shot_mid");
        const SoundDefinition& far = *FindSound(*bank, "rifle_shot_far");
        auto audible = [&](const SoundDefinition& sound, float distance) {
            return MixSound(*bank, sound, Listener(), { 0.0f, 0.0f, -distance }, distance == 0.0f).gain > 0.01f;
        };
        // The shooter hears the crack, its weight and the echo, but not the
        // distant report; far away, only the distant one.
        CHECK(audible(close, 0.0f) && audible(punch, 0.0f) && audible(middle, 0.0f) && !audible(far, 0.0f));
        CHECK(!audible(close, 300.0f) && !audible(punch, 300.0f) && audible(far, 300.0f));
        CHECK(audible(middle, 100.0f));
        CHECK(close.duckAmbience > 0.0f); // The shooter's ears ring a little
        CHECK(audible(far, 1500.0f)); // A rifle shot carries across the whole region and beyond
    }

    TEST_CASE(LoudSoundsDipTheAmbience)
    {
        CHECK(Near(AmbienceDip(0.0f, 0.75f, 1.0f), 0.75f));
        CHECK(Near(AmbienceDip(0.0f, 0.75f, 0.2f), 0.15f)); // A distant shot dips it less
        CHECK(Near(AmbienceDip(0.6f, 0.75f, 0.2f), 0.6f));  // Never cuts a deeper dip short
        CHECK(Near(AmbienceDip(0.0f, 0.0f, 1.0f), 0.0f));   // Most sounds leave it alone
        CHECK(Near(AmbienceDip(0.0f, 0.9f, 3.0f), 1.0f));   // At most silence

        LoadMessages messages;
        CHECK(!ParseSoundBank(R"({ "sounds": { "a": { "folder": "x", "duckAmbience": 1.5 } } })", "sounds.json", messages));
    }

    TEST_CASE(AmbientEventsAreReadAndChecked)
    {
        LoadMessages ok;
        const auto bank = ParseSoundBank(R"({
            "sounds": { "bird": { "folder": "x" }, "gust": { "folder": "y" } },
            "ambientEvents": [
                { "sound": "bird", "interval": [3, 12], "distance": [12, 60], "height": [3, 12], "hush": 25 },
                { "sound": "gust", "interval": [40, 100] }
            ]
        })", "sounds.json", ok);
        CHECK(bank.has_value());
        if (bank)
        {
            CHECK(bank->ambientEvents.size() == 2);
            CHECK(Near(bank->ambientEvents[0].hush, 25.0f));
            CHECK(Near(bank->ambientEvents[1].distance[1], 0.0f));
        }

        LoadMessages unknown;
        CHECK(!ParseSoundBank(R"({ "sounds": {}, "ambientEvents": [ { "sound": "owl" } ] })", "sounds.json", unknown));
        CHECK(unknown.error.find("owl") != std::string::npos);
        LoadMessages backwards;
        CHECK(!ParseSoundBank(R"({ "sounds": { "a": { "folder": "x" } },
                                   "ambientEvents": [ { "sound": "a", "interval": [10, 5] } ] })", "sounds.json", backwards));
    }

    TEST_CASE(AmbientEventsHappenNowAndThenAroundTheListener)
    {
        AmbientEventDefinition bird;
        bird.sound = "bird";
        bird.interval = { 3.0f, 12.0f };
        bird.distance = { 12.0f, 60.0f };
        bird.height = { 3.0f, 12.0f };
        bird.hush = 25.0f;
        AmbientEventDefinition gust;
        gust.sound = "gust";
        gust.interval = { 40.0f, 100.0f };

        std::mt19937 random(7u);
        AmbientEvents events({ bird, gust }, random);
        AudioListener listener;
        listener.position = { 10.0f, 2.0f, -5.0f };

        // Ten minutes in tenths of a second.
        int birds = 0;
        int gusts = 0;
        for (int step = 0; step < 6000; ++step)
        {
            for (const SoundCue& cue : events.Update(0.1f, listener, random))
            {
                if (cue.sound == SoundIdFromName("bird"))
                {
                    ++birds;
                    const float dx = cue.position.x - listener.position.x;
                    const float dz = cue.position.z - listener.position.z;
                    const float distance = std::sqrt(dx * dx + dz * dz);
                    CHECK(distance >= 11.99f && distance <= 60.01f);
                    CHECK(cue.position.y >= listener.position.y + 2.99f && cue.position.y <= listener.position.y + 12.01f);
                    CHECK(!cue.attached);
                }
                else
                {
                    ++gusts;
                    CHECK(cue.attached); // The wind is all around, not placed
                }
            }
        }
        CHECK(birds >= 600 / 12 && birds <= 600 / 3 + 1); // Every 3 to 12 seconds
        CHECK(gusts >= 600 / 100 && gusts <= 600 / 40 + 1);
        CHECK(birds > gusts * 4);

        // A gunshot silences the birds for a while; the wind does not care.
        const float gustBefore = events.TimeUntil(1);
        events.Hush();
        CHECK(events.TimeUntil(0) >= 25.0f);
        CHECK(Near(events.TimeUntil(1), gustBefore));
        int birdsAfterShot = 0;
        for (int step = 0; step < 240; ++step)
        {
            for (const SoundCue& cue : events.Update(0.1f, listener, random))
            {
                birdsAfterShot += cue.sound == SoundIdFromName("bird") ? 1 : 0;
            }
        }
        CHECK(birdsAfterShot == 0);
    }

    TEST_CASE(AmbientSingersRepeatFromOnePlace)
    {
        AmbientEventDefinition bird;
        bird.sound = "bird";
        bird.interval = { 20.0f, 20.0f };
        bird.distance = { 30.0f, 30.0f };
        bird.repeat = { 3, 3 };
        bird.repeatGap = { 2.0f, 2.0f };
        bird.pitch = { 0.9f, 1.1f };
        bird.hush = 10.0f;

        std::mt19937 random(3u);
        AmbientEvents events({ bird }, random);
        AudioListener listener;
        std::vector<SoundCue> heard;
        std::vector<float> times;
        for (int step = 0; step < 800; ++step)
        {
            listener.position.x += 0.01f; // Walking on: the bird stays in its tree
            for (const SoundCue& cue : events.Update(0.1f, listener, random))
            {
                heard.push_back(cue);
                times.push_back(step * 0.1f);
            }
        }
        CHECK(heard.size() >= 6);
        if (heard.size() >= 6)
        {
            // Three phrases 2 s apart from one place at one pitch, then 20 s of quiet and a new singer.
            for (int phrase = 1; phrase < 3; ++phrase)
            {
                CHECK(Near(heard[phrase].position.x, heard[0].position.x) && Near(heard[phrase].position.z, heard[0].position.z));
                CHECK(Near(heard[phrase].pitch, heard[0].pitch));
                CHECK(Near(times[phrase] - times[phrase - 1], 2.0f, 0.15f));
            }
            CHECK(Near(times[3] - times[2], 20.0f, 0.15f));
            CHECK(!Near(heard[3].position.x, heard[0].position.x, 0.5f) || !Near(heard[3].position.z, heard[0].position.z, 0.5f));
        }

        // A shot cuts the song short.
        events.Hush();
        CHECK(events.TimeUntil(0) >= 10.0f);

        LoadMessages backwards;
        CHECK(!ParseSoundBank(R"({ "sounds": { "a": { "folder": "x" } },
                                   "ambientEvents": [ { "sound": "a", "repeat": [3, 1] } ] })", "sounds.json", backwards));
    }

    TEST_CASE(SurfaceMaterialNamesRoundTrip)
    {
        for (int i = 0; i < static_cast<int>(SurfaceMaterial::Count); ++i)
        {
            const auto material = static_cast<SurfaceMaterial>(i);
            SurfaceMaterial parsed = SurfaceMaterial::Count;
            CHECK(SurfaceMaterialFromString(ToString(material), parsed));
            CHECK(parsed == material);
        }
        SurfaceMaterial unchanged = SurfaceMaterial::Rock;
        CHECK(!SurfaceMaterialFromString("cheese", unchanged));
        CHECK(unchanged == SurfaceMaterial::Rock);
    }
}
