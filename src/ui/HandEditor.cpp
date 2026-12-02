#include "ui/HandEditor.h"

#include "render/ViewModel.h"
#include "ui/UiFont.h"

#include <raymath.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace game
{
    namespace
    {
        constexpr int PanelWidth = 350;
        constexpr int Left = 12;
        constexpr int Top = 12;
        constexpr int RowHeight = 27;
        constexpr int LabelWidth = 92;
        constexpr int FieldWidth = 78;
        constexpr int FirstRow = Top + 74;
        constexpr int MostRows = 12;
        constexpr const char* ExportFile = "hand_pose_export.json";

        const Color Panel{ 18, 20, 22, 215 };
        const Color Box{ 44, 48, 52, 255 };
        const Color BoxHot{ 78, 92, 104, 255 };
        const Color Ink{ 225, 225, 215, 255 };
        const Color Faint{ 150, 152, 146, 255 };

        Rectangle TabBox(int index) { return { static_cast<float>(Left + index * 84), static_cast<float>(Top + 30), 78.0f, 26.0f }; }
        Rectangle ButtonBox(int index, int rows)
        {
            return { static_cast<float>(Left + index * 112), static_cast<float>(FirstRow + rows * RowHeight + 10), 104.0f, 28.0f };
        }
        bool Inside(Rectangle box, Vector2 p) { return CheckCollisionPointRec(p, box); }

        // A direction given in a frame (its axes in the world), turned in the world and given back in the frame.
        Vector3 TurnInFrame(Vector3 v, const Vector3 axes[3], Quaternion turn)
        {
            Vector3 world = Vector3Add(Vector3Add(Vector3Scale(axes[0], v.x), Vector3Scale(axes[1], v.y)), Vector3Scale(axes[2], v.z));
            world = Vector3RotateByQuaternion(world, turn);
            return Vector3Normalize({ Vector3DotProduct(world, axes[0]), Vector3DotProduct(world, axes[1]), Vector3DotProduct(world, axes[2]) });
        }

        void WriteGrip(std::ostringstream& out, const char* key, const HandGrip& g, bool last)
        {
            char text[1024];
            const auto degrees = [](const std::array<float, 3>& a, char* into, std::size_t size) {
                std::snprintf(into, size, "[ %.1f, %.1f, %.1f ]", a[0] * RAD2DEG, a[1] * RAD2DEG, a[2] * RAD2DEG);
            };
            char curl[64];
            char index[64];
            char ring[64];
            char pinky[64];
            char thumb[64];
            degrees(g.curl, curl, sizeof(curl));
            degrees(g.index, index, sizeof(index));
            degrees(g.ring, ring, sizeof(ring));
            degrees(g.pinky, pinky, sizeof(pinky));
            degrees(g.thumb, thumb, sizeof(thumb));
            std::snprintf(text, sizeof(text),
                          "        \"%s\": { \"wrist\": [ %.4f, %.4f, %.4f ], \"fingers\": [ %.3f, %.3f, %.3f ], \"palm\": [ %.3f, %.3f, %.3f ], "
                          "\"elbow\": [ %.2f, %.2f, %.2f ], \"curl\": %s, \"index\": %s, \"ring\": %s, \"pinky\": %s, \"thumb\": %s",
                          key, g.wrist.x, g.wrist.y, g.wrist.z, g.fingers.x, g.fingers.y, g.fingers.z, g.palm.x, g.palm.y, g.palm.z, g.elbow.x,
                          g.elbow.y, g.elbow.z, curl, index, ring, pinky, thumb);
            out << text;
            if (Vector3Length(g.thumbAim) > 1e-4f)
            {
                std::snprintf(text, sizeof(text), ", \"thumbAim\": [ %.2f, %.2f, %.2f ]", g.thumbAim.x, g.thumbAim.y, g.thumbAim.z);
                out << text;
            }
            if (Vector3Length(g.thumbTip) > 1e-4f)
            {
                std::snprintf(text, sizeof(text), ", \"thumbTip\": [ %.2f, %.2f, %.2f ]", g.thumbTip.x, g.thumbTip.y, g.thumbTip.z);
                out << text;
            }
            if (std::abs(g.spread - 1.0f) > 1e-3f)
            {
                std::snprintf(text, sizeof(text), ", \"spread\": %.2f", g.spread);
                out << text;
            }
            out << " }" << (last ? "" : ",") << "\n";
        }
    }

    HandGrip& HandEditor::Selected(FirearmDefinition& weapon) const
    {
        return grip == Grip::Left ? weapon.hands.left : (grip == Grip::Free ? weapon.hands.free : weapon.hands.right);
    }

    const HandGrip& HandEditor::Selected(const FirearmDefinition& weapon) const
    {
        return grip == Grip::Left ? weapon.hands.left : (grip == Grip::Free ? weapon.hands.free : weapon.hands.right);
    }

    int HandEditor::Rows(FirearmDefinition& weapon, Row* rows) const
    {
        HandGrip& g = Selected(weapon);
        constexpr float Metre = 0.0004f;         // Per pixel
        constexpr float Bend = 0.4f * DEG2RAD;   // Per pixel
        constexpr float Part = 0.004f;           // Of a direction, per pixel
        const auto joints = [&](const char* label, std::array<float, 3>& a) {
            return Row{ label, { { "1", &a[0], Bend, RAD2DEG, 0 }, { "2", &a[1], Bend, RAD2DEG, 0 }, { "3", &a[2], Bend, RAD2DEG, 0 } } };
        };
        const auto vector = [&](const char* label, Vector3& v, float perPixel) {
            return Row{ label, { { "x", &v.x, perPixel, 1.0f, 0 }, { "y", &v.y, perPixel, 1.0f, 0 }, { "z", &v.z, perPixel, 1.0f, 0 } } };
        };
        int count = 0;
        rows[count++] = vector("Wrist", g.wrist, Metre);
        rows[count++] = Row{ "Turn hand", { { "x", nullptr, Bend, 1.0f, 0 }, { "y", nullptr, Bend, 1.0f, 1 }, { "z", nullptr, Bend, 1.0f, 2 } } };
        rows[count++] = vector("Elbow", g.elbow, Part);
        rows[count++] = joints("Index", g.index);
        rows[count++] = joints("Middle", g.curl);
        rows[count++] = joints("Ring", g.ring);
        rows[count++] = joints("Little", g.pinky);
        rows[count++] = joints("Thumb", g.thumb);
        rows[count++] = vector("Thumb aim", g.thumbAim, Part);
        rows[count++] = vector("Thumb tip", g.thumbTip, Part);
        rows[count++] = Row{ "Spread", { { "", &g.spread, 0.004f, 1.0f, 0 }, { "", nullptr, 0.0f, 1.0f, -1 }, { "", nullptr, 0.0f, 1.0f, -1 } } };
        rows[count++] = vector("Weapon at", weapon.hipOffset, Metre);
        return count;
    }

    Rectangle HandEditor::FieldBox(int row, int column) const
    {
        return { static_cast<float>(Left + LabelWidth + column * (FieldWidth + 4)), static_cast<float>(FirstRow + row * RowHeight),
                 static_cast<float>(FieldWidth), static_cast<float>(RowHeight - 4) };
    }

    void HandEditor::Update(FirearmDefinition& weapon, const Camera3D& eyes, const Matrix& weaponFrame)
    {
        if (!started)
        {
            started = true;
            original = weapon;
        }
        if ((grip == Grip::Left && !weapon.twoHanded) || (grip == Grip::Free && !weapon.hands.hasFree))
        {
            grip = Grip::Right;
        }
        Row rows[MostRows];
        const int rowCount = Rows(weapon, rows);
        const Vector2 mouse = GetMousePosition();
        const Vector2 moved = GetMouseDelta();
        const bool overPanel = mouse.x < static_cast<float>(PanelWidth);
        const float fine = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT) ? 0.2f : 1.0f;

        // The frame the chosen grip's numbers are in: the weapon's, or the eye's for the free hand.
        const Matrix eyeFrame = MatrixInvert(GetCameraMatrix(eyes));
        const Matrix& frame = grip == Grip::Free ? eyeFrame : weaponFrame;
        const Vector3 axes[3] = { Vector3Normalize({ frame.m0, frame.m1, frame.m2 }), Vector3Normalize({ frame.m4, frame.m5, frame.m6 }),
                                  Vector3Normalize({ frame.m8, frame.m9, frame.m10 }) };
        HandGrip& g = Selected(weapon);
        const auto turnHand = [&](Vector3 worldAxis, float angle) {
            const Quaternion turn = QuaternionFromAxisAngle(worldAxis, angle);
            g.fingers = TurnInFrame(g.fingers, axes, turn);
            g.palm = TurnInFrame(g.palm, axes, turn);
        };

        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            dragRow = -1;
            draggingHand = false;
            if (overPanel)
            {
                const Grip tabs[3] = { Grip::Right, Grip::Left, Grip::Free };
                const bool there[3] = { true, weapon.twoHanded, weapon.hands.hasFree };
                for (int i = 0; i < 3; ++i)
                {
                    if (there[i] && Inside(TabBox(i), mouse))
                    {
                        grip = tabs[i];
                    }
                }
                for (int row = 0; row < rowCount; ++row)
                {
                    for (int column = 0; column < 3; ++column)
                    {
                        if (Inside(FieldBox(row, column), mouse) && (rows[row].fields[column].value != nullptr || rows[row].fields[column].turn >= 0))
                        {
                            dragRow = row;
                            dragColumn = column;
                        }
                    }
                }
                if (Inside(ButtonBox(0, rowCount), mouse))
                {
                    Export(weapon);
                }
                else if (Inside(ButtonBox(1, rowCount), mouse))
                {
                    Selected(weapon) = Selected(original);
                    weapon.hipOffset = original.hipOffset;
                    message = "Put back as loaded";
                    messageUntil = GetTime() + 3.0;
                }
                else if (Inside(ButtonBox(2, rowCount), mouse))
                {
                    showHelp = !showHelp;
                }
            }
            else
            {
                draggingHand = true;
            }
        }
        if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT))
        {
            dragRow = -1;
            draggingHand = false;
        }

        if (dragRow >= 0 && dragRow < rowCount)
        {
            const Field& field = rows[dragRow].fields[dragColumn];
            const float change = moved.x * field.perPixel * fine;
            if (field.value == &g.spread)
            {
                g.spread = std::clamp(g.spread + change, 0.0f, 1.5f);
            }
            else if (field.value != nullptr)
            {
                *field.value += change;
            }
            else
            {
                turnHand(axes[field.turn], change);
            }
        }

        const Vector3 centre{ weaponFrame.m12, weaponFrame.m13, weaponFrame.m14 };
        const Camera3D looking = HandInspectionCamera(eyes, centre, orbit);
        const Vector3 forward = Vector3Normalize(Vector3Subtract(looking.target, looking.position));
        const Vector3 right = Vector3Normalize(Vector3CrossProduct(forward, looking.up));
        const Vector3 up = Vector3CrossProduct(right, forward);
        if (draggingHand)
        {
            if (IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL))
            {
                // Turned like a ball under the pointer.
                turnHand(up, moved.x * 0.4f * DEG2RAD * fine);
                turnHand(right, moved.y * 0.4f * DEG2RAD * fine);
            }
            else if (IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT))
            {
                turnHand(forward, moved.x * 0.4f * DEG2RAD * fine); // Rolled about the line of sight
            }
            else
            {
                // Moved across the view: a pixel is this many metres at the weapon's distance.
                const float metres = 2.0f * orbit.z * std::tan(looking.fovy * DEG2RAD * 0.5f) / static_cast<float>(std::max(GetScreenHeight(), 1));
                const Vector3 shift = Vector3Add(Vector3Scale(right, moved.x * metres * fine), Vector3Scale(up, -moved.y * metres * fine));
                g.wrist.x += Vector3DotProduct(shift, axes[0]);
                g.wrist.y += Vector3DotProduct(shift, axes[1]);
                g.wrist.z += Vector3DotProduct(shift, axes[2]);
            }
        }
        if (!overPanel || IsMouseButtonDown(MOUSE_BUTTON_RIGHT))
        {
            if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT))
            {
                orbit.x -= moved.x * 0.35f;
                orbit.y = std::clamp(orbit.y + moved.y * 0.35f, -89.0f, 89.0f);
            }
            orbit.z = std::clamp(orbit.z * (1.0f - GetMouseWheelMove() * 0.1f), 0.12f, 2.5f);
        }
        if ((IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL)) && IsKeyPressed(KEY_S))
        {
            Export(weapon);
        }
        // Views: from the player's eye, the front, either side, above and below.
        const std::pair<int, Vector2> views[] = { { KEY_ONE, { 0.0f, 0.0f } },   { KEY_TWO, { 180.0f, 10.0f } }, { KEY_THREE, { -90.0f, 5.0f } },
                                                  { KEY_FOUR, { 90.0f, 5.0f } }, { KEY_FIVE, { 0.0f, 85.0f } },  { KEY_SIX, { 0.0f, -85.0f } } };
        for (const auto& [key, angles] : views)
        {
            if (IsKeyPressed(key))
            {
                orbit.x = angles.x;
                orbit.y = angles.y;
            }
        }
    }

    void HandEditor::Draw(const FirearmDefinition& weapon) const
    {
        FirearmDefinition copy = weapon; // (Rows() hands out pointers into it; only read here)
        Row rows[MostRows];
        const int rowCount = Rows(copy, rows);
        const Vector2 mouse = GetMousePosition();
        const int height = FirstRow + rowCount * RowHeight + 50 + (showHelp ? 216 : 0) + (GetTime() < messageUntil ? 22 : 0);
        DrawRectangle(0, 0, PanelWidth, height + 8, Panel);
        DrawUiText(weapon.name.c_str(), Left, Top, 20, Ink);

        const char* tabNames[3] = { "Right", "Left", "Free" };
        const Grip tabs[3] = { Grip::Right, Grip::Left, Grip::Free };
        const bool there[3] = { true, weapon.twoHanded, weapon.hands.hasFree };
        for (int i = 0; i < 3; ++i)
        {
            if (!there[i])
            {
                continue;
            }
            const Rectangle box = TabBox(i);
            DrawRectangleRec(box, grip == tabs[i] ? BoxHot : Box);
            DrawUiText(tabNames[i], static_cast<int>(box.x) + 10, static_cast<int>(box.y) + 5, 16, Ink);
        }

        for (int row = 0; row < rowCount; ++row)
        {
            DrawUiText(rows[row].label, Left, FirstRow + row * RowHeight + 3, 16, Ink);
            for (int column = 0; column < 3; ++column)
            {
                const Field& field = rows[row].fields[column];
                if (field.value == nullptr && field.turn < 0)
                {
                    continue; // Nothing in this place
                }
                const Rectangle box = FieldBox(row, column);
                const bool hot = (dragRow == row && dragColumn == column) || (dragRow < 0 && Inside(box, mouse));
                DrawRectangleRec(box, hot ? BoxHot : Box);
                DrawUiText(field.label, static_cast<int>(box.x) + 5, static_cast<int>(box.y) + 4, 14, Faint);
                char text[32];
                if (field.value != nullptr)
                {
                    std::snprintf(text, sizeof(text), field.shown > 1.5f ? "%.0f" : "%.3f", *field.value * field.shown);
                }
                else
                {
                    std::snprintf(text, sizeof(text), "<  >");
                }
                DrawUiText(text, static_cast<int>(box.x + box.width) - MeasureUiText(text, 15) - 6, static_cast<int>(box.y) + 4, 15, Ink);
            }
        }

        const char* buttons[3] = { "Export", "Put back", "?" };
        for (int i = 0; i < 3; ++i)
        {
            const Rectangle box = ButtonBox(i, rowCount);
            DrawRectangleRec(box, Inside(box, mouse) ? BoxHot : Box);
            DrawUiText(buttons[i], static_cast<int>(box.x) + 12, static_cast<int>(box.y) + 6, 16, Ink);
        }
        int y = FirstRow + rowCount * RowHeight + 48;
        if (GetTime() < messageUntil)
        {
            DrawUiText(message.c_str(), Left, y, 15, Ink);
            y += 22;
        }
        if (showHelp)
        {
            const char* lines[] = { "Drag a number left or right to change it (Shift: finely).",
                                    "Drag in the view: move the hand.",
                                    "Ctrl + drag: turn the hand.  Alt + drag: roll it.",
                                    "Right button: look round.  Wheel: nearer, further.",
                                    "1 your own view, 2 front, 3 4 sides, 5 above, 6 below.",
                                    "Joints 1 2 3 run from the knuckle to the tip (degrees).",
                                    "Spread: 1 fingers fanned as the skeleton has them, 0 together.",
                                    "Thumb aim / tip: where its first bone and the rest point",
                                    "(along the fingers, towards the index, out of the palm).",
                                    "Export (Ctrl+S) writes hand_pose_export.json." };
            for (const char* line : lines)
            {
                DrawUiText(line, Left, y, 14, Faint);
                y += 20;
            }
        }
    }

    std::string HandPoseJson(const FirearmDefinition& weapon)
    {
        std::ostringstream out;
        char text[160];
        out << "{\n";
        out << "    \"item\": \"" << weapon.item << "\",\n";
        std::snprintf(text, sizeof(text), "    \"hipOffset\": [ %.4f, %.4f, %.4f ],\n", weapon.hipOffset.x, weapon.hipOffset.y, weapon.hipOffset.z);
        out << text;
        out << "    \"hands\": {\n";
        const bool left = weapon.twoHanded;
        const bool free = weapon.hands.hasFree;
        WriteGrip(out, "right", weapon.hands.right, !left && !free);
        if (left)
        {
            WriteGrip(out, "left", weapon.hands.left, !free);
        }
        if (free)
        {
            WriteGrip(out, "free", weapon.hands.free, true);
        }
        out << "    }\n}\n";
        return out.str();
    }

    void HandEditor::Export(const FirearmDefinition& weapon)
    {
        const std::string text = HandPoseJson(weapon);
        std::ofstream file(ExportFile, std::ios::binary | std::ios::trunc);
        file << text;
        const bool written = file.good();
        SetClipboardText(text.c_str());
        message = written ? std::string("Written to ") + ExportFile + " (and copied)" : std::string("Could not write ") + ExportFile;
        messageUntil = GetTime() + 5.0;
    }
}
