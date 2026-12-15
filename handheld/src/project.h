#pragma once

// A VoltaSeq project, the same one the web app saves: a zip with a project.json (version 2).
//
// The handheld plays every track as a generic MIDI track: its notes on its channel. What it does
// not use itself (an instrument's settings in `inst`, the editor's `view`, a note script, the web
// app's device ids, keys it has never heard of) is kept as it was and written back, so a project
// can go from the browser to the handheld and back without losing anything.

#include <string>
#include <vector>

#include "json.h"
#include "zip.h"

namespace voltaseq
{
    constexpr int kBeatsPerBar = 4;
    constexpr int kMaxBars = 64;

    struct Note
    {
        int note = 60;          // 0..127
        int velocity = 100;     // 1..127
        double startBeat = 0.0; // 1 beat = a quarter note, from the start of the loop
        double durBeats = 0.25;

        double endBeat() const noexcept { return startBeat + durBeats; }
        bool operator== (const Note& o) const noexcept
        {
            return note == o.note && velocity == o.velocity && startBeat == o.startBeat && durBeats == o.durBeats;
        }
    };

    struct Track
    {
        int id = 1;
        std::string name = "Track 1";
        std::string color = "#b7ed82";
        int channel = 0;                // 0..15
        std::string instrument = "midi";
        int velocity = 100;             // for new notes
        bool muted = false;
        std::string output;             // the handheld's output for this track (a MidiOutputInfo name); empty = every output
        std::vector<Note> notes;

        Json extra = Json::object();    // what the handheld keeps but does not use: inst, view, script, inputId, outputId, ...
    };

    struct Project
    {
        double bpm = 120.0;
        int loopBars = 4;
        double quantize = 0.25;         // grid in beats; 0 = off
        int activeId = 1;
        std::vector<Track> tracks;

        Json extra = Json::object();    // top-level keys the handheld does not use

        double loopBeats() const noexcept { return (double) loopBars * kBeatsPerBar; }
        Track* track (int id) noexcept;
        const Track* track (int id) const noexcept;
        int nextTrackId() const noexcept;
    };

    // A fresh project: one empty MIDI track, 120 BPM, four bars.
    Project newProject();
    Track newTrack (int id, const std::string& color);

    // The track colours of the web app, dealt in turn.
    const std::vector<std::string>& trackColors();

    // Notes outside 0..127, velocities outside 1..127, notes past the loop, lengths of nothing:
    // made sensible, the way the web app's loader and editor leave them.
    void tidy (Project& p);

    // project.json <-> Project. fromJson fails (with the reason) only on something that is not a
    // VoltaSeq project at all; missing or odd fields get the web app's defaults.
    Json toJson (const Project& p);
    bool fromJson (const Json& j, Project& out, std::string& error);

    // The whole .zip file.
    zip::Bytes saveZip (const Project& p);
    bool loadZip (const zip::Bytes& archive, Project& out, std::string& error);
}
