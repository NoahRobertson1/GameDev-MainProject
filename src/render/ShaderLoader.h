#pragma once

#include <raylib.h>

#include <optional>
#include <string>
#include <string_view>

namespace game
{
    // Reads a shader source file from assets/shaders/, replacing each line
    // `#include "file"` with that file's contents (one level deep), so shared
    // code such as lighting.glsl is written once. GLSL has no #include of its own.
    std::optional<std::string> ReadShaderSource(std::string_view file);

    // Loads a vertex + fragment shader pair from assets/shaders/ with includes
    // resolved. Logs and returns an invalid shader if either fails.
    Shader LoadShaderWithIncludes(std::string_view vertexFile, std::string_view fragmentFile);
}
