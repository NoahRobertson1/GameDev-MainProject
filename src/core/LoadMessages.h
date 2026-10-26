#pragma once

#include <string>
#include <vector>

namespace game
{
    // What went wrong while loading a data file. Wrong types, missing
    // required values and unknown names are errors: the loader returns
    // nothing and `error` says what and where, e.g.
    // "locations/farmhouse.json: objects[3].size: expected 3 numbers".
    // Unrecognised keys (usually typos) are reported in `warnings`.
    struct LoadMessages
    {
        std::string error;
        std::vector<std::string> warnings;
    };
}
