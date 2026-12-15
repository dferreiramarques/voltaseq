#pragma once

// Turns a project's notes into timed MIDI messages. Pure logic: no clock, no thread, no device, so
// that the tests can play a loop beat by beat and look at every message.
//
// Time is counted in beats (quarter notes) from the moment play started ("elapsed"); the loop
// position goes round from 0 to the loop's length. render() moves both forward and returns what
// falls in that stretch: note-ons at the notes' starts, note-offs at their ends (an end may fall
// in a later stretch, or after the loop has gone round). Ends are written before starts at the
// same moment, and a note that starts again while the same note is still sounding on the same
// channel and output is ended first, so a synth never hears two note-ons in a row.

#include <cstdint>
#include <string>
#include <vector>

#include "project.h"

namespace voltaseq
{
    struct MidiEvent
    {
        double beat = 0.0;          // elapsed beats since play started
        std::string output;         // the track's output name; empty = every output
        uint8_t bytes[3] = { 0, 0, 0 };
        int size = 0;

        uint8_t status() const noexcept { return bytes[0]; }
    };

    class Sequencer
    {
    public:
        // Takes what it needs from the project (it keeps a copy): every track's notes, channel,
        // output and mute, the loop's length. Can be called while playing: notes already sounding
        // still end when they should, and only new starts use the new notes.
        void setProject (const Project& p);

        // Sends MIDI clock (24 per beat) and start / stop while playing.
        void setClock (bool on) noexcept { clock_ = on; }

        void start (std::vector<MidiEvent>& out, double fromLoopBeat = 0.0);
        void stop (std::vector<MidiEvent>& out);     // ends every sounding note (and sends stop with the clock on)

        // Moves time forward by `beats` and appends what happens in that time, in order.
        void render (double beats, std::vector<MidiEvent>& out);

        bool playing() const noexcept { return playing_; }
        double elapsed() const noexcept { return elapsed_; }
        double loopPosition() const noexcept { return loopPos_; }
        double loopBeats() const noexcept { return loopBeats_; }
        int sounding() const noexcept { return (int) pending_.size(); }

    private:
        struct Part
        {
            std::string output;
            int channel = 0;
            bool muted = false;
            std::vector<Note> notes;     // sorted by start
        };

        struct Off
        {
            double beat;
            std::string output;
            int channel;
            int note;
        };

        void noteOn (double at, const Part& part, const Note& n, std::vector<MidiEvent>& out);
        void dueUntil (double beat, bool inclusive, std::vector<MidiEvent>& out);

        std::vector<Part> parts_;
        double loopBeats_ = 16.0;
        bool playing_ = false;
        bool clock_ = false;
        double elapsed_ = 0.0;
        double loopPos_ = 0.0;
        long long ticks_ = 0;            // clock ticks sent since start
        std::vector<Off> pending_;
    };

    MidiEvent channelEvent (double beat, const std::string& output, uint8_t status, uint8_t d1, uint8_t d2);
}
