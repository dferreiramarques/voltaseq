#pragma once

// The VoltaSeq screen for a 640x480 handheld, driven by its buttons.
//
// It edits a Project and hands every change to the Player. All of it is plain logic: the host
// passes in one Pad per frame and MIDI messages from keyboards, and draws the Canvas. So the tests
// can press buttons and look at the result, and voltaseq_shots can render screens without a window.
//
// Piano roll (the main screen)
//   D-pad            move the cursor: a grid step left/right, a semitone up/down
//   Y + D-pad        a bar left/right, an octave up/down
//   A                add a note at the cursor, or delete the note under it
//   X + left/right   the note under the cursor shorter/longer (no note: the length of new notes)
//   X + up/down      the note's velocity
//   L1 / R1          previous / next track
//   L2 / R2          coarser / finer grid (1/4 ... 1/32); the zoom follows the grid
//   B                undo;  Y + B  redo
//   Start            play / stop
//   Select           the menu (tempo, loop, tracks, MIDI, files)
//   Select + Start   held for a second: quit (also in the menu)
// A MIDI keyboard plays the active track's output; while stopped, each key also writes a note at
// the cursor and moves the cursor on (step input).

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "canvas.h"
#include "input.h"
#include "midi.h"
#include "midi_io.h"
#include "player.h"
#include "project.h"

namespace voltaseq
{
    // A length in beats as a note value: 0.25 -> "1/16", 0.75 -> "3/16", 4 -> "1/1".
    std::string lengthLabel (double beats);

    // A position in beats as bar.beat.sixteenth, from 1: 0 -> "1.1.1", 5.25 -> "2.2.2".
    std::string positionLabel (double beat);

    // A MIDI note's name: 60 -> "C4" (as the web app names them).
    std::string noteLabel (int note);

    // What the Studio needs from the program around it. Every member is optional.
    struct StudioHost
    {
        std::function<std::vector<kerf::ui::MidiOutputInfo>()> outputs;   // what can be played to
        std::function<int()> inputCount;                                  // MIDI inputs heard
        std::function<std::string()> projectsDir;                         // where project files go
        std::function<std::string()> timestamp;                           // "20261215-143000", for new file names
    };

    class Studio
    {
    public:
        enum class Screen { roll, menu, files };

        Studio (Player& player, StudioHost host);

        // One frame of input.
        void update (const kerf::ui::Pad& pad, float dt);

        // A message from a MIDI keyboard.
        void midiIn (const kerf::MidiMessage& m);

        void draw (kerf::ui::Canvas& c) const;

        // The project.
        const Project& project() const noexcept { return project_; }
        void setProject (Project p, const std::string& file = {});
        bool dirty() const noexcept { return dirty_; }
        const std::string& file() const noexcept { return file_; }

        // Files. False, with a message on screen, when it did not work.
        bool saveTo (const std::string& path);
        bool loadFrom (const std::string& path);

        bool wantsQuit() const noexcept { return quit_; }

        // What the screen shows, for the tests.
        Screen screen() const noexcept { return screen_; }
        int cursorNote() const noexcept { return cursorNote_; }
        double cursorBeat() const noexcept { return cursorBeat_; }
        double grid() const noexcept { return grid_; }
        double newLength() const noexcept { return newLength_; }
        const std::string& toast() const noexcept { return toast_; }
        const Track& activeTrack() const;
        int menuIndex() const noexcept { return menuIndex_; }
        std::vector<std::string> menuLines() const;     // "label: value", as drawn
        std::vector<std::string> fileNames() const { return files_; }

    private:
        struct MenuItem
        {
            std::string label;
            std::function<std::string()> value;          // shown on the right; empty = an action
            std::function<void (int)> change;            // left/right (-1/+1), L1/R1 (-10/+10)
            std::function<void()> activate;              // A
            bool section = false;                        // a heading, skipped by the cursor
        };

        // editing
        Track& active();
        int noteAtCursor() const;                        // index in the active track, -1 = none
        void edited();                                   // after every change: the player gets it, the file is dirty
        void pushUndo();
        void undo();
        void redo();
        void moveCursor (double beats, int semitones);
        void toggleNote();
        void changeLength (int dir);
        void changeVelocity (int dir);
        void selectTrack (int dir);
        void setGrid (int dir);
        void togglePlay();
        void addBars (int n, bool copy);
        void stepInput (int note, int velocity);

        // screens
        void updateRoll (const kerf::ui::Pad& pad);
        void updateMenu (const kerf::ui::Pad& pad);
        void updateFiles (const kerf::ui::Pad& pad);
        std::vector<MenuItem> menuItems();
        void openFiles();
        void say (const std::string& text);

        // drawing (studio_draw.cpp)
        void drawTop (kerf::ui::Canvas& c) const;
        void drawTracks (kerf::ui::Canvas& c) const;
        void drawRoll (kerf::ui::Canvas& c) const;
        void drawBottom (kerf::ui::Canvas& c) const;
        void drawMenu (kerf::ui::Canvas& c) const;
        void drawFiles (kerf::ui::Canvas& c) const;

        std::string formatBpm() const;
        std::vector<kerf::ui::MidiOutputInfo> outputs() const;
        std::string outputLabel (const Track& t) const;

        Player& player_;
        StudioHost host_;
        Project project_;
        std::string file_;
        bool dirty_ = false;
        bool quit_ = false;

        std::vector<Project> undo_, redo_;

        Screen screen_ = Screen::roll;
        int cursorNote_ = 60;
        double cursorBeat_ = 0.0;
        double grid_ = 0.25;
        double newLength_ = 0.25;
        int lowNote_ = 48;                                // lowest row shown
        double firstBeat_ = 0.0;                          // leftmost beat shown

        int menuIndex_ = 0;
        int menuTop_ = 0;
        int addBarsCount_ = 1;
        bool clock_ = false;

        std::vector<std::string> files_;
        int fileIndex_ = 0;

        bool xHeld_ = false, yHeld_ = false;              // for the hints

        std::string toast_;
        float toastLeft_ = 0.0f;
        float time_ = 0.0f;
    };
}
