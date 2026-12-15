// Drawing the Studio: top bar, track tabs, piano roll, bottom bar, menu and file list.

#include <algorithm>
#include <cmath>

#include "studio.h"
#include "studio_layout.h"

namespace voltaseq
{
    using kerf::ui::Canvas;
    using kerf::ui::withAlpha;
    using namespace layout;

    namespace
    {
        constexpr int kChar = 8;

        // Cut to `chars` characters, with a dot at the end when something was cut.
        std::string fit (const std::string& s, int chars)
        {
            if (chars <= 0)
                return {};

            if (Canvas::glyphCount (s) <= chars)
                return s;

            // Cut on a character boundary (the text is UTF-8).
            std::string out;
            int n = 0;

            for (size_t i = 0; i < s.size() && n < chars - 1;)
            {
                const auto c = (unsigned char) s[i];
                const size_t len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : 4;
                out += s.substr (i, len);
                i += len;
                ++n;
            }

            return out + ".";
        }

        void textRight (Canvas& c, int right, int y, const std::string& s, uint32_t colour)
        {
            c.drawText (right - Canvas::textWidth (s), y, s, colour);
        }

        bool blackKey (int note)
        {
            const int pc = note % 12;
            return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
        }

        void playIcon (Canvas& c, int x, int y, bool playing)
        {
            if (playing)
                c.fillTriangle (x, y, x, y + 10, x + 9, y + 5, accent);
            else
                c.fillRect (x, y + 1, 9, 9, textDim);
        }
    }

    void Studio::draw (Canvas& c) const
    {
        c.clear (bgMain);
        drawTop (c);
        drawTracks (c);
        drawRoll (c);
        drawBottom (c);

        if (screen_ == Screen::menu)
            drawMenu (c);
        else if (screen_ == Screen::files)
            drawFiles (c);
    }

    void Studio::drawTop (Canvas& c) const
    {
        c.fillRect (0, 0, kWidth, kTopH, bgPanel);
        c.hline (0, kTopH - 1, kWidth, border);

        int x = 8;
        const int y = 9;
        c.fillRect (x, y, 8, 8, accent);
        x = c.drawText (x + 14, y, "VoltaSeq", text) + 18;

        const bool playing = player_.playing();
        playIcon (c, x, y - 1, playing);
        x = c.drawText (x + 16, y, playing ? positionLabel (player_.loopPosition()) : "Stopped", playing ? accent : textDim) + 18;

        x = c.drawText (x, y, formatBpm(), text) + 14;
        x = c.drawText (x, y, std::to_string (project_.loopBars) + (project_.loopBars == 1 ? " bar" : " bars"), textDim) + 14;

        if (clock_)
            c.drawText (x, y, "CLK", textDim);

        // MIDI and the file, on the right.
        const int outs = (int) outputs().size();
        const int ins = host_.inputCount ? host_.inputCount() : 0;
        const std::string midi = "OUT " + std::to_string (outs) + "  IN " + std::to_string (ins);
        textRight (c, kWidth - 8, y, midi, outs > 0 ? accent : warning);

        std::string name = file_.empty() ? std::string ("untitled") : file_.substr (file_.find_last_of ("/\\") == std::string::npos ? 0 : file_.find_last_of ("/\\") + 1);

        if (name.size() > 4 && name.substr (name.size() - 4) == ".zip")
            name.resize (name.size() - 4);

        const int nameRight = kWidth - 8 - Canvas::textWidth (midi) - 16;
        const int room = (nameRight - x - 40) / kChar;
        textRight (c, nameRight, y, fit ((dirty_ ? "*" : "") + name, room), textFaint);
    }

    void Studio::drawTracks (Canvas& c) const
    {
        c.fillRect (0, kTracksY, kWidth, kTracksH, bgMain);
        c.hline (0, kTracksY + kTracksH - 1, kWidth, border);

        const int n = (int) project_.tracks.size();
        const int w = std::clamp (kWidth / std::max (1, n), 64, 160);

        // Scroll the tabs so that the active one shows.
        int activeIndex = 0;

        for (int i = 0; i < n; ++i)
            if (project_.tracks[(size_t) i].id == project_.activeId)
                activeIndex = i;

        const int perScreen = std::max (1, kWidth / w);
        const int first = std::clamp (activeIndex - perScreen + 1, 0, std::max (0, n - perScreen));

        for (int i = first; i < n && (i - first) * w < kWidth; ++i)
        {
            const auto& t = project_.tracks[(size_t) i];
            const int x = (i - first) * w;
            const bool isActive = t.id == project_.activeId;
            const uint32_t colour = parseColour (t.color);

            if (isActive)
            {
                c.fillRect (x, kTracksY, w, kTracksH - 1, bgControl);
                c.fillRect (x, kTracksY + kTracksH - 3, w, 2, colour);
            }

            c.vline (x + w - 1, kTracksY + 4, kTracksH - 9, border);
            c.fillRect (x + 6, kTracksY + 8, 6, 6, t.muted ? textFaint : colour);

            const std::string tail = t.muted ? " M" : "";
            const int room = (w - 24) / kChar;
            c.drawText (x + 18, kTracksY + 8, fit (t.name, room - (int) tail.size()) + tail, isActive ? text : (t.muted ? textFaint : textDim));
        }
    }

    void Studio::drawRoll (Canvas& c) const
    {
        const double ppb = pxPerBeat (grid_);
        const double loop = project_.loopBeats();
        const int top = kRollY;
        const auto beatX = [&] (double b) { return kRollX + (int) std::lround ((b - firstBeat_) * ppb); };
        const auto rowY = [&] (int note) { return top + (lowNote_ + kRows - 1 - note) * kRowH; };

        // ruler
        c.fillRect (0, kRulerY, kWidth, kRulerH, bgPanel);
        c.hline (0, kRulerY + kRulerH - 1, kWidth, border);
        c.setClip (kRollX, kRulerY, kRollW, kRulerH);

        for (int beat = (int) std::floor (firstBeat_); beat <= (int) std::ceil (firstBeat_ + visibleBeats (grid_)) && beat < loop; ++beat)
        {
            const int x = beatX (beat);

            if (beat % kBeatsPerBar == 0)
            {
                c.vline (x, kRulerY, kRulerH - 1, border);
                c.drawText (x + 3, kRulerY + 3, std::to_string (beat / kBeatsPerBar + 1), textDim);
            }
            else if (ppb >= 20)
            {
                c.vline (x, kRulerY + kRulerH - 5, 4, border);
            }
        }

        c.resetClip();

        // rows and keys
        for (int row = 0; row < kRows; ++row)
        {
            const int note = lowNote_ + kRows - 1 - row;
            const int y = top + row * kRowH;
            const bool black = blackKey (note);

            c.fillRect (kRollX, y, kRollW, kRowH, black ? blackKeyRow : bgRoll);
            c.hline (kRollX, y + kRowH - 1, kRollW, note % 12 == 0 ? border : borderSoft);

            c.fillRect (0, y, kKeysW, kRowH, black ? bgControl : bgPanel);
            c.hline (0, y + kRowH - 1, kKeysW, borderSoft);

            if (note % 12 == 0 || note == cursorNote_)
                c.drawText (4, y + 3, noteLabel (note), note == cursorNote_ ? edit : accent);
            else if (! black)
                c.drawText (4, y + 3, noteLabel (note), textFaint);
        }

        c.vline (kKeysW - 1, top, kRollH, border);
        c.setClip (kRollX, top, kRollW, kRollH);

        // grid lines: every grid step, every beat, every bar
        const double first = std::floor (firstBeat_ / grid_) * grid_;

        for (double b = first; b <= firstBeat_ + visibleBeats (grid_) + grid_; b += grid_)
        {
            const int x = beatX (b);
            const double inBeat = b - std::floor (b + 1e-9);
            const bool bar = std::fmod (b + 1e-9, (double) kBeatsPerBar) < 1e-6;
            const bool beat = inBeat < 1e-6;

            if (bar) c.vline (x, top, kRollH, border);
            else if (beat) c.vline (x, top, kRollH, withAlpha (border, 170));
            else c.vline (x, top, kRollH, withAlpha (borderSoft, 160));
        }

        // past the loop's end
        const int endX = beatX (loop);

        if (endX < kWidth)
        {
            c.fillRect (endX, top, kWidth - endX, kRollH, withAlpha (bgMain, 200));
            c.vline (endX, top, kRollH, accentDark);
        }

        // the other tracks' notes, faintly, then the active track's
        for (const auto& t : project_.tracks)
        {
            if (t.id == project_.activeId)
                continue;

            const uint32_t colour = withAlpha (parseColour (t.color), 60);

            for (const auto& n : t.notes)
            {
                if (n.note < lowNote_ || n.note >= lowNote_ + kRows)
                    continue;

                const int x0 = beatX (n.startBeat), x1 = beatX (n.endBeat());
                c.strokeRect (x0, rowY (n.note) + 2, std::max (2, x1 - x0), kRowH - 4, colour);
            }
        }

        const auto& active = activeTrack();
        const uint32_t colour = parseColour (active.color);
        const int under = noteAtCursor();

        for (size_t i = 0; i < active.notes.size(); ++i)
        {
            const auto& n = active.notes[i];

            if (n.note < lowNote_ || n.note >= lowNote_ + kRows)
                continue;

            const int x0 = beatX (n.startBeat), x1 = beatX (n.endBeat());
            const int y = rowY (n.note);
            const int alpha = 110 + n.velocity;   // louder notes are brighter
            c.fillRect (x0 + 1, y + 1, std::max (2, x1 - x0 - 1), kRowH - 2, active.muted ? withAlpha (textFaint, alpha) : withAlpha (colour, std::min (alpha, 255)));

            if ((int) i == under)
                c.strokeRect (x0, y, std::max (3, x1 - x0 + 1), kRowH, edit);
        }

        // the cursor: a cell of the grid (or the note under it, outlined above)
        if (under < 0)
        {
            const int x = beatX (cursorBeat_);
            const int w = std::max (3, (int) std::lround (newLength_ * ppb));
            c.strokeRect (x, rowY (cursorNote_), w + 1, kRowH, withAlpha (edit, 120));
            c.strokeRect (x, rowY (cursorNote_), (int) kGridPx + 1, kRowH, edit);
        }

        // the playhead
        if (player_.playing())
        {
            const int x = beatX (player_.loopPosition());
            c.vline (x, top, kRollH, edit);
        }

        c.resetClip();
    }

    std::string Studio::formatBpm() const
    {
        char buf[32];
        std::snprintf (buf, sizeof buf, "%g BPM", project_.bpm);
        return buf;
    }

    void Studio::drawBottom (Canvas& c) const
    {
        const int y = kBottomY;
        c.fillRect (0, y, kWidth, kBottomH, bgPanel);
        c.hline (0, y, kWidth, border);

        // what is under the cursor
        const auto& t = activeTrack();
        const int under = noteAtCursor();
        std::string info = noteLabel (cursorNote_) + "  " + positionLabel (cursorBeat_);

        if (under >= 0)
        {
            const auto& n = t.notes[(size_t) under];
            info += "  note " + lengthLabel (n.durBeats) + "  vel " + std::to_string (n.velocity);
        }
        else
        {
            info += "  new " + lengthLabel (newLength_);
        }

        info += "  grid " + lengthLabel (grid_);
        c.drawText (8, y + 7, info, text);
        textRight (c, kWidth - 8, y + 7, fit ("ch" + std::to_string (t.channel + 1) + "  " + outputLabel (t), 30), textDim);

        // button hints, or what just happened
        if (toastLeft_ > 0 && ! toast_.empty())
        {
            c.drawText (8, y + 21, fit (toast_, (kWidth - 16) / kChar), accent);
            return;
        }

        std::string hints;

        if (xHeld_)
            hints = "X+LEFT/RIGHT length   X+UP/DOWN velocity";
        else if (yHeld_)
            hints = "Y+LEFT/RIGHT bar   Y+UP/DOWN octave   Y+B redo";
        else
            hints = std::string (under >= 0 ? "A delete" : "A note") + "  X len  Y jump  L1/R1 track  L2/R2 grid  B undo  START play  SEL menu";

        c.drawText (8, y + 21, fit (hints, (kWidth - 16) / kChar), textFaint);
    }

    void Studio::drawMenu (Canvas& c) const
    {
        const auto lines = menuLines();
        const int w = 440, rowH = 16;
        const int visible = 22;
        const int h = 34 + visible * rowH;
        const int x = (kWidth - w) / 2, y = (kHeight - h) / 2;

        c.fillRect (0, 0, kWidth, kHeight, withAlpha (bgMain, 150));
        c.fillRect (x, y, w, h, bgPanel);
        c.strokeRect (x, y, w, h, border);
        c.drawText (x + 12, y + 10, "Menu", accent);
        textRight (c, x + w - 12, y + 10, "B close", textFaint);

        // Scroll so the cursor shows.
        int topIndex = std::clamp (menuIndex_ - visible + 3, 0, std::max (0, (int) lines.size() - visible));

        for (int i = 0; i < visible && topIndex + i < (int) lines.size(); ++i)
        {
            const int index = topIndex + i;
            const std::string& line = lines[(size_t) index];
            const int ry = y + 28 + i * rowH;

            if (line.rfind ("# ", 0) == 0)
            {
                c.drawText (x + 12, ry + 5, fit (line.substr (2), (w - 24) / kChar), textDim);
                c.hline (x + 12, ry + rowH - 1, w - 24, borderSoft);
                continue;
            }

            const bool selected = index == menuIndex_;

            if (selected)
                c.fillRect (x + 4, ry + 1, w - 8, rowH - 1, accentDark);

            const auto colon = line.find (": ");
            const std::string label = colon == std::string::npos ? line : line.substr (0, colon);
            const std::string value = colon == std::string::npos ? std::string() : line.substr (colon + 2);
            c.drawText (x + 20, ry + 5, label, selected ? text : textDim);

            if (! value.empty())
                textRight (c, x + w - 16, ry + 5, fit (selected ? "< " + value + " >" : value, 26), selected ? accent : text);
        }
    }

    void Studio::drawFiles (Canvas& c) const
    {
        const int w = 520, rowH = 16, visible = 22;
        const int h = 34 + visible * rowH;
        const int x = (kWidth - w) / 2, y = (kHeight - h) / 2;

        c.fillRect (0, 0, kWidth, kHeight, withAlpha (bgMain, 150));
        c.fillRect (x, y, w, h, bgPanel);
        c.strokeRect (x, y, w, h, border);
        c.drawText (x + 12, y + 10, "Open a project", accent);
        textRight (c, x + w - 12, y + 10, "A open  B back", textFaint);

        if (files_.empty())
        {
            const std::string dir = host_.projectsDir ? host_.projectsDir() : std::string (".");
            c.drawText (x + 20, y + 40, "No projects yet.", text);
            c.drawText (x + 20, y + 56, fit ("Save one, or copy .zip files from the web app to", (w - 40) / kChar), textDim);
            c.drawText (x + 20, y + 72, fit (dir, (w - 40) / kChar), textDim);
            return;
        }

        const int topIndex = std::clamp (fileIndex_ - visible + 3, 0, std::max (0, (int) files_.size() - visible));

        for (int i = 0; i < visible && topIndex + i < (int) files_.size(); ++i)
        {
            const int index = topIndex + i;
            const int ry = y + 28 + i * rowH;
            const bool selected = index == fileIndex_;

            if (selected)
                c.fillRect (x + 4, ry + 1, w - 8, rowH - 1, accentDark);

            c.drawText (x + 20, ry + 5, fit (files_[(size_t) index], (w - 40) / kChar), selected ? text : textDim);
        }
    }
}
