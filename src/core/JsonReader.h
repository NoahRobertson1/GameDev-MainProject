#pragma once

// Helpers for reading the JSON data files (data/*.json) with clear error
// messages. Internal to the loaders in src/ (it includes nlohmann/json).

#include "core/LoadMessages.h"
#include "world/Components.h"

#include <raylib.h>

#include <nlohmann/json.hpp>

#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <numbers>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace game::datafile
{
    using Json = nlohmann::json;

    inline constexpr float DegreesToRadians = std::numbers::pi_v<float> / 180.0f;

    struct Context
    {
        LoadMessages& messages;
        std::string file;

        bool Failed() const { return !messages.error.empty(); }

        void Fail(const std::string& path, std::string_view what)
        {
            if (messages.error.empty())
            {
                messages.error = file + ": " + (path.empty() ? "" : path + ": ") + std::string(what);
            }
        }

        void Warn(const std::string& path, std::string_view what)
        {
            messages.warnings.push_back(file + ": " + path + ": " + std::string(what));
        }
    };

    inline std::string Join(const std::string& path, std::string_view key)
    {
        return path.empty() ? std::string(key) : path + "." + std::string(key);
    }

    inline std::string Index(const std::string& path, std::size_t index)
    {
        return path + "[" + std::to_string(index) + "]";
    }

    // Reads the fields of one JSON object, remembering which keys were
    // used so the rest can be reported as probable typos.
    class ObjectReader
    {
    public:
        ObjectReader(const Json& value, std::string path, Context& context)
            : value(value), path(std::move(path)), context(context)
        {
            if (!value.is_object())
            {
                context.Fail(this->path, "expected an object");
            }
        }

        ~ObjectReader()
        {
            if (!value.is_object() || context.Failed())
            {
                return;
            }
            for (const auto& [key, unused] : value.items())
            {
                if (!used.contains(key))
                {
                    context.Warn(Join(path, key), "unknown key (ignored)");
                }
            }
        }

        ObjectReader(const ObjectReader&) = delete;
        ObjectReader& operator=(const ObjectReader&) = delete;

        const std::string& Path() const { return path; }
        Context& GetContext() const { return context; }

        const Json* Find(std::string_view key, bool required = false)
        {
            used.insert(std::string(key));
            if (!value.is_object())
            {
                return nullptr;
            }
            const auto found = value.find(key);
            if (found == value.end())
            {
                if (required)
                {
                    context.Fail(Join(path, key), "missing (required)");
                }
                return nullptr;
            }
            return &*found;
        }

        float Number(std::string_view key, float fallback, bool required = false)
        {
            const Json* field = Find(key, required);
            if (field == nullptr)
            {
                return fallback;
            }
            if (!field->is_number())
            {
                context.Fail(Join(path, key), "expected a number");
                return fallback;
            }
            return field->get<float>();
        }

        float Angle(std::string_view key, float fallbackRadians, bool required = false)
        {
            return Number(key, fallbackRadians / DegreesToRadians, required) * DegreesToRadians;
        }

        int Integer(std::string_view key, int fallback, bool required = false)
        {
            const Json* field = Find(key, required);
            if (field == nullptr)
            {
                return fallback;
            }
            if (!field->is_number_integer())
            {
                context.Fail(Join(path, key), "expected a whole number");
                return fallback;
            }
            return field->get<int>();
        }

        bool Boolean(std::string_view key, bool fallback)
        {
            const Json* field = Find(key);
            if (field == nullptr)
            {
                return fallback;
            }
            if (!field->is_boolean())
            {
                context.Fail(Join(path, key), "expected true or false");
                return fallback;
            }
            return field->get<bool>();
        }

        std::string String(std::string_view key, std::string fallback = {}, bool required = false)
        {
            const Json* field = Find(key, required);
            if (field == nullptr)
            {
                return fallback;
            }
            if (!field->is_string())
            {
                context.Fail(Join(path, key), "expected a string");
                return fallback;
            }
            return field->get<std::string>();
        }

        template <std::size_t N>
        std::array<float, N> Numbers(std::string_view key, std::array<float, N> fallback, bool required = false)
        {
            const Json* field = Find(key, required);
            if (field == nullptr)
            {
                return fallback;
            }
            if (!field->is_array() || field->size() != N)
            {
                context.Fail(Join(path, key), "expected " + std::to_string(N) + " numbers");
                return fallback;
            }
            std::array<float, N> values{};
            for (std::size_t i = 0; i < N; ++i)
            {
                if (!(*field)[i].is_number())
                {
                    context.Fail(Join(path, key), "expected " + std::to_string(N) + " numbers");
                    return fallback;
                }
                values[i] = (*field)[i].get<float>();
            }
            return values;
        }

        Vector2 Vec2(std::string_view key, Vector2 fallback, bool required = false)
        {
            const auto v = Numbers<2>(key, { fallback.x, fallback.y }, required);
            return { v[0], v[1] };
        }

        Vector3 Vec3(std::string_view key, Vector3 fallback, bool required = false)
        {
            const auto v = Numbers<3>(key, { fallback.x, fallback.y, fallback.z }, required);
            return { v[0], v[1], v[2] };
        }

        // "#rrggbb" or [r, g, b] with 0-255 values.
        Color Colour(std::string_view key, Color fallback)
        {
            const Json* field = Find(key);
            if (field == nullptr)
            {
                return fallback;
            }
            if (field->is_string())
            {
                const std::string text = field->get<std::string>();
                unsigned int rgb = 0;
                if (text.size() == 7 && text[0] == '#' && (std::istringstream(text.substr(1)) >> std::hex >> rgb))
                {
                    return { static_cast<unsigned char>(rgb >> 16), static_cast<unsigned char>(rgb >> 8),
                             static_cast<unsigned char>(rgb), 255 };
                }
            }
            else if (field->is_array() && field->size() == 3)
            {
                const auto v = Numbers<3>(key, {});
                return { static_cast<unsigned char>(v[0]), static_cast<unsigned char>(v[1]), static_cast<unsigned char>(v[2]), 255 };
            }
            context.Fail(Join(path, key), "expected a colour such as \"#7a6c5c\" or [122, 108, 92]");
            return fallback;
        }

        // Calls `each(element, elementPath)` for every element of an array field.
        template <typename Function>
        void ForEach(std::string_view key, Function each, bool required = false)
        {
            const Json* field = Find(key, required);
            if (field == nullptr)
            {
                return;
            }
            if (!field->is_array())
            {
                context.Fail(Join(path, key), "expected a list");
                return;
            }
            for (std::size_t i = 0; i < field->size() && !context.Failed(); ++i)
            {
                each((*field)[i], Index(Join(path, key), i));
            }
        }

        std::vector<std::string> Strings(std::string_view key, bool required = false)
        {
            std::vector<std::string> strings;
            ForEach(key, [&](const Json& element, const std::string& elementPath) {
                if (!element.is_string())
                {
                    context.Fail(elementPath, "expected a string");
                    return;
                }
                strings.push_back(element.get<std::string>());
            }, required);
            return strings;
        }

        std::vector<Vector2> Points(std::string_view key, bool required = false)
        {
            std::vector<Vector2> points;
            ForEach(key, [&](const Json& element, const std::string& elementPath) {
                if (!element.is_array() || element.size() != 2 || !element[0].is_number() || !element[1].is_number())
                {
                    context.Fail(elementPath, "expected [x, z]");
                    return;
                }
                points.push_back({ element[0].get<float>(), element[1].get<float>() });
            }, required);
            return points;
        }

        SurfaceMaterial Material(std::string_view key, SurfaceMaterial fallback)
        {
            const std::string name = String(key);
            if (name.empty())
            {
                return fallback;
            }
            SurfaceMaterial material = fallback;
            if (!SurfaceMaterialFromString(name, material))
            {
                context.Fail(Join(path, key), "expected a material: dirt, forest, grass, mud, rock, wood, metal or flesh");
            }
            return material;
        }

    private:
        const Json& value;
        std::string path;
        Context& context;
        std::set<std::string, std::less<>> used;
    };

    inline std::optional<Json> Parse(std::string_view text, Context& context)
    {
        // Comments (// and /* */) are allowed, so data files can explain themselves.
        Json document = Json::parse(text.begin(), text.end(), nullptr, false, true);
        if (document.is_discarded())
        {
            context.Fail("", "not valid JSON");
            return std::nullopt;
        }
        return document;
    }

    inline std::optional<std::string> ReadFile(const std::filesystem::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        if (!file)
        {
            return std::nullopt;
        }
        return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    }
}
