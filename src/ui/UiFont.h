#pragma once

#include <raylib.h>

namespace game
{
    // The typeface all on-screen text is drawn in: Arial, from the system's
    // fonts (assets/fonts/ui.ttf instead, if there is one), or raylib's own
    // pixel font where neither is found. Each size is drawn from its own
    // glyphs, made the first time it is used, so text is sharp at any size.
    // Drawing needs the window; call UnloadUiFonts() before it closes.

    // As raylib's DrawText() / MeasureText(): `size` is the line height in pixels.
    void DrawUiText(const char* text, int x, int y, int size, Color colour);
    int MeasureUiText(const char* text, int size);

    void UnloadUiFonts();
}
