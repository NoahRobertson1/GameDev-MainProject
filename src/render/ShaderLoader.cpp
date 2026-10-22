#include "render/ShaderLoader.h"

#include "core/AssetPaths.h"
#include "core/Log.h"

#include <fstream>
#include <iterator>
#include <sstream>

namespace game
{
    namespace
    {
        std::optional<std::string> ReadFile(std::string_view file)
        {
            std::ifstream stream(Assets::Path("shaders") / std::string(file), std::ios::binary);
            if (!stream)
            {
                return std::nullopt;
            }
            return std::string(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
        }
    }

    std::optional<std::string> ReadShaderSource(std::string_view file)
    {
        const std::optional<std::string> source = ReadFile(file);
        if (!source)
        {
            Log::Error("Shader source 'shaders/{}' not found", file);
            return std::nullopt;
        }

        std::istringstream lines(*source);
        std::string result;
        std::string line;
        while (std::getline(lines, line))
        {
            constexpr std::string_view Directive = "#include \"";
            const std::size_t start = line.find(Directive);
            const std::size_t end = start == std::string::npos ? std::string::npos : line.find('"', start + Directive.size());
            if (start != std::string::npos && end != std::string::npos && line.find_first_not_of(" \t") == start)
            {
                const std::string included = line.substr(start + Directive.size(), end - start - Directive.size());
                const std::optional<std::string> content = ReadFile(included);
                if (!content)
                {
                    Log::Error("Shader 'shaders/{}' includes missing 'shaders/{}'", file, included);
                    return std::nullopt;
                }
                result += *content;
                result += '\n';
            }
            else
            {
                result += line;
                result += '\n';
            }
        }
        return result;
    }

    Shader LoadShaderWithIncludes(std::string_view vertexFile, std::string_view fragmentFile)
    {
        const std::optional<std::string> vertex = ReadShaderSource(vertexFile);
        const std::optional<std::string> fragment = ReadShaderSource(fragmentFile);
        if (!vertex || !fragment)
        {
            return Shader{};
        }
        Shader shader = LoadShaderFromMemory(vertex->c_str(), fragment->c_str());
        if (!IsShaderValid(shader))
        {
            Log::Error("Shader '{}' + '{}' failed to compile or link", vertexFile, fragmentFile);
        }
        return shader;
    }
}
