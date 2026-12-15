#pragma once

// Stand-in for Kerf's config.h: sdl_input.h (copied unchanged from Kerf) includes it for the pad
// settings, which are all it uses from there. Kerf's defaults.

#include "input.h"

namespace kerf::ui
{
    struct Config
    {
        bool swapAB = false;         // flip A/B (a pad that reports Xbox positions vs Nintendo labels)
        bool swapXY = false;

        // Raw-joystick fallback, used only when SDL has no controller mapping for the device.
        int joyAxis[4] = { 0, 1, 2, 3 };               // left X, left Y, right X, right Y
        int joyButton[kBtnCount] = { -1, -1, -1, -1,   // Up Down Left Right (a hat is used when -1)
                                      0, 1, 2, 3,      // A B X Y
                                      4, 5, 8, 9,      // L1 R1 L2 R2
                                      7, 6 };          // Start Select
    };
}
