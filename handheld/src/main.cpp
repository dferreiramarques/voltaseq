// VoltaSeq for handhelds: the SDL2 host. It opens the window, the game pads and MIDI, and runs the
// Studio (studio.h) at 60 frames per second. The Studio itself never touches SDL.
//
//   voltaseq [--fullscreen | --windowed] [--scale N] [--no-midi] [project.zip]
//
// Projects are .zip files as the web app saves them (without compression), in projects/ next to
// the program. What was open is kept in projects/.autosave.zip when the program ends, and comes
// back at the next start.

#define SDL_MAIN_HANDLED
#include <SDL.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <vector>

#include "config.h"
#include "idle_inhibit.h"
#include "input.h"
#include "midi.h"
#include "midi_io.h"
#include "path_util.h"
#include "player.h"
#include "sdl_input.h"
#include "studio.h"

namespace fs = std::filesystem;
using namespace voltaseq;

namespace
{
    constexpr int kScreenW = 640;
    constexpr int kScreenH = 480;
    constexpr const char* kVersion = "0.1.0";

    std::FILE* gLog = nullptr;

    void logLine (const char* fmt, ...)
    {
        char line[1024];
        va_list args;
        va_start (args, fmt);
        std::vsnprintf (line, sizeof line, fmt, args);
        va_end (args);
        std::fprintf (stderr, "%s\n", line);

        if (gLog != nullptr)
        {
            std::fprintf (gLog, "%s\n", line);
            std::fflush (gLog);
        }
    }

    struct Options
    {
        std::string file;
        int fullscreen = -1;        // -1: on a handheld (no desktop) yes, elsewhere no
        int scale = 2;
        bool noMidi = false;
        bool help = false;
    };

    bool parseArgs (int argc, char** argv, Options& opt)
    {
        for (int i = 1; i < argc; ++i)
        {
            const std::string a = argv[i];

            if (a == "--fullscreen") opt.fullscreen = 1;
            else if (a == "--windowed") opt.fullscreen = 0;
            else if (a == "--no-midi") opt.noMidi = true;
            else if (a == "--help" || a == "-h") opt.help = true;
            else if (a == "--scale" && i + 1 < argc) opt.scale = std::clamp (std::atoi (argv[++i]), 1, 4);
            else if (! a.empty() && a[0] != '-') opt.file = a;
            else return false;
        }

        return true;
    }

    // The player calls this from its own thread: track outputs are names ("Behringer TD-3"), which
    // stay the same when a device is plugged in again; MidiIo wants the id it has now.
    class MidiIoSink : public MidiSink
    {
    public:
        explicit MidiIoSink (kerf::ui::MidiIo& midi) : midi_ (midi) {}

        void refresh()
        {
            auto list = midi_.outputs();
            std::lock_guard<std::mutex> lock (mutex_);
            outputs_ = std::move (list);
        }

        std::vector<kerf::ui::MidiOutputInfo> outputs() const
        {
            std::lock_guard<std::mutex> lock (mutex_);
            return outputs_;
        }

        void send (const std::string& output, const uint8_t* bytes, size_t size) override
        {
            if (output.empty())
            {
                midi_.send ({}, bytes, size);    // every output
                return;
            }

            std::string id;

            {
                std::lock_guard<std::mutex> lock (mutex_);

                for (const auto& o : outputs_)
                    if (o.name == output)
                        id = o.id;
            }

            if (! id.empty())
                midi_.send (id, bytes, size);    // a device that is not connected gets nothing
        }

    private:
        kerf::ui::MidiIo& midi_;
        mutable std::mutex mutex_;
        std::vector<kerf::ui::MidiOutputInfo> outputs_;
    };

    bool readBytes (const fs::path& path, zip::Bytes& out)
    {
        std::ifstream in (path, std::ios::binary);

        if (! in)
            return false;

        out.assign (std::istreambuf_iterator<char> (in), std::istreambuf_iterator<char>());
        return true;
    }

    bool writeBytes (const fs::path& path, const zip::Bytes& data)
    {
        auto temp = path;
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
        fs::rename (temp, path, ec);
        return ! ec;
    }

    std::string timestamp()
    {
        const std::time_t t = std::time (nullptr);
        std::tm tm {};
#if defined(_WIN32)
        localtime_s (&tm, &t);
#else
        localtime_r (&t, &tm);
#endif
        char buf[32];
        std::strftime (buf, sizeof buf, "%Y%m%d-%H%M%S", &tm);
        return buf;
    }

    // The session: the project as it was, and the file it came from.
    void saveSession (const Studio& studio, const fs::path& dir)
    {
        if (! writeBytes (dir / ".autosave.zip", saveZip (studio.project())))
        {
            logLine ("autosave: could not write %s", kerf::pathToUtf8 (dir / ".autosave.zip").c_str());
            return;
        }

        std::ofstream info (dir / ".autosave.txt", std::ios::trunc);
        info << studio.file() << "\n" << (studio.dirty() ? 1 : 0) << "\n";
    }

    void loadSession (Studio& studio, const fs::path& dir)
    {
        zip::Bytes data;

        if (! readBytes (dir / ".autosave.zip", data))
            return;

        Project p;
        std::string error;

        if (! loadZip (data, p, error))
        {
            logLine ("autosave: %s", error.c_str());
            return;
        }

        std::string file;
        int dirty = 0;
        std::ifstream info (dir / ".autosave.txt");
        std::getline (info, file);
        info >> dirty;

        std::error_code ec;

        if (! file.empty() && ! fs::exists (kerf::pathFromUtf8 (file), ec))
            file.clear();

        studio.setProject (std::move (p), file);
        logLine ("autosave: the last session is back%s%s", file.empty() ? "" : ", from ", file.c_str());
    }

    struct Video
    {
        SDL_Window* window = nullptr;
        SDL_Renderer* renderer = nullptr;
        SDL_Texture* texture = nullptr;

        ~Video()
        {
            if (texture != nullptr) SDL_DestroyTexture (texture);
            if (renderer != nullptr) SDL_DestroyRenderer (renderer);
            if (window != nullptr) SDL_DestroyWindow (window);
        }
    };

    bool openVideo (Video& v, bool fullscreen, int scale)
    {
        Uint32 flags = SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE;

        if (fullscreen)
            flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;

        v.window = SDL_CreateWindow ("VoltaSeq", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, kScreenW * scale, kScreenH * scale, flags);

        if (v.window == nullptr)
        {
            logLine ("ERROR: could not open a window: %s", SDL_GetError());
            return false;
        }

        SDL_SetHint (SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
        const Uint32 attempts[] = { SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC, SDL_RENDERER_ACCELERATED, SDL_RENDERER_SOFTWARE };

        for (const Uint32 f : attempts)
            if ((v.renderer = SDL_CreateRenderer (v.window, -1, f)) != nullptr)
                break;

        if (v.renderer == nullptr)
        {
            logLine ("ERROR: could not create a renderer: %s", SDL_GetError());
            return false;
        }

        SDL_RenderSetLogicalSize (v.renderer, kScreenW, kScreenH);
        SDL_RenderSetIntegerScale (v.renderer, SDL_TRUE);
        v.texture = SDL_CreateTexture (v.renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, kScreenW, kScreenH);

        if (v.texture == nullptr)
        {
            logLine ("ERROR: could not create the screen texture: %s", SDL_GetError());
            return false;
        }

        SDL_ShowCursor (fullscreen ? SDL_DISABLE : SDL_ENABLE);
        return true;
    }

    int run (const Options& opt, const fs::path& baseDir)
    {
        const fs::path projects = baseDir / "projects";
        std::error_code ec;
        fs::create_directories (projects, ec);

        if (SDL_InitSubSystem (SDL_INIT_JOYSTICK | SDL_INIT_GAMECONTROLLER) != 0)
            logLine ("input: game pads are not available: %s", SDL_GetError());

        const auto dbFile = baseDir / "gamecontrollerdb.txt";

        if (fs::exists (dbFile, ec))
            logLine ("input: gamecontrollerdb.txt: %d mapping(s) added", SDL_GameControllerAddMappingsFromFile (kerf::pathToUtf8 (dbFile).c_str()));

        // A handheld has no desktop to put a window on: full screen there unless asked otherwise.
        const char* videoDriver = SDL_GetCurrentVideoDriver();
        const bool desktop = videoDriver != nullptr && (std::strcmp (videoDriver, "x11") == 0 || std::strcmp (videoDriver, "wayland") == 0
                                                        || std::strcmp (videoDriver, "windows") == 0 || std::strcmp (videoDriver, "cocoa") == 0);
        const bool fullscreen = opt.fullscreen >= 0 ? opt.fullscreen == 1 : ! desktop;

        Video video;

        if (! openVideo (video, fullscreen, fullscreen ? 1 : opt.scale))
            return 1;

        kerf::ui::Config padConfig;
        kerf::ui::PadTracker tracker;
        kerf::ui::SdlInput input (tracker, padConfig);
        input.openExisting();
        logLine ("input: %d pad(s) found", (int) SDL_NumJoysticks());

        if (input.hasPad())
            tracker.preferDevice (kerf::ui::PadTracker::Source::gamepad);

        kerf::MidiInbox inbox;
        kerf::ui::MidiIo midi (inbox);
        midi.setLogger ([] (const std::string& line) { logLine ("%s", line.c_str()); });

        if (! opt.noMidi)
            midi.start();

        MidiIoSink sink (midi);
        Player player (sink);

        StudioHost host;
        host.outputs = [&sink] { return sink.outputs(); };
        host.inputCount = [&midi] { return midi.deviceCount(); };
        host.projectsDir = [projects] { return kerf::pathToUtf8 (projects); };
        host.timestamp = [] { return timestamp(); };

        Studio studio (player, host);

        if (! opt.file.empty())
            studio.loadFrom (opt.file);
        else
            loadSession (studio, projects);

        kerf::ui::IdleInhibit idle;
        kerf::ui::Canvas canvas (kScreenW, kScreenH);
        std::vector<kerf::MidiMessage> incoming;
        const Uint64 freq = SDL_GetPerformanceFrequency();
        Uint64 last = SDL_GetPerformanceCounter();
        Uint64 lastAutosave = last;
        long frame = 0;
        bool isFullscreen = fullscreen;

        while (! studio.wantsQuit())
        {
            const Uint64 frameStart = SDL_GetPerformanceCounter();
            SDL_Event e;
            bool quit = false;

            while (SDL_PollEvent (&e))
            {
                if (e.type == SDL_KEYDOWN && e.key.repeat == 0 && e.key.keysym.scancode == SDL_SCANCODE_F11)
                {
                    isFullscreen = ! isFullscreen;
                    SDL_SetWindowFullscreen (video.window, isFullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
                    SDL_ShowCursor (isFullscreen ? SDL_DISABLE : SDL_ENABLE);
                    continue;
                }

                input.handleEvent (e);
            }

            const Uint64 now = SDL_GetPerformanceCounter();
            const float dt = (float) ((double) (now - last) / (double) freq);
            last = now;

            if (frame % 30 == 0)
                sink.refresh();     // devices come and go: twice a second is plenty

            const kerf::ui::Pad pad = tracker.frame (dt);

            if (pad.quit)
                quit = true;

            if (inbox.tryDrain (incoming))
                for (const auto& m : incoming)
                    studio.midiIn (m);

            studio.update (pad, dt);

            if (frame % 15 == 0)
                idle.set (player.playing());   // muOS must not dim, mute or sleep while it plays

            // The project is kept every minute too, so a flat battery loses little.
            if ((double) (now - lastAutosave) / (double) freq > 60.0 && studio.dirty())
            {
                saveSession (studio, projects);
                lastAutosave = now;
            }

            studio.draw (canvas);
            SDL_UpdateTexture (video.texture, nullptr, canvas.pixels(), canvas.pitchBytes());
            SDL_RenderClear (video.renderer);
            SDL_RenderCopy (video.renderer, video.texture, nullptr, nullptr);
            SDL_RenderPresent (video.renderer);
            ++frame;

            if (quit)
                break;

            const double spent = (double) (SDL_GetPerformanceCounter() - frameStart) / (double) freq;

            if (spent < 1.0 / 60.0 - 0.0015)
                SDL_Delay ((Uint32) ((1.0 / 60.0 - spent) * 1000.0));
        }

        player.stop();
        player.panic();
        saveSession (studio, projects);
        logLine ("bye: %ld frames, %llu MIDI messages sent", frame, (unsigned long long) midi.sentCount());

        // `studio`, `player` (its thread), `sink`, `midi` (its thread) go in that order.
        return 0;
    }
}

int main (int argc, char** argv)
{
    Options opt;

    if (! parseArgs (argc, argv, opt) || opt.help)
    {
        std::printf ("VoltaSeq %s - MIDI sequencer for handhelds\n\n"
                     "usage: voltaseq [--fullscreen | --windowed] [--scale N] [--no-midi] [project.zip]\n\n"
                     "Buttons: D-pad cursor, A note, X+D-pad length/velocity, Y+D-pad bar/octave,\n"
                     "L1/R1 track, L2/R2 grid, B undo, Y+B redo, START play, SELECT menu.\n"
                     "Keyboard: arrows, Enter = A, Esc = B, 1 = X, 2 = Y, Tab = START, 3 = SELECT,\n"
                     "PgUp/PgDn = L1/R1, right Ctrl/Shift = L2/R2, F11 full screen.\n", kVersion);
        return opt.help ? 0 : 2;
    }

    fs::path baseDir = fs::current_path();

    if (char* base = SDL_GetBasePath())
    {
        baseDir = kerf::pathFromUtf8 (base);
        SDL_free (base);
    }

#if defined(_WIN32)
    gLog = _wfopen ((baseDir / "voltaseq-log.txt").c_str(), L"w");
#else
    gLog = std::fopen ((baseDir / "voltaseq-log.txt").c_str(), "w");
#endif

    SDL_version linked;
    SDL_GetVersion (&linked);
    logLine ("VoltaSeq %s, SDL %d.%d.%d", kVersion, (int) linked.major, (int) linked.minor, (int) linked.patch);

    SDL_SetMainReady();

    if (SDL_Init (SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0)
    {
        logLine ("ERROR: SDL could not start: %s", SDL_GetError());
        return 1;
    }

    const int code = run (opt, baseDir);
    SDL_Quit();

    if (gLog != nullptr)
        std::fclose (gLog);

    return code;
}
