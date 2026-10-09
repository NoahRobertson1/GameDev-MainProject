# Attribution

Everything downloaded or installed for this project, with its source and license, as well as a record of AI usage.

## Downloaded

### raylib 6.0

* **Used for:** rendering, input, audio and window management
* **Author:** Ramon Santamaria (@raysan5) and contributors
* **Source:** <https://github.com/raysan5/raylib/archive/refs/tags/6.0.tar.gz> (release published 2026-04-23)
* **SHA-256:** `2b3ee1e2120c7a0796b33062c7e9a694dd8a8caa56a96319ac8c8ecf54a90d0b`
* **License:** zlib — <https://github.com/raysan5/raylib/blob/6.0/LICENSE>
* **How it is obtained:** CMake `FetchContent` (`cmake/Dependencies.cmake`) downloads and verifies the archive during configure and builds it as a static library under `build/_deps`. It is not committed to the repository.
* **Bundled libraries:** raylib ships with third-party code under its own permissive licenses, including GLFW (zlib), miniaudio, the stb libraries, glad and others. See `src/external/` in the raylib source for details.

Downloaded on 2026-10-09. The same archive was also downloaded once to a temporary folder to check the raylib 6.0 API and compute the hash above.

## Installed

Nothing has been installed. The tools below were already on the development machine and are listed only so the build can be reproduced:

* CMake 4.4.3
* Visual Studio 2022 Community 17.14 (MSVC 14.44) with Windows SDK 10.0.26100

## Assets

No third-party art, audio or fonts are used yet. The test scene is built from raylib's primitive shapes, and on-screen text uses raylib's built-in default font.

## AI Disclosure

| Model | Date | Description of usage |
| --- | --- | --- |
| claude-opus-5-5 | 2026-10-09 | I used the model to create the 2 example states and 2 entities for CP2. It was also used to set up the raylib and CMake files and logged raylib install in ATTRIBUTION.md. Lastly it updated README.md |
