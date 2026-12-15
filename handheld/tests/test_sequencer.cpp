// Tests for the sequencer (timed MIDI from the notes) and the player (the same, driven by a clock).

#include <atomic>
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include "minitest.h"
#include "player.h"
#include "sequencer.h"

using namespace voltaseq;

namespace
{
    Project oneTrack (std::vector<Note> notes, int bars = 1, int channel = 0)
    {
        Project p = newProject();
        p.loopBars = bars;
        p.tracks[0].channel = channel;
        p.tracks[0].notes = std::move (notes);
        return p;
    }

    Note note (int pitch, double start, double dur, int velocity = 100) { return { pitch, velocity, start, dur }; }

    // "on 60 @0", "off 60 @0.5", "clock @0", ...
    std::string describe (const MidiEvent& e)
    {
        char buf[64];
        const int kind = e.status() & 0xF0;

        if (e.status() == 0xF8) std::snprintf (buf, sizeof buf, "clock @%g", e.beat);
        else if (e.status() == 0xFA) std::snprintf (buf, sizeof buf, "start @%g", e.beat);
        else if (e.status() == 0xFC) std::snprintf (buf, sizeof buf, "stop @%g", e.beat);
        else std::snprintf (buf, sizeof buf, "%s%d %d @%g", kind == 0x90 ? "on" : "off", (e.status() & 15) + 1, e.bytes[1], e.beat);

        return buf + (e.output.empty() ? std::string() : " >" + e.output);
    }

    std::vector<std::string> describe (const std::vector<MidiEvent>& events)
    {
        std::vector<std::string> out;

        for (const auto& e : events)
            out.push_back (describe (e));

        return out;
    }

    std::string join (const std::vector<std::string>& lines)
    {
        std::string out;

        for (const auto& l : lines)
            out += (out.empty() ? "" : " | ") + l;

        return out;
    }

    std::string play (const Project& p, std::vector<double> steps, bool clock = false)
    {
        Sequencer s;
        s.setProject (p);
        s.setClock (clock);
        std::vector<MidiEvent> out;
        s.start (out);

        for (double beats : steps)
            s.render (beats, out);

        return join (describe (out));
    }

    struct Recorder : MidiSink
    {
        std::vector<std::string> lines;

        void send (const std::string& output, const uint8_t* bytes, size_t size) override
        {
            char buf[32];
            std::snprintf (buf, sizeof buf, size == 3 ? "%02X %02X %02X" : "%02X", bytes[0], size > 1 ? bytes[1] : 0, size > 2 ? bytes[2] : 0);
            lines.push_back (buf + (output.empty() ? std::string() : " >" + output));
        }
    };
}

KTEST (Sequencer, notes_start_and_end_on_their_beats)
{
    const auto p = oneTrack ({ note (60, 0, 0.5), note (62, 1, 1), note (64, 2.5, 0.25, 80) });
    EXPECT_TEXT (play (p, { 4.0 }), "on1 60 @0 | off1 60 @0.5 | on1 62 @1 | off1 62 @2 | on1 64 @2.5 | off1 64 @2.75");
}

KTEST (Sequencer, the_result_does_not_depend_on_how_time_is_cut)
{
    const auto p = oneTrack ({ note (60, 0, 0.5), note (62, 1, 1), note (64, 2.5, 0.25), note (65, 3.75, 0.5) }, 1);
    const std::string whole = play (p, { 8.0 });
    EXPECT_TEXT (play (p, std::vector<double> (800, 0.01)), whole);
    EXPECT_TEXT (play (p, { 0.3, 1.7, 0.001, 2.999, 3.0 }), whole);
}

KTEST (Sequencer, the_loop_goes_round_and_an_end_can_fall_after_it)
{
    // The last note runs over the loop's end into the next pass (the web app allows it until the loop is cut).
    Project p = oneTrack ({ note (60, 0, 0.25), note (67, 3.75, 0.5) });
    Sequencer s;
    s.setProject (p);
    std::vector<MidiEvent> out;
    s.start (out);
    s.render (8.0, out);
    EXPECT_TEXT (join (describe (out)), "on1 60 @0 | off1 60 @0.25 | on1 67 @3.75 | on1 60 @4 | off1 67 @4.25 | off1 60 @4.25 | on1 67 @7.75");
    EXPECT_EQ (s.sounding(), 1);
    EXPECT_NEAR (s.loopPosition(), 0.0, 1e-12);
    EXPECT_NEAR (s.elapsed(), 8.0, 1e-12);
}

KTEST (Sequencer, a_note_started_again_while_sounding_is_ended_first)
{
    // A long note and a short one on the same pitch: never two note-ons in a row.
    const auto p = oneTrack ({ note (60, 0, 2), note (60, 1, 0.5) });
    EXPECT_TEXT (play (p, { 4.0 }), "on1 60 @0 | off1 60 @1 | on1 60 @1 | off1 60 @1.5");
}

KTEST (Sequencer, an_end_and_a_start_at_the_same_moment_end_first)
{
    const auto p = oneTrack ({ note (60, 0, 1), note (60, 1, 1), note (61, 2, 1), note (62, 3, 1) });
    EXPECT_TEXT (play (p, { 4.0 }), "on1 60 @0 | off1 60 @1 | on1 60 @1 | off1 60 @2 | on1 61 @2 | off1 61 @3 | on1 62 @3");
}

KTEST (Sequencer, tracks_play_on_their_channels_and_outputs_and_muted_ones_are_silent)
{
    Project p = newProject();
    p.loopBars = 1;
    p.tracks[0].notes = { note (36, 0.5, 0.5) };
    p.tracks[0].output = "TD-3";
    p.tracks[0].channel = 1;

    Track keys = newTrack (2, "#7dc9dd");
    keys.channel = 9;
    keys.notes = { note (60, 0, 0.25), note (64, 0.5, 0.25) };
    p.tracks.push_back (keys);

    Track muted = newTrack (3, "#c0a0e9");
    muted.muted = true;
    muted.notes = { note (70, 0, 1) };
    p.tracks.push_back (muted);

    EXPECT_TEXT (play (p, { 1.0 }), "on10 60 @0 | off10 60 @0.25 | on2 36 @0.5 >TD-3 | on10 64 @0.5 | off10 64 @0.75");
}

KTEST (Sequencer, stopping_ends_whatever_sounds)
{
    const auto p = oneTrack ({ note (60, 0, 3), note (64, 1, 3) });
    Sequencer s;
    s.setProject (p);
    std::vector<MidiEvent> out;
    s.start (out);
    s.render (1.5, out);
    s.stop (out);
    EXPECT_TEXT (join (describe (out)), "on1 60 @0 | on1 64 @1 | off1 60 @1.5 | off1 64 @1.5");
    EXPECT (! s.playing());
    EXPECT_EQ (s.sounding(), 0);

    out.clear();
    s.render (1.0, out);
    EXPECT (out.empty());                        // stopped: nothing more
}

KTEST (Sequencer, a_changed_project_takes_effect_from_now_and_sounding_notes_still_end)
{
    Project p = oneTrack ({ note (60, 0, 1), note (62, 2, 1) });
    Sequencer s;
    s.setProject (p);
    std::vector<MidiEvent> out;
    s.start (out);
    s.render (0.5, out);

    p.tracks[0].notes = { note (65, 3, 0.5) };   // the 62 is deleted, a 65 is added
    s.setProject (p);
    s.render (3.5, out);
    EXPECT_TEXT (join (describe (out)), "on1 60 @0 | off1 60 @1 | on1 65 @3 | off1 65 @3.5");
}

KTEST (Sequencer, a_shorter_loop_while_playing_goes_on_from_the_same_place_or_wraps)
{
    Project p = oneTrack ({ note (60, 0, 0.25) }, 2);
    Sequencer s;
    s.setProject (p);
    std::vector<MidiEvent> out;
    s.start (out, 6.0);
    EXPECT_NEAR (s.loopPosition(), 6.0, 1e-12);

    p.loopBars = 1;
    s.setProject (p);
    EXPECT_NEAR (s.loopPosition(), 2.0, 1e-12);
    s.render (2.0, out);
    EXPECT (out.empty());                        // the loop's start is the end of this stretch: not yet
    s.render (0.5, out);
    EXPECT_TEXT (join (describe (out)), "on1 60 @2 | off1 60 @2.25");
}

KTEST (Sequencer, the_clock_ticks_24_times_a_beat_between_start_and_stop)
{
    const auto p = oneTrack ({ note (60, 0, 0.5) });
    Sequencer s;
    s.setProject (p);
    s.setClock (true);
    std::vector<MidiEvent> out;
    s.start (out);
    s.render (1.0, out);
    s.stop (out);

    int ticks = 0;

    for (const auto& e : out)
        ticks += e.status() == 0xF8 ? 1 : 0;

    EXPECT_EQ (ticks, 24);
    EXPECT (out.front().status() == 0xFA);
    EXPECT (out.back().status() == 0xFC);
    EXPECT_TEXT (describe (out[1]), "clock @0");
    EXPECT_TEXT (describe (out[2]), "on1 60 @0");

    // The note ends at 0.5: after the 12th tick (@0.4583) and before the 13th (@0.5, a tick first at a tie).
    std::vector<std::string> d = describe (out);
    size_t off = 0;

    for (size_t i = 0; i < d.size(); ++i)
        if (d[i] == "off1 60 @0.5")
            off = i;

    EXPECT (off > 0 && d[off - 1] == "clock @0.5");
}

KTEST (Player, plays_by_the_clock_and_previews_end_by_themselves)
{
    Recorder sink;
    Player player (sink, Player::Manual {});
    Project p = oneTrack ({ note (60, 0, 0.5), note (62, 1, 0.5) }, 1, 2);
    p.bpm = 120;   // two beats a second
    player.setProject (p);

    player.play();
    player.advanceSeconds (0.1);
    EXPECT_TEXT (join (sink.lines), "92 3C 64");
    player.advanceSeconds (0.5);             // 1.2 beats
    EXPECT_TEXT (join (sink.lines), "92 3C 64 | 82 3C 00 | 92 3E 64");
    EXPECT_NEAR (player.loopPosition(), 1.2, 1e-9);

    player.stop();
    EXPECT_TEXT (sink.lines.back(), "82 3E 00");
    EXPECT (! player.playing());

    sink.lines.clear();
    player.preview ("TD-3", 1, 48, 90, 0.2);
    EXPECT_TEXT (join (sink.lines), "91 30 5A >TD-3");
    player.advanceSeconds (0.1);
    EXPECT_EQ ((int) sink.lines.size(), 1);
    player.advanceSeconds (0.15);
    EXPECT_TEXT (sink.lines.back(), "81 30 00 >TD-3");

    // The same preview twice: the first ends before the second starts.
    sink.lines.clear();
    player.preview ("", 0, 60, 100);
    player.preview ("", 0, 60, 100);
    EXPECT_TEXT (join (sink.lines), "90 3C 64 | 80 3C 00 | 90 3C 64");
}

KTEST (Player, the_thread_plays_in_real_time)
{
    struct Counter : MidiSink
    {
        std::atomic<int> ons { 0 }, offs { 0 };

        void send (const std::string&, const uint8_t* bytes, size_t) override
        {
            if ((bytes[0] & 0xF0) == 0x90) ++ons;
            if ((bytes[0] & 0xF0) == 0x80) ++offs;
        }
    } sink;

    Project p = oneTrack ({ note (60, 0, 0.25) }, 1);
    p.bpm = 480;     // a bar (the whole loop) every half second

    {
        Player player (sink);
        player.setProject (p);
        player.play();
        std::this_thread::sleep_for (std::chrono::milliseconds (1120));
        EXPECT (player.playing());
        // The loop came round twice more: three notes (a slow test machine may be one late).
        EXPECT (sink.ons.load() >= 2 && sink.ons.load() <= 3);
    }

    // The player went away while playing: every note it started has ended.
    EXPECT_EQ (sink.ons.load(), sink.offs.load());
}
