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

    // The same in another typeface, with `spacing` pixels more between the
    // letters: `face` is a font file's name ("pala.ttf"), looked for in
    // assets/fonts/ and then among the system's fonts. Where it is not found
    // the text is drawn as DrawUiText() draws it. For the title screen;
    // everything else is in the interface's own typeface.
    void DrawFaceText(const char* face, const char* text, int x, int y, int size, float spacing, Color colour);
    int MeasureFaceText(const char* face, const char* text, int size, float spacing);

    void UnloadUiFonts();
}
