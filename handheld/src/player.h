#pragma once

// Plays the sequencer in real time: a thread that wakes every millisecond while playing, moves the
// sequencer on by the time that passed and sends what came out. It also plays short preview notes
// (a note placed in the editor, a key pressed on a MIDI keyboard) whether or not the loop plays.
//
// The UI thread never touches the sequencer: it hands over a copy of the project with
// setProject() after each edit, and reads the play position for the playhead.

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "project.h"
#include "sequencer.h"

namespace voltaseq
{
    // Where the messages go. send() takes one complete message; `output` is a track's output name,
    // empty for every output.
    class MidiSink
    {
    public:
        virtual ~MidiSink() = default;
        virtual void send (const std::string& output, const uint8_t* bytes, size_t size) = 0;
    };

    class Player
    {
    public:
        explicit Player (MidiSink& sink);
        ~Player();

        Player (const Player&) = delete;
        Player& operator= (const Player&) = delete;

        void setProject (const Project& p);
        void setClock (bool on);

        void play (double fromLoopBeat = 0.0);
        void stop();
        bool playing() const noexcept { return playing_.load(); }
        double loopPosition() const noexcept { return position_.load(); }   // for the playhead

        // A note that sounds now and ends by itself after `seconds`.
        void preview (const std::string& output, int channel, int note, int velocity, double seconds = 0.25);

        // Sends one message now, outside the loop (a key played on a MIDI keyboard, passed through).
        void sendNow (const std::string& output, const uint8_t* bytes, size_t size);

        // Ends every note on every channel of every output (all notes off, CC 123) - a panic button.
        void panic();

        // Tests: drive the clock by hand instead of the thread (no thread is started).
        struct Manual {};
        Player (MidiSink& sink, Manual);
        void advanceSeconds (double seconds);

    private:
        struct PreviewOff
        {
            double secondsLeft;
            std::string output;
            int channel;
            int note;
        };

        void run();
        void step (double seconds);                  // under mutex_
        void emit (const std::vector<MidiEvent>& events);

        MidiSink& sink_;
        mutable std::mutex mutex_;
        std::condition_variable wake_;
        Sequencer seq_;
        double bpm_ = 120.0;
        std::vector<PreviewOff> previews_;
        std::vector<MidiEvent> scratch_;
        std::atomic<bool> playing_ { false };
        std::atomic<double> position_ { 0.0 };
        bool quit_ = false;
        bool restart_ = false;
        std::thread thread_;
    };
}
