#pragma once

#include "data/CombatData.h"

#include <raylib.h>

#include <string>

namespace game
{
    // Development tool (--hand-editor): shows the held weapon and the hands
    // on it from any side, and lets the grips be changed by dragging: the
    // hand moved and turned in the view, and every number of a grip (where
    // the wrist is, each finger joint's bend, where the thumb points, where
    // the weapon is held) dragged left and right. What it exports is the
    // weapon's "hands" as data/weapons.json has them, written to
    // hand_pose_export.json (tools/apply_hand_pose.py puts that into
    // weapons.json).
    //
    // A grip's numbers are in a frame: the weapon's own for the hands on it,
    // the eye's for a free hand (FirearmHands::free).
    // What the editor exports: the weapon's item key, where it is held and
    // its grips, as data/weapons.json writes them (angles in degrees).
    std::string HandPoseJson(const FirearmDefinition& weapon);

    class HandEditor
    {
    public:
        // Where the weapon and the eye are this frame (both to the world),
        // and the player's own camera. Changes `weapon` as things are dragged.
        void Update(FirearmDefinition& weapon, const Camera3D& eyes, const Matrix& weaponFrame);
        void Draw(const FirearmDefinition& weapon) const;

        // Where to look at the hands from: degrees round to the right,
        // degrees up, metres away (see Renderer::InspectHands).
        Vector3 Orbit() const { return orbit; }

    private:
        enum class Grip { Right, Left, Free };
        struct Field
        {
            const char* label;
            float* value;      // nullptr: a turn of the whole hand (see `turn`)
            float perPixel;    // What a pixel's drag changes it by
            float shown;       // What it is multiplied by to show (radians as degrees)
            int turn;          // 0 = x, 1 = y, 2 = z of the grip's frame
        };
        struct Row
        {
            const char* label;
            Field fields[3];
        };

        HandGrip& Selected(FirearmDefinition& weapon) const;
        const HandGrip& Selected(const FirearmDefinition& weapon) const;
        int Rows(FirearmDefinition& weapon, Row* rows) const;
        Rectangle FieldBox(int row, int column) const;
        void Export(const FirearmDefinition& weapon);

        Vector3 orbit{ 0.0f, 10.0f, 0.5f };
        Grip grip = Grip::Right;
        int dragRow = -1; // The number being dragged (-1: none)
        int dragColumn = -1;
        bool draggingHand = false; // The hand itself, in the view
        bool showHelp = false;
        bool started = false;
        FirearmDefinition original; // As it was loaded (Reset)
        std::string message;        // What the last export or reset did
        double messageUntil = 0.0;
    };
}
