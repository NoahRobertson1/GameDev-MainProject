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

# raylib leaves JPEG loading off by default; our textures are JPEGs.
# config.h only sets flags that are not already defined, so this overrides it.
target_compile_definitions(raylib PRIVATE SUPPORT_FILEFORMAT_JPG=1)
