"""Puts what the hand editor exported into data/weapons.json.

    python tools/apply_hand_pose.py [hand_pose_export.json] [data/weapons.json]

The hand editor (tools/hand_editor.bat, or game.exe --hand-editor --hold ITEM)
writes hand_pose_export.json: a weapon's item key, where it is held
("hipOffset") and its grips ("hands": right, left, free). This replaces those
lines of that weapon in weapons.json and leaves everything else (the comments,
the other weapons, the rifle's bolt and loading grips) as it is. Run it from
the repository's root. Standard library only.
"""
import json
import re
import sys


def numbers(values):
    return "[ " + ", ".join(("%.4f" % v).rstrip("0").rstrip(".") if v != int(v) else "%d" % v for v in values) + " ]"


def grip_line(key, grip, indent, comma):
    order = ["wrist", "fingers", "palm", "elbow", "curl", "index", "ring", "pinky", "thumb", "thumbAim", "thumbTip"]
    parts = ['"%s": %s' % (name, numbers(grip[name])) for name in order if name in grip]
    if "spread" in grip:
        parts.append('"spread": %s' % numbers([grip["spread"]])[2:-2])
    return '%s"%s": { %s }%s' % (indent, key, ", ".join(parts), "," if comma else "")


def main():
    export_path = sys.argv[1] if len(sys.argv) > 1 else "hand_pose_export.json"
    weapons_path = sys.argv[2] if len(sys.argv) > 2 else "data/weapons.json"
    with open(export_path, encoding="utf-8") as file:
        export = json.load(file)
    with open(weapons_path, encoding="utf-8", newline="") as file:
        text = file.read()
    newline = "\r\n" if "\r\n" in text else "\n"
    lines = text.split(newline)

    # The weapon's section: from the line that names its item to the end of its "hands".
    item = re.compile(r'^\s*"item"\s*:\s*"%s"' % re.escape(export["item"]))
    starts = [i for i, line in enumerate(lines) if item.match(line)]
    if len(starts) != 1:
        sys.exit('%s: expected one weapon with "item": "%s", found %d' % (weapons_path, export["item"], len(starts)))
    start = starts[0]
    hands = next((i for i in range(start, len(lines)) if re.match(r'^\s*"hands"\s*:\s*\{', lines[i])), None)
    if hands is None:
        sys.exit("%s: that weapon has no \"hands\"" % weapons_path)
    end = next(i for i in range(hands + 1, len(lines)) if re.match(r"^\s*\}", lines[i]))  # Grips are one line each
    changed = []

    if "hipOffset" in export:
        for i in range(start, hands):
            match = re.match(r'^(\s*)"hipOffset"\s*:\s*\[[^\]]*\](.*)$', lines[i])
            if match:
                lines[i] = '%s"hipOffset": %s%s' % (match.group(1), numbers(export["hipOffset"]), match.group(2))
                changed.append("hipOffset")
                break

    indent = re.match(r"^(\s*)", lines[hands]).group(1) + "    "
    for key, grip in export["hands"].items():
        found = next((i for i in range(hands + 1, end) if re.match(r'^\s*"%s"\s*:' % re.escape(key), lines[i])), None)
        if found is not None:
            lines[found] = grip_line(key, grip, re.match(r"^(\s*)", lines[found]).group(1), lines[found].rstrip().endswith(","))
        else:
            # A grip the file did not have yet: before whatever ends the section (its last line gets a comma if it lacks one).
            last = end - 1
            if not lines[last].rstrip().endswith(","):
                lines[last] = lines[last].rstrip() + ","
            lines.insert(end, grip_line(key, grip, indent, False))
            end += 1
        changed.append(key)

    with open(weapons_path, "w", encoding="utf-8", newline="") as file:
        file.write(newline.join(lines))
    print("%s: %s of \"%s\" updated from %s" % (weapons_path, ", ".join(changed), export["item"], export_path))


if __name__ == "__main__":
    main()
