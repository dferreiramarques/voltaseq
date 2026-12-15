#include "studio.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <system_error>

#include "path_util.h"
#include "studio_layout.h"

namespace voltaseq
{
    using kerf::ui::Btn;
    using kerf::ui::MidiOutputInfo;
    using kerf::ui::Pad;

    namespace
    {
        constexpr size_t kUndoSteps = 64;
        constexpr float kToastSeconds = 2.5f;
        const double kGrids[] = { 1.0, 0.5, 0.25, 0.125 };
        const int kBarSteps[] = { 1, 2, 4, 8, 16 };

        bool pressed (const Pad& p, Btn b) { return p.repeated[(int) b]; }
        bool down (const Pad& p, Btn b) { return p.down[(int) b]; }
        bool tapped (const Pad& p, Btn b) { return p.pressed[(int) b]; }

        std::string formatNumber (double v)
        {
            char buf[32];
            std::snprintf (buf, sizeof buf, "%g", v);
            return buf;
        }

        bool readFile (const std::string& path, zip::Bytes& out)
        {
            std::ifstream in (kerf::pathFromUtf8 (path), std::ios::binary);

            if (! in)
                return false;

            out.assign (std::istreambuf_iterator<char> (in), std::istreambuf_iterator<char>());
            return true;
        }

        bool writeFile (const std::string& path, const zip::Bytes& data)
        {
            // Written next to the file and then put in its place: a reset half way leaves the old file.
            const auto target = kerf::pathFromUtf8 (path);
            auto temp = target;
            temp += ".part";

            {
                std::ofstream out (temp, std::ios::binary | std::ios::trunc);

                if (! out)
                    return false;

                out.write (reinterpret_cast<const char*> (data.data()), (std::streamsize) data.size());

                if (! out)
                    return false;
            }

            std::error_code ec;
            std::filesystem::rename (temp, target, ec);
            return ! ec;
        }

        std::string fileName (const std::string& path)
        {
            return kerf::pathToUtf8 (kerf::pathFromUtf8 (path).filename());
        }
    }

    std::string lengthLabel (double beats)
    {
        long long num = std::llround (beats * 8);    // in 32nd notes
        long long den = 32;

        if (num <= 0)
            return "0";

        while (num % 2 == 0 && den > 1)
        {
            num /= 2;
            den /= 2;
        }

        return std::to_string (num) + "/" + std::to_string (den);
    }

    std::string positionLabel (double beat)
    {
        const long long sixteenths = std::llround (std::floor (beat * 4 + 1e-6));
        const long long bar = sixteenths / 16 + 1;
        const long long inBar = sixteenths % 16;
        return std::to_string (bar) + "." + std::to_string (inBar / 4 + 1) + "." + std::to_string (inBar % 4 + 1);
    }

    std::string noteLabel (int note)
    {
        static const char* const names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        note = std::clamp (note, 0, 127);
        return std::string (names[note % 12]) + std::to_string (note / 12 - 1);
    }

    Studio::Studio (Player& player, StudioHost host) : player_ (player), host_ (std::move (host))
    {
        setProject (newProject());
    }

    // ------------------------------------------------------------------------------- the project

    void Studio::setProject (Project p, const std::string& file)
    {
        tidy (p);
        project_ = std::move (p);
        file_ = file;
        dirty_ = false;
        undo_.clear();
        redo_.clear();

        if (project_.quantize > 0)
            grid_ = std::clamp (project_.quantize, 0.125, 1.0);

        cursorBeat_ = 0.0;
        firstBeat_ = 0.0;

        // Start where the active track's notes are, or around middle C.
        const auto& notes = activeTrack().notes;
        cursorNote_ = notes.empty() ? 60 : notes.front().note;
        lowNote_ = std::clamp (cursorNote_ - layout::kRows / 2, 0, 127 - layout::kRows + 1);

        player_.setProject (project_);
    }

    const Track& Studio::activeTrack() const
    {
        const Track* t = project_.track (project_.activeId);
        return t != nullptr ? *t : project_.tracks.front();
    }

    Track& Studio::active()
    {
        Track* t = project_.track (project_.activeId);
        return t != nullptr ? *t : project_.tracks.front();
    }

    void Studio::pushUndo()
    {
        undo_.push_back (project_);

        if (undo_.size() > kUndoSteps)
            undo_.erase (undo_.begin());

        redo_.clear();
    }

    void Studio::edited()
    {
        dirty_ = true;
        player_.setProject (project_);
    }

    void Studio::undo()
    {
        if (undo_.empty())
        {
            say ("Nothing to undo");
            return;
        }

        redo_.push_back (std::move (project_));
        project_ = std::move (undo_.back());
        undo_.pop_back();
        edited();
        say ("Undone");
    }

    void Studio::redo()
    {
        if (redo_.empty())
        {
            say ("Nothing to redo");
            return;
        }

        undo_.push_back (std::move (project_));
        project_ = std::move (redo_.back());
        redo_.pop_back();
        edited();
        say ("Redone");
    }

    void Studio::say (const std::string& text)
    {
        toast_ = text;
        toastLeft_ = kToastSeconds;
    }

    // ------------------------------------------------------------------------------------ editing

    int Studio::noteAtCursor() const
    {
        const auto& notes = activeTrack().notes;
        constexpr double eps = 1e-9;

        // The latest start wins when notes overlap: that is the one drawn on top.
        int found = -1;

        for (size_t i = 0; i < notes.size(); ++i)
        {
            const auto& n = notes[i];

            if (n.note == cursorNote_ && n.startBeat <= cursorBeat_ + eps && cursorBeat_ < n.endBeat() - eps)
                if (found < 0 || n.startBeat >= notes[(size_t) found].startBeat)
                    found = (int) i;
        }

        return found;
    }

    void Studio::moveCursor (double beats, int semitones)
    {
        const double loop = project_.loopBeats();
        double b = cursorBeat_ + beats;

        // Round the loop, both ways.
        if (b >= loop - 1e-9) b -= loop;
        if (b < -1e-9) b += loop;

        cursorBeat_ = std::clamp (std::round (b / grid_) * grid_, 0.0, loop - grid_);
        cursorNote_ = std::clamp (cursorNote_ + semitones, 0, 127);

        // Keep the cursor on screen, with a step of room at the edges.
        if (cursorNote_ < lowNote_ + 1) lowNote_ = cursorNote_ - 1;
        if (cursorNote_ > lowNote_ + layout::kRows - 2) lowNote_ = cursorNote_ - layout::kRows + 2;
        lowNote_ = std::clamp (lowNote_, 0, 128 - layout::kRows);

        const double visible = layout::visibleBeats (grid_);

        if (cursorBeat_ < firstBeat_ + grid_ - 1e-9) firstBeat_ = cursorBeat_ - grid_;
        if (cursorBeat_ > firstBeat_ + visible - 2 * grid_ + 1e-9) firstBeat_ = cursorBeat_ - visible + 2 * grid_;

        firstBeat_ = std::clamp (firstBeat_, 0.0, std::max (0.0, loop - visible + grid_));
        firstBeat_ = std::floor (firstBeat_ / grid_ + 1e-9) * grid_;
    }

    void Studio::toggleNote()
    {
        auto& t = active();
        const int at = noteAtCursor();
        pushUndo();

        if (at >= 0)
        {
            newLength_ = t.notes[(size_t) at].durBeats;    // the next note gets the deleted one's length
            t.notes.erase (t.notes.begin() + at);
            edited();
            return;
        }

        Note n;
        n.note = cursorNote_;
        n.velocity = t.velocity;
        n.startBeat = cursorBeat_;
        n.durBeats = std::min (newLength_, project_.loopBeats() - cursorBeat_);
        t.notes.push_back (n);
        edited();

        if (! player_.playing())
            player_.preview (t.output, t.channel, n.note, n.velocity, 0.2);
    }

    void Studio::changeLength (int dir)
    {
        const int at = noteAtCursor();

        if (at < 0)
        {
            newLength_ = std::clamp (newLength_ + dir * grid_, grid_, project_.loopBeats());
            newLength_ = std::round (newLength_ / grid_) * grid_;
            say ("New notes: " + lengthLabel (newLength_));
            return;
        }

        auto& n = active().notes[(size_t) at];
        const double longest = project_.loopBeats() - n.startBeat;
        const double next = std::clamp (n.durBeats + dir * grid_, grid_, longest);

        if (std::abs (next - n.durBeats) < 1e-9)
            return;

        pushUndo();
        n.durBeats = next;
        newLength_ = next;
        edited();
    }

    void Studio::changeVelocity (int dir)
    {
        const int at = noteAtCursor();

        if (at < 0)
            return;

        auto& t = active();
        auto& n = t.notes[(size_t) at];
        const int next = std::clamp (n.velocity + dir * 8, 1, 127);

        if (next == n.velocity)
            return;

        pushUndo();
        n.velocity = next;
        edited();

        if (! player_.playing())
            player_.preview (t.output, t.channel, n.note, n.velocity, 0.15);
    }

    void Studio::selectTrack (int dir)
    {
        auto& tracks = project_.tracks;
        size_t i = 0;

        while (i < tracks.size() && tracks[i].id != project_.activeId)
            ++i;

        const int next = std::clamp ((int) i + dir, 0, (int) tracks.size() - 1);
        project_.activeId = tracks[(size_t) next].id;

        // When none of the track's notes is on screen, go to them.
        const auto& notes = tracks[(size_t) next].notes;
        const bool seen = std::any_of (notes.begin(), notes.end(), [this] (const Note& n) { return n.note >= lowNote_ && n.note < lowNote_ + layout::kRows; });

        if (! notes.empty() && ! seen)
        {
            int low = 127, high = 0;

            for (const auto& n : notes)
            {
                low = std::min (low, n.note);
                high = std::max (high, n.note);
            }

            lowNote_ = std::clamp ((low + high) / 2 - layout::kRows / 2, 0, 128 - layout::kRows);
            moveCursor (0, std::clamp (cursorNote_, lowNote_ + 1, lowNote_ + layout::kRows - 2) - cursorNote_);
        }
    }

    void Studio::setGrid (int dir)
    {
        int i = 0;

        while (i < 3 && std::abs (kGrids[i] - grid_) > 1e-9)
            ++i;

        i = std::clamp (i + dir, 0, 3);
        grid_ = kGrids[i];
        project_.quantize = grid_;
        cursorBeat_ = std::floor (cursorBeat_ / grid_ + 1e-9) * grid_;
        moveCursor (0, 0);
        say ("Grid 1/" + std::to_string ((int) std::lround (4 / grid_)));
    }

    void Studio::togglePlay()
    {
        if (player_.playing())
            player_.stop();
        else
            player_.play();
    }

    void Studio::addBars (int n, bool copy)
    {
        if (project_.loopBars + n > kMaxBars)
        {
            say ("A loop has at most " + std::to_string (kMaxBars) + " bars");
            return;
        }

        if (copy && n > project_.loopBars)
        {
            say ("There are only " + std::to_string (project_.loopBars) + " bars to copy");
            return;
        }

        pushUndo();
        const double startNew = project_.loopBeats();

        // As the web app's "copy previous": the last n bars, every track, repeated after the loop.
        if (copy)
        {
            const double from = startNew - n * kBeatsPerBar;
            const double offset = n * kBeatsPerBar;

            for (auto& t : project_.tracks)
            {
                std::vector<Note> copies;

                for (const auto& note : t.notes)
                    if (note.startBeat >= from && note.startBeat < startNew)
                        copies.push_back ({ note.note, note.velocity, note.startBeat + offset, note.durBeats });

                t.notes.insert (t.notes.end(), copies.begin(), copies.end());
            }
        }

        project_.loopBars += n;
        tidy (project_);
        edited();
        say ((copy ? "Copied " : "Added ") + std::to_string (n) + (n == 1 ? " bar" : " bars"));
    }

    void Studio::stepInput (int note, int velocity)
    {
        cursorNote_ = note;
        auto& t = active();
        pushUndo();

        // A note already there with that pitch is replaced.
        const int at = noteAtCursor();

        if (at >= 0)
            t.notes.erase (t.notes.begin() + at);

        Note n;
        n.note = note;
        n.velocity = std::clamp (velocity, 1, 127);
        n.startBeat = cursorBeat_;
        n.durBeats = std::min (newLength_, project_.loopBeats() - cursorBeat_);
        t.notes.push_back (n);
        edited();
        moveCursor (newLength_, 0);
    }

    void Studio::midiIn (const kerf::MidiMessage& m)
    {
        const auto& t = activeTrack();

        if (m.isNoteOn() || m.isNoteOff())
        {
            // Played through to the active track, on its channel.
            const uint8_t bytes[3] = { (uint8_t) ((m.isNoteOn() ? 0x90 : 0x80) | (t.channel & 15)), m.data1, m.isNoteOn() ? m.data2 : (uint8_t) 0 };
            player_.sendNow (t.output, bytes, 3);

            if (m.isNoteOn() && ! player_.playing() && screen_ == Screen::roll)
                stepInput (m.data1, m.data2);
        }
        else if (m.command() == 0xB0 || m.command() == 0xE0 || m.command() == 0xD0)
        {
            // Controllers, pitch bend and pressure go through too.
            const uint8_t bytes[3] = { (uint8_t) (m.command() | (t.channel & 15)), m.data1, m.data2 };
            player_.sendNow (t.output, bytes, m.command() == 0xD0 ? 2 : 3);
        }
    }

    // ------------------------------------------------------------------------------------ outputs

    std::vector<MidiOutputInfo> Studio::outputs() const
    {
        return host_.outputs ? host_.outputs() : std::vector<MidiOutputInfo> {};
    }

    std::string Studio::outputLabel (const Track& t) const
    {
        if (t.output.empty())
            return "All outputs";

        for (const auto& o : outputs())
            if (o.name == t.output)
                return t.output;

        return t.output + " (not connected)";
    }

    // ---------------------------------------------------------------------------------- the frame

    void Studio::update (const Pad& pad, float dt)
    {
        time_ += dt;

        if (toastLeft_ > 0)
            toastLeft_ = std::max (0.0f, toastLeft_ - dt);

        // The way out from anywhere: SELECT + START held together for a second.
        if (pad.held[(int) Btn::Select] >= 1.0f && pad.held[(int) Btn::Start] >= 1.0f)
        {
            quit_ = true;
            return;
        }

        switch (screen_)
        {
            case Screen::roll: updateRoll (pad); break;
            case Screen::menu: updateMenu (pad); break;
            case Screen::files: updateFiles (pad); break;
        }
    }

    void Studio::updateRoll (const Pad& pad)
    {
        const bool y = down (pad, Btn::Y);
        const bool x = down (pad, Btn::X);
        xHeld_ = x;
        yHeld_ = y && ! x;

        if (tapped (pad, Btn::Start)) togglePlay();
        if (tapped (pad, Btn::Select)) { screen_ = Screen::menu; menuIndex_ = std::max (menuIndex_, 1); return; }

        if (x)
        {
            if (pressed (pad, Btn::Left)) changeLength (-1);
            if (pressed (pad, Btn::Right)) changeLength (1);
            if (pressed (pad, Btn::Up)) changeVelocity (1);
            if (pressed (pad, Btn::Down)) changeVelocity (-1);
        }
        else if (y)
        {
            if (pressed (pad, Btn::Left)) moveCursor (-kBeatsPerBar, 0);
            if (pressed (pad, Btn::Right)) moveCursor (kBeatsPerBar, 0);
            if (pressed (pad, Btn::Up)) moveCursor (0, 12);
            if (pressed (pad, Btn::Down)) moveCursor (0, -12);
            if (tapped (pad, Btn::B)) redo();
        }
        else
        {
            if (pressed (pad, Btn::Left)) moveCursor (-grid_, 0);
            if (pressed (pad, Btn::Right)) moveCursor (grid_, 0);
            if (pressed (pad, Btn::Up)) moveCursor (0, 1);
            if (pressed (pad, Btn::Down)) moveCursor (0, -1);
            if (tapped (pad, Btn::B)) undo();
        }

        if (tapped (pad, Btn::A)) toggleNote();
        if (tapped (pad, Btn::L1)) selectTrack (-1);
        if (tapped (pad, Btn::R1)) selectTrack (1);
        if (tapped (pad, Btn::L2)) setGrid (-1);
        if (tapped (pad, Btn::R2)) setGrid (1);
    }

    // ------------------------------------------------------------------------------------- menu

    std::vector<Studio::MenuItem> Studio::menuItems()
    {
        std::vector<MenuItem> items;
        auto section = [&] (const std::string& label) { items.push_back ({ label, {}, {}, {}, true }); };
        auto& t = active();

        section ("Loop");

        items.push_back ({ "Tempo", [this] { return formatNumber (project_.bpm) + " BPM"; },
                           [this] (int d) { pushUndo(); project_.bpm = std::clamp (std::round (project_.bpm) + d, 20.0, 300.0); edited(); }, {} });

        items.push_back ({ "Loop length", [this] { return std::to_string (project_.loopBars) + (project_.loopBars == 1 ? " bar" : " bars"); },
                           [this] (int d)
                           {
                               const int n = std::clamp (project_.loopBars + (d > 0 ? 1 : -1) * (std::abs (d) >= 10 ? 4 : 1), 1, kMaxBars);

                               if (n == project_.loopBars)
                                   return;

                               pushUndo();
                               project_.loopBars = n;
                               tidy (project_);          // a shorter loop drops and cuts notes, as in the web app
                               moveCursor (0, 0);
                               edited();
                           }, {} });

        auto barSteps = [this] (int d)
        {
            int i = 0;

            while (i < 4 && kBarSteps[i] != addBarsCount_)
                ++i;

            addBarsCount_ = kBarSteps[std::clamp (i + (d > 0 ? 1 : -1), 0, 4)];
        };

        items.push_back ({ "Add empty bars", [this] { return "+" + std::to_string (addBarsCount_); }, barSteps, [this] { addBars (addBarsCount_, false); } });
        items.push_back ({ "Copy last bars", [this] { return "+" + std::to_string (addBarsCount_); }, barSteps, [this] { addBars (addBarsCount_, true); } });

        items.push_back ({ "MIDI clock out", [this] { return std::string (clock_ ? "On" : "Off"); },
                           [this] (int) { clock_ = ! clock_; player_.setClock (clock_); }, [this] { clock_ = ! clock_; player_.setClock (clock_); } });

        section ("Track " + std::to_string (t.id) + ": " + t.name);

        items.push_back ({ "Output", [this] { return outputLabel (activeTrack()); },
                           [this] (int d)
                           {
                               std::vector<std::string> names { "" };

                               for (const auto& o : outputs())
                                   names.push_back (o.name);

                               auto& tr = active();
                               auto it = std::find (names.begin(), names.end(), tr.output);
                               int i = it == names.end() ? 0 : (int) (it - names.begin());
                               i = ((i + (d > 0 ? 1 : -1)) % (int) names.size() + (int) names.size()) % (int) names.size();
                               pushUndo();
                               tr.output = names[(size_t) i];
                               edited();
                           }, {} });

        items.push_back ({ "Channel", [this] { return std::to_string (activeTrack().channel + 1); },
                           [this] (int d) { pushUndo(); auto& tr = active(); tr.channel = std::clamp (tr.channel + (d > 0 ? 1 : -1), 0, 15); edited(); }, {} });

        items.push_back ({ "Velocity of new notes", [this] { return std::to_string (activeTrack().velocity); },
                           [this] (int d) { auto& tr = active(); tr.velocity = std::clamp (tr.velocity + d, 1, 127); dirty_ = true; }, {} });

        items.push_back ({ "Mute", [this] { return std::string (activeTrack().muted ? "On" : "Off"); },
                           [this] (int) { pushUndo(); active().muted = ! active().muted; edited(); },
                           [this] { pushUndo(); active().muted = ! active().muted; edited(); } });

        items.push_back ({ "Quantize notes to the grid", {}, {}, [this]
                           {
                               pushUndo();

                               for (auto& n : active().notes)
                                   n.startBeat = std::round (n.startBeat / grid_) * grid_;

                               tidy (project_);
                               edited();
                               say ("Quantized to 1/" + std::to_string ((int) std::lround (4 / grid_)));
                           } });

        items.push_back ({ "Clear track", {}, {}, [this] { pushUndo(); active().notes.clear(); edited(); say ("Track cleared (B undoes)"); } });

        items.push_back ({ "New track", {}, {}, [this]
                           {
                               pushUndo();
                               const int id = project_.nextTrackId();
                               const auto& colors = trackColors();
                               project_.tracks.push_back (newTrack (id, colors[(size_t) (project_.tracks.size() % colors.size())]));
                               project_.activeId = id;
                               edited();
                               say ("Track " + std::to_string (id) + " added");
                           } });

        items.push_back ({ "Delete track", {}, {}, [this]
                           {
                               if (project_.tracks.size() <= 1)
                               {
                                   say ("The last track stays");
                                   return;
                               }

                               pushUndo();
                               auto& tracks = project_.tracks;
                               auto it = std::find_if (tracks.begin(), tracks.end(), [&] (const Track& tr) { return tr.id == project_.activeId; });
                               const auto at = it - tracks.begin();
                               tracks.erase (it);
                               project_.activeId = tracks[(size_t) std::min<std::ptrdiff_t> (at, (std::ptrdiff_t) tracks.size() - 1)].id;
                               edited();
                               say ("Track deleted (B undoes)");
                           } });

        section ("Project");

        items.push_back ({ "Save", [this] { return file_.empty() ? std::string ("new file") : fileName (file_); }, {}, [this]
                           {
                               if (file_.empty())
                               {
                                   const std::string dir = host_.projectsDir ? host_.projectsDir() : std::string (".");
                                   const std::string stamp = host_.timestamp ? host_.timestamp() : std::string ("project");
                                   saveTo (dir + "/voltaseq-" + stamp + ".zip");
                               }
                               else
                               {
                                   saveTo (file_);
                               }
                           } });

        items.push_back ({ "Save as new file", {}, {}, [this]
                           {
                               const std::string dir = host_.projectsDir ? host_.projectsDir() : std::string (".");
                               const std::string stamp = host_.timestamp ? host_.timestamp() : std::string ("project");
                               saveTo (dir + "/voltaseq-" + stamp + ".zip");
                           } });

        items.push_back ({ "Open...", {}, {}, [this] { openFiles(); } });
        items.push_back ({ "New project", {}, {}, [this] { pushUndo(); auto undo = std::move (undo_); setProject (newProject()); undo_ = std::move (undo); dirty_ = true; say ("New project (B undoes)"); } });
        items.push_back ({ "All notes off", {}, {}, [this] { player_.panic(); say ("All notes off"); } });
        items.push_back ({ "Quit", {}, {}, [this] { quit_ = true; } });
        return items;
    }

    std::vector<std::string> Studio::menuLines() const
    {
        auto items = const_cast<Studio*> (this)->menuItems();
        std::vector<std::string> out;

        for (const auto& item : items)
            out.push_back (item.section ? "# " + item.label : item.label + (item.value ? ": " + item.value() : std::string()));

        return out;
    }

    void Studio::updateMenu (const Pad& pad)
    {
        auto items = menuItems();
        const int count = (int) items.size();
        menuIndex_ = std::clamp (menuIndex_, 0, count - 1);

        auto step = [&] (int dir)
        {
            int i = menuIndex_;

            do
                i = (i + dir + count) % count;
            while (items[(size_t) i].section);

            menuIndex_ = i;
        };

        if (items[(size_t) menuIndex_].section)
            step (1);

        if (tapped (pad, Btn::B) || tapped (pad, Btn::Select)) { screen_ = Screen::roll; return; }
        if (tapped (pad, Btn::Start)) togglePlay();
        if (pressed (pad, Btn::Up)) step (-1);
        if (pressed (pad, Btn::Down)) step (1);

        auto& item = items[(size_t) menuIndex_];

        if (item.change)
        {
            if (pressed (pad, Btn::Left)) item.change (-1);
            if (pressed (pad, Btn::Right)) item.change (1);
            if (pressed (pad, Btn::L1)) item.change (-10);
            if (pressed (pad, Btn::R1)) item.change (10);
        }

        if (tapped (pad, Btn::A) && item.activate)
        {
            item.activate();

            // Actions that change the screen have done so; the others close the menu, so the result shows.
            if (screen_ == Screen::menu && ! item.value)
                screen_ = Screen::roll;
        }
    }

    // ------------------------------------------------------------------------------------- files

    void Studio::openFiles()
    {
        namespace fs = std::filesystem;
        files_.clear();
        fileIndex_ = 0;
        const std::string dir = host_.projectsDir ? host_.projectsDir() : std::string (".");
        std::vector<std::pair<fs::file_time_type, std::string>> found;
        std::error_code ec;

        for (const auto& e : fs::directory_iterator (kerf::pathFromUtf8 (dir), ec))
        {
            if (! e.is_regular_file (ec))
                continue;

            auto ext = e.path().extension().string();
            std::transform (ext.begin(), ext.end(), ext.begin(), [] (unsigned char c) { return (char) std::tolower (c); });

            if (ext == ".zip")
                found.push_back ({ e.last_write_time (ec), kerf::pathToUtf8 (e.path().filename()) });
        }

        // Newest first.
        std::sort (found.begin(), found.end(), [] (const auto& a, const auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });

        for (const auto& f : found)
            files_.push_back (f.second);

        screen_ = Screen::files;
    }

    void Studio::updateFiles (const Pad& pad)
    {
        if (tapped (pad, Btn::B)) { screen_ = Screen::menu; return; }
        if (files_.empty()) return;

        if (pressed (pad, Btn::Up)) fileIndex_ = std::max (0, fileIndex_ - 1);
        if (pressed (pad, Btn::Down)) fileIndex_ = std::min ((int) files_.size() - 1, fileIndex_ + 1);
        if (pressed (pad, Btn::L1)) fileIndex_ = std::max (0, fileIndex_ - 10);
        if (pressed (pad, Btn::R1)) fileIndex_ = std::min ((int) files_.size() - 1, fileIndex_ + 10);

        if (tapped (pad, Btn::A))
        {
            const std::string dir = host_.projectsDir ? host_.projectsDir() : std::string (".");

            if (loadFrom (dir + "/" + files_[(size_t) fileIndex_]))
                screen_ = Screen::roll;
        }
    }

    bool Studio::saveTo (const std::string& path)
    {
        std::error_code ec;
        std::filesystem::create_directories (kerf::pathFromUtf8 (path).parent_path(), ec);

        if (! writeFile (path, saveZip (project_)))
        {
            say ("Could not save " + fileName (path));
            return false;
        }

        file_ = path;
        dirty_ = false;
        say ("Saved " + fileName (path));
        return true;
    }

    bool Studio::loadFrom (const std::string& path)
    {
        zip::Bytes data;

        if (! readFile (path, data))
        {
            say ("Could not read " + fileName (path));
            return false;
        }

        Project p;
        std::string error;

        if (! loadZip (data, p, error))
        {
            say (error);
            return false;
        }

        if (player_.playing())
            player_.stop();

        setProject (std::move (p), path);
        say ("Opened " + fileName (path));
        return true;
    }
}
