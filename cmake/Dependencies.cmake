# Third-party dependencies, downloaded at configure time into the build directory.
# Every download is recorded in ATTRIBUTION.md.
include(FetchContent)

# raylib — rendering, input, audio and window management (zlib license).
set(BUILD_EXAMPLES OFF CACHE BOOL "Build the raylib examples" FORCE)

FetchContent_Declare(
    raylib
    URL https://github.com/raysan5/raylib/archive/refs/tags/6.0.tar.gz
    URL_HASH SHA256=2b3ee1e2120c7a0796b33062c7e9a694dd8a8caa56a96319ac8c8ecf54a90d0b
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SYSTEM # Treat raylib headers as system headers so our warning level does not apply to them
)
FetchContent_MakeAvailable(raylib)

# raylib leaves JPEG loading and GPU skinning off by default; our textures
# are JPEGs, and characters are skinned on the GPU (their bone weights must be
# uploaded with the mesh). config.h only sets flags that are not already
# defined, so this overrides it.
target_compile_definitions(raylib PRIVATE SUPPORT_FILEFORMAT_JPG=1 SUPPORT_GPU_SKINNING=1)

# nlohmann/json — reads the region, location and model data files (MIT license).
# Header-only; the release's json.tar.xz holds just the headers and CMake files.
FetchContent_Declare(
    nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
    URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SYSTEM
)
FetchContent_MakeAvailable(nlohmann_json)
