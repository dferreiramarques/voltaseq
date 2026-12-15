#pragma once

// Stand-in for Kerf's app.h: sdl_input.h (copied unchanged from Kerf) includes it for InputDebug,
// which is all it uses from there. The VoltaSeq UI is in ../src/studio.h.

#include <string>

namespace kerf::ui
{
    struct InputDebug
    {
        std::string deviceName;            // empty = no gamepad attached
        bool isController = false;         // true: SDL has a button mapping; false: raw joystick fallback
        int axes = 0, buttons = 0, hats = 0;
        float axis[8] = {};
        unsigned long long buttonMask = 0; // raw joystick buttons currently down
        int lastButton = -1;               // last raw button number pressed
        std::string lastControllerButton;  // SDL's name for it, e.g. "a" or "dpup"
    };
}
