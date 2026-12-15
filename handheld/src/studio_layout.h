#pragma once

// Where things are on the 640x480 screen, and the colours (the web studio's dark theme).

#include <cstdint>
#include <string>

#include "canvas.h"

namespace voltaseq::layout
{
    constexpr int kWidth = 640;
    constexpr int kHeight = 480;

    constexpr int kTopH = 26;                       // title, transport, tempo, MIDI
    constexpr int kTracksY = kTopH;                 // the track tabs
    constexpr int kTracksH = 24;
    constexpr int kRulerY = kTracksY + kTracksH;    // bar numbers
    constexpr int kRulerH = 14;
    constexpr int kRollY = kRulerY + kRulerH;       // the piano roll
    constexpr int kRowH = 14;
    constexpr int kRows = 27;
    constexpr int kRollH = kRows * kRowH;
    constexpr int kKeysW = 40;                      // note names on the left
    constexpr int kRollX = kKeysW;
    constexpr int kRollW = kWidth - kRollX;
    constexpr int kBottomY = kRollY + kRollH;       // cursor information and button hints
    constexpr int kBottomH = kHeight - kBottomY;

    constexpr double kGridPx = 20.0;                // one grid step is this wide: the zoom follows the grid

    inline double pxPerBeat (double grid) noexcept { return kGridPx / grid; }
    inline double visibleBeats (double grid) noexcept { return kRollW / pxPerBeat (grid); }

    using kerf::ui::rgb;

    // studio.css, dark theme
    constexpr uint32_t bgMain     = rgb (0x11, 0x13, 0x15);
    constexpr uint32_t bgPanel    = rgb (0x1a, 0x1d, 0x20);
    constexpr uint32_t bgControl  = rgb (0x25, 0x29, 0x2d);
    constexpr uint32_t bgLighter  = rgb (0x30, 0x36, 0x3b);
    constexpr uint32_t bgRoll     = rgb (0x17, 0x1a, 0x1d);
    constexpr uint32_t blackKeyRow = rgb (0x14, 0x16, 0x19);
    constexpr uint32_t border     = rgb (0x34, 0x3a, 0x40);
    constexpr uint32_t borderSoft = rgb (0x25, 0x2b, 0x30);
    constexpr uint32_t text       = rgb (0xe6, 0xe9, 0xec);
    constexpr uint32_t textDim    = rgb (0x9c, 0xa5, 0xad);
    constexpr uint32_t textFaint  = rgb (0x5c, 0x65, 0x6d);
    constexpr uint32_t accent     = rgb (0xb7, 0xed, 0x82);   // lime
    constexpr uint32_t accentDark = rgb (0x30, 0x3d, 0x28);
    constexpr uint32_t edit       = rgb (0xd4, 0xf6, 0xad);   // playhead, cursor
    constexpr uint32_t warning    = rgb (0xe9, 0xbb, 0x6c);
    constexpr uint32_t danger     = rgb (0xf1, 0x7e, 0x88);

    // "#b7ed82" -> colour; anything else gives the accent.
    inline uint32_t parseColour (const std::string& css) noexcept
    {
        if (css.size() != 7 || css[0] != '#')
            return accent;

        unsigned v = 0;

        for (size_t i = 1; i < 7; ++i)
        {
            const char c = css[i];
            v <<= 4;

            if (c >= '0' && c <= '9') v |= (unsigned) (c - '0');
            else if (c >= 'a' && c <= 'f') v |= (unsigned) (c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= (unsigned) (c - 'A' + 10);
            else return accent;
        }

        return 0xFF000000u | v;
    }
}
