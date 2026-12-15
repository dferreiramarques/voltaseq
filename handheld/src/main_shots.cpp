// voltaseq_shots: renders the Studio's screens to PNG files, without a window or MIDI.
//
//   voltaseq_shots [output folder] [project.zip]
//
// With a project file, its first screens show that project; otherwise a small demo song.

#include <cstdio>
#include <string>

#include "studio.h"

using namespace voltaseq;
using kerf::ui::Btn;
using kerf::ui::Pad;

namespace
{
    struct NoSink : MidiSink
    {
        void send (const std::string&, const uint8_t*, size_t) override {}
    };

    Project demo()
    {
        Project p = newProject();
        p.bpm = 118;
        p.loopBars = 4;
        auto& bass = p.tracks[0];
        bass.name = "Bass";

        const int roots[4] = { 45, 41, 48, 43 };

        for (int bar = 0; bar < 4; ++bar)
            for (int step = 0; step < 8; ++step)
                bass.notes.push_back ({ roots[bar] + (step % 4 == 3 ? 12 : 0), step % 2 == 0 ? 112 : 80, bar * 4 + step * 0.5, 0.375 });

        Track lead = newTrack (2, trackColors()[1]);
        lead.name = "Lead";
        lead.channel = 1;
        const int melody[] = { 69, 72, 76, 74, 72, 69, 67, 65, 64, 65, 67, 72, 71, 67 };
        double at = 0;

        for (int i = 0; i < 14; ++i)
        {
            const double len = i % 3 == 2 ? 1.0 : 0.5;
            lead.notes.push_back ({ melody[i], 96, at, len });
            at += len + (i % 4 == 3 ? 0.5 : 0.0);
        }

        p.tracks.push_back (lead);

        Track drums = newTrack (3, trackColors()[2]);
        drums.name = "Drums";
        drums.channel = 9;

        for (int beat = 0; beat < 16; ++beat)
        {
            drums.notes.push_back ({ 36, 120, (double) beat, 0.25 });
            drums.notes.push_back ({ 42, 70, beat + 0.5, 0.25 });

            if (beat % 2 == 1)
                drums.notes.push_back ({ 38, 110, (double) beat, 0.25 });
        }

        p.tracks.push_back (drums);
        p.activeId = 1;
        return p;
    }

    void press (Studio& s, Btn b, std::initializer_list<Btn> held = {})
    {
        Pad p;

        for (auto h : held)
            p.down[(int) h] = true;

        p.down[(int) b] = p.pressed[(int) b] = p.repeated[(int) b] = true;
        s.update (p, 0.016f);
        s.update (Pad {}, 0.016f);
    }

    void hold (Studio& s, Btn b)
    {
        Pad p;
        p.down[(int) b] = true;
        s.update (p, 0.016f);
    }

    void quiet (Studio& s)
    {
        s.update (Pad {}, 10.0f);   // lets the message at the bottom go
    }
}

int main (int argc, char** argv)
{
    const std::string dir = argc > 1 ? argv[1] : ".";
    NoSink sink;
    Player player (sink, Player::Manual {});

    StudioHost host;
    host.outputs = [] { return std::vector<kerf::ui::MidiOutputInfo> { { "usb:1:2:0", "Behringer TD-3", true } }; };
    host.inputCount = [] { return 1; };
    host.projectsDir = [dir] { return dir; };
    Studio studio (player, host);

    if (argc > 2)
    {
        if (! studio.loadFrom (argv[2]))
        {
            std::fprintf (stderr, "%s\n", studio.toast().c_str());
            return 1;
        }
    }
    else
    {
        studio.setProject (demo(), "demo.zip");
    }

    kerf::ui::Canvas c (640, 480);
    int failures = 0;
    auto shot = [&] (const char* name)
    {
        studio.draw (c);
        const std::string path = dir + "/" + name + ".png";

        if (! c.savePng (path))
        {
            std::fprintf (stderr, "could not write %s\n", path.c_str());
            ++failures;
        }
        else
        {
            std::printf ("%s\n", path.c_str());
        }
    };

    quiet (studio);
    for (int i = 0; i < 4; ++i) press (studio, Btn::Right);
    for (int i = 0; i < 4; ++i) press (studio, Btn::Down);
    quiet (studio);
    shot ("01-roll");

    press (studio, Btn::Start);
    player.advanceSeconds (2.3);
    hold (studio, Btn::X);
    shot ("02-playing");
    press (studio, Btn::Start);

    press (studio, Btn::R1);
    quiet (studio);
    shot ("03-track-2");

    press (studio, Btn::Select);
    shot ("04-menu");

    press (studio, Btn::B);
    press (studio, Btn::Select);
    for (int i = 0; i < 40; ++i)
    {
        const auto lines = studio.menuLines();

        if (lines[(size_t) studio.menuIndex()].rfind ("Open", 0) == 0)
            break;

        press (studio, Btn::Down);
    }

    press (studio, Btn::A);
    shot ("05-open");
    return failures == 0 ? 0 : 1;
}
