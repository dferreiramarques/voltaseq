// Tests for the Studio: pressing buttons edits the project as the help text says.

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "minitest.h"
#include "path_util.h"
#include "studio.h"

using namespace voltaseq;
using kerf::ui::Btn;
using kerf::ui::Pad;

namespace
{
    struct Sink : MidiSink
    {
        std::vector<std::vector<uint8_t>> sent;
        void send (const std::string&, const uint8_t* bytes, size_t size) override { sent.emplace_back (bytes, bytes + size); }
    };

    struct Rig
    {
        Sink sink;
        Player player { sink, Player::Manual {} };
        std::string dir;
        Studio studio;

        explicit Rig (std::string projectsDir = ".")
            : dir (std::move (projectsDir)),
              studio (player, StudioHost { {}, {}, [this] { return dir; }, [] { return std::string ("test"); } })
        {
        }

        // Presses (and releases) a button, with others held down.
        void press (Btn b, std::initializer_list<Btn> held = {})
        {
            Pad p;

            for (auto h : held)
                p.down[(int) h] = true;

            p.down[(int) b] = p.pressed[(int) b] = p.repeated[(int) b] = true;
            studio.update (p, 0.016f);
            studio.update (Pad {}, 0.016f);
        }

        void hold (std::initializer_list<Btn> held)
        {
            Pad p;

            for (auto h : held)
                p.down[(int) h] = true;

            studio.update (p, 0.016f);
        }

        const std::vector<Note>& notes() const { return studio.activeTrack().notes; }

        // Moves the menu cursor to the item whose line starts with `label`.
        bool menuTo (const std::string& label)
        {
            if (studio.screen() != Studio::Screen::menu)
                press (Btn::Select);

            for (int i = 0; i < 60; ++i)
            {
                const auto lines = studio.menuLines();

                if (lines[(size_t) studio.menuIndex()].rfind (label, 0) == 0)
                    return true;

                press (Btn::Down);
            }

            return false;
        }
    };

    std::filesystem::path tempDir (const char* name)
    {
        auto d = std::filesystem::temp_directory_path() / name;
        std::filesystem::remove_all (d);
        std::filesystem::create_directories (d);
        return d;
    }
}

KTEST (Labels, lengths_positions_and_note_names)
{
    EXPECT_TEXT (lengthLabel (0.25), "1/16");
    EXPECT_TEXT (lengthLabel (0.75), "3/16");
    EXPECT_TEXT (lengthLabel (0.125), "1/32");
    EXPECT_TEXT (lengthLabel (1.0), "1/4");
    EXPECT_TEXT (lengthLabel (4.0), "1/1");
    EXPECT_TEXT (lengthLabel (8.0), "2/1");
    EXPECT_TEXT (positionLabel (0), "1.1.1");
    EXPECT_TEXT (positionLabel (5.25), "2.2.2");
    EXPECT_TEXT (positionLabel (15.75), "4.4.4");
    EXPECT_TEXT (noteLabel (60), "C4");
    EXPECT_TEXT (noteLabel (61), "C#4");
    EXPECT_TEXT (noteLabel (0), "C-1");
    EXPECT_TEXT (noteLabel (127), "G9");
}

KTEST (Studio, a_puts_a_note_at_the_cursor_and_takes_it_away)
{
    Rig r;
    EXPECT_EQ (r.studio.cursorNote(), 60);
    EXPECT_EQ (r.studio.cursorBeat(), 0.0);

    r.press (Btn::Right);
    r.press (Btn::Up);
    r.press (Btn::A);

    EXPECT_EQ (r.notes().size(), 1u);
    EXPECT_EQ (r.notes()[0].note, 61);
    EXPECT_NEAR (r.notes()[0].startBeat, 0.25, 1e-12);
    EXPECT_NEAR (r.notes()[0].durBeats, 0.25, 1e-12);
    EXPECT (r.studio.dirty());

    // A preview of the new note went out while stopped.
    EXPECT (! r.sink.sent.empty());
    EXPECT_EQ (r.sink.sent[0][0], 0x90);

    r.press (Btn::A);
    EXPECT (r.notes().empty());
}

KTEST (Studio, the_cursor_goes_round_the_loop_and_y_jumps_bars_and_octaves)
{
    Rig r;
    r.press (Btn::Left);
    EXPECT_NEAR (r.studio.cursorBeat(), r.studio.project().loopBeats() - 0.25, 1e-12);
    r.press (Btn::Right);
    EXPECT_NEAR (r.studio.cursorBeat(), 0.0, 1e-12);

    r.press (Btn::Right, { Btn::Y });
    EXPECT_NEAR (r.studio.cursorBeat(), 4.0, 1e-12);
    r.press (Btn::Up, { Btn::Y });
    EXPECT_EQ (r.studio.cursorNote(), 72);
    r.press (Btn::Down, { Btn::Y });
    r.press (Btn::Down, { Btn::Y });
    EXPECT_EQ (r.studio.cursorNote(), 48);
}

KTEST (Studio, x_with_left_right_changes_the_length_and_up_down_the_velocity)
{
    Rig r;
    r.press (Btn::A);
    r.press (Btn::Right, { Btn::X });
    r.press (Btn::Right, { Btn::X });
    EXPECT_NEAR (r.notes()[0].durBeats, 0.75, 1e-12);

    // The cursor is still on the note's start: it can be shortened again.
    r.press (Btn::Left, { Btn::X });
    EXPECT_NEAR (r.notes()[0].durBeats, 0.5, 1e-12);

    const int v = r.notes()[0].velocity;
    r.press (Btn::Up, { Btn::X });
    EXPECT_EQ (r.notes()[0].velocity, v + 8);
    r.press (Btn::Down, { Btn::X });
    r.press (Btn::Down, { Btn::X });
    EXPECT_EQ (r.notes()[0].velocity, v - 8);

    // The next note gets the length of the last one changed.
    r.press (Btn::Right, { Btn::Y });
    r.press (Btn::A);
    EXPECT_NEAR (r.notes()[1].durBeats, 0.5, 1e-12);
}

KTEST (Studio, a_note_cannot_run_past_the_loop)
{
    Rig r;
    r.press (Btn::Left);                    // the loop's last step
    r.press (Btn::Right, { Btn::X });       // no note yet: new notes get longer
    r.press (Btn::Right, { Btn::X });
    EXPECT_NEAR (r.studio.newLength(), 0.75, 1e-12);
    r.press (Btn::A);
    EXPECT_NEAR (r.notes()[0].durBeats, 0.25, 1e-12);
    r.press (Btn::Right, { Btn::X });
    EXPECT_NEAR (r.notes()[0].durBeats, 0.25, 1e-12);
}

KTEST (Studio, b_undoes_and_y_b_redoes)
{
    Rig r;
    r.press (Btn::A);
    r.press (Btn::Right);
    r.press (Btn::A);
    EXPECT_EQ (r.notes().size(), 2u);

    r.press (Btn::B);
    EXPECT_EQ (r.notes().size(), 1u);
    r.press (Btn::B);
    EXPECT_EQ (r.notes().size(), 0u);
    r.press (Btn::B);
    EXPECT_TEXT (r.studio.toast(), "Nothing to undo");

    r.press (Btn::B, { Btn::Y });
    r.press (Btn::B, { Btn::Y });
    EXPECT_EQ (r.notes().size(), 2u);
}

KTEST (Studio, the_grid_goes_from_quarters_to_32nds)
{
    Rig r;
    EXPECT_NEAR (r.studio.grid(), 0.25, 1e-12);
    r.press (Btn::R2);
    EXPECT_NEAR (r.studio.grid(), 0.125, 1e-12);
    r.press (Btn::R2);
    EXPECT_NEAR (r.studio.grid(), 0.125, 1e-12);
    r.press (Btn::L2);
    r.press (Btn::L2);
    r.press (Btn::L2);
    r.press (Btn::L2);
    EXPECT_NEAR (r.studio.grid(), 1.0, 1e-12);
    EXPECT_NEAR (r.studio.project().quantize, 1.0, 1e-12);
}

KTEST (Studio, start_plays_and_stops)
{
    Rig r;
    r.press (Btn::Start);
    EXPECT (r.player.playing());
    r.press (Btn::Start);
    EXPECT (! r.player.playing());
}

KTEST (Studio, the_menu_adds_a_track_and_l1_r1_switch_tracks)
{
    Rig r;
    const size_t before = r.studio.project().tracks.size();
    EXPECT (r.menuTo ("New track"));
    r.press (Btn::A);
    EXPECT_EQ (r.studio.project().tracks.size(), before + 1);
    EXPECT (r.studio.screen() == Studio::Screen::roll);
    const int added = r.studio.project().activeId;
    EXPECT_EQ (r.studio.activeTrack().id, added);

    r.press (Btn::L1);
    EXPECT (r.studio.activeTrack().id != added);
    r.press (Btn::R1);
    EXPECT_EQ (r.studio.activeTrack().id, added);

    // Notes go to the active track only.
    r.press (Btn::A);
    EXPECT_EQ (r.studio.project().tracks.back().notes.size(), 1u);
    EXPECT_EQ (r.studio.project().tracks.front().notes.size(), 0u);
}

KTEST (Studio, switching_to_a_track_shows_its_notes)
{
    Rig r;
    EXPECT (r.menuTo ("New track"));
    r.press (Btn::A);
    for (int i = 0; i < 4; ++i) r.press (Btn::Up, { Btn::Y });
    r.press (Btn::A);                       // C8, far above the first track's view
    EXPECT_EQ (r.notes()[0].note, 108);
    r.press (Btn::L1);
    for (int i = 0; i < 4; ++i) r.press (Btn::Down, { Btn::Y });
    EXPECT_EQ (r.studio.cursorNote(), 60);

    r.press (Btn::R1);
    const int c = r.studio.cursorNote();
    EXPECT (c > 108 - 27 && c < 108 + 27);
}

KTEST (Studio, the_menu_changes_the_tempo_and_the_channel)
{
    Rig r;
    const double bpm = r.studio.project().bpm;
    EXPECT (r.menuTo ("Tempo"));
    r.press (Btn::Right);
    r.press (Btn::R1);
    EXPECT_NEAR (r.studio.project().bpm, bpm + 11, 1e-9);

    EXPECT (r.menuTo ("Channel"));
    r.press (Btn::Right);
    EXPECT_EQ (r.studio.activeTrack().channel, 1);
    EXPECT (r.studio.menuLines()[(size_t) r.studio.menuIndex()] == "Channel: 2");

    r.press (Btn::B);
    EXPECT (r.studio.screen() == Studio::Screen::roll);
}

KTEST (Studio, copy_last_bars_repeats_the_notes_after_the_loop)
{
    Rig r;
    const int bars = r.studio.project().loopBars;
    const double end = bars * 4.0;
    r.press (Btn::A);                       // a note in the first bar: not copied
    r.press (Btn::Left);                    // the last step of the last bar
    r.press (Btn::Up);
    r.press (Btn::A);

    EXPECT (r.menuTo ("Copy last bars"));
    r.press (Btn::A);
    EXPECT_EQ (r.studio.project().loopBars, bars + 1);
    EXPECT_EQ (r.notes().size(), 3u);

    if (r.notes().size() == 3u)
    {
        EXPECT_NEAR (r.notes()[2].startBeat, end + 3.75, 1e-12);
        EXPECT_EQ (r.notes()[2].note, 61);
    }

    EXPECT (r.menuTo ("Add empty bars"));
    r.press (Btn::Right);                   // +2
    r.press (Btn::A);
    EXPECT_EQ (r.studio.project().loopBars, bars + 3);
    EXPECT_EQ (r.notes().size(), 3u);
}

KTEST (Studio, step_input_from_a_keyboard_writes_notes_and_moves_on)
{
    Rig r;
    kerf::MidiMessage on;
    on.status = 0x90;
    on.data1 = 64;
    on.data2 = 90;
    r.studio.midiIn (on);
    on.data1 = 67;
    r.studio.midiIn (on);

    EXPECT_EQ (r.notes().size(), 2u);
    EXPECT_EQ (r.notes()[0].note, 64);
    EXPECT_EQ (r.notes()[0].velocity, 90);
    EXPECT_NEAR (r.notes()[1].startBeat, 0.25, 1e-12);
    EXPECT_NEAR (r.studio.cursorBeat(), 0.5, 1e-12);

    // Played through, on the track's channel.
    EXPECT_EQ (r.sink.sent.size(), 2u);
    EXPECT_EQ (r.sink.sent[0][0], 0x90);
    EXPECT_EQ (r.sink.sent[0][1], 64);

    // While playing, keys only play.
    r.press (Btn::Start);
    r.studio.midiIn (on);
    EXPECT_EQ (r.notes().size(), 2u);
}

KTEST (Studio, saves_and_opens_a_project)
{
    const auto dir = tempDir ("voltaseq-studio-test");
    Rig r (kerf::pathToUtf8 (dir));
    r.press (Btn::A);
    r.press (Btn::Up);
    r.press (Btn::A);

    EXPECT (r.menuTo ("Save as new file"));
    r.press (Btn::A);
    EXPECT (! r.studio.dirty());
    EXPECT (std::filesystem::exists (dir / "voltaseq-test.zip"));

    Rig other (kerf::pathToUtf8 (dir));
    EXPECT (other.menuTo ("Open..."));
    other.press (Btn::A);
    EXPECT (other.studio.screen() == Studio::Screen::files);
    EXPECT_EQ (other.studio.fileNames().size(), 1u);
    other.press (Btn::A);
    EXPECT (other.studio.screen() == Studio::Screen::roll);
    EXPECT_EQ (other.notes().size(), 2u);
    EXPECT (other.studio.file().find ("voltaseq-test.zip") != std::string::npos);

    // A file that is not a project says so and changes nothing.
    {
        std::ofstream bad (dir / "bad.zip", std::ios::binary);
        bad << "nope";
    }

    EXPECT (! other.studio.loadFrom (kerf::pathToUtf8 (dir / "bad.zip")));
    EXPECT_EQ (other.notes().size(), 2u);
    EXPECT (! other.studio.toast().empty());
    std::filesystem::remove_all (dir);
}

KTEST (Studio, draws_every_screen)
{
    Rig r;
    kerf::ui::Canvas c (640, 480);
    r.press (Btn::A);
    r.studio.draw (c);
    EXPECT (c.pixelAt (0, 0) != 0u);

    r.press (Btn::Select);
    r.studio.draw (c);
    r.press (Btn::Start);                   // plays from the menu too
    r.studio.draw (c);
    EXPECT (r.menuTo ("Open..."));
    r.press (Btn::A);
    r.studio.draw (c);
    EXPECT (r.studio.screen() == Studio::Screen::files);
}

KTEST (Studio, quit_from_the_menu)
{
    Rig r;
    EXPECT (! r.studio.wantsQuit());
    EXPECT (r.menuTo ("Quit"));
    r.press (Btn::A);
    EXPECT (r.studio.wantsQuit());
}
