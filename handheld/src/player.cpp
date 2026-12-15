#include "player.h"

#include <algorithm>
#include <chrono>
#include <utility>

namespace voltaseq
{
    Player::Player (MidiSink& sink) : sink_ (sink)
    {
        thread_ = std::thread ([this] { run(); });
    }

    Player::Player (MidiSink& sink, Manual) : sink_ (sink) {}

    Player::~Player()
    {
        stop();

        {
            std::lock_guard<std::mutex> lock (mutex_);
            quit_ = true;
        }

        wake_.notify_all();

        if (thread_.joinable())
            thread_.join();
    }

    void Player::emit (const std::vector<MidiEvent>& events)
    {
        for (const auto& e : events)
            sink_.send (e.output, e.bytes, (size_t) e.size);
    }

    void Player::setProject (const Project& p)
    {
        std::lock_guard<std::mutex> lock (mutex_);
        seq_.setProject (p);
        bpm_ = p.bpm;
    }

    void Player::setClock (bool on)
    {
        std::lock_guard<std::mutex> lock (mutex_);
        seq_.setClock (on);
    }

    void Player::play (double fromLoopBeat)
    {
        {
            std::lock_guard<std::mutex> lock (mutex_);
            scratch_.clear();
            seq_.start (scratch_, fromLoopBeat);
            emit (scratch_);
            playing_ = true;
            restart_ = true;      // time starts counting now, not at the thread's last wake
            position_ = seq_.loopPosition();
        }

        wake_.notify_all();
    }

    void Player::stop()
    {
        std::lock_guard<std::mutex> lock (mutex_);

        if (! seq_.playing())
            return;

        scratch_.clear();
        seq_.stop (scratch_);
        emit (scratch_);
        playing_ = false;
    }

    void Player::preview (const std::string& output, int channel, int note, int velocity, double seconds)
    {
        {
            std::lock_guard<std::mutex> lock (mutex_);
            channel &= 15;
            note = std::clamp (note, 0, 127);

            // The same note still previewing: end it first.
            for (auto it = previews_.begin(); it != previews_.end(); ++it)
            {
                if (it->output == output && it->channel == channel && it->note == note)
                {
                    const uint8_t off[3] = { (uint8_t) (0x80 | channel), (uint8_t) note, 0 };
                    sink_.send (output, off, 3);
                    previews_.erase (it);
                    break;
                }
            }

            const uint8_t on[3] = { (uint8_t) (0x90 | channel), (uint8_t) note, (uint8_t) std::clamp (velocity, 1, 127) };
            sink_.send (output, on, 3);
            previews_.push_back ({ seconds, output, channel, note });
        }

        wake_.notify_all();
    }

    void Player::sendNow (const std::string& output, const uint8_t* bytes, size_t size)
    {
        std::lock_guard<std::mutex> lock (mutex_);
        sink_.send (output, bytes, size);
    }

    void Player::panic()
    {
        std::lock_guard<std::mutex> lock (mutex_);
        previews_.clear();

        for (int ch = 0; ch < 16; ++ch)
        {
            const uint8_t allOff[3] = { (uint8_t) (0xB0 | ch), 123, 0 };
            sink_.send ("", allOff, 3);
        }
    }

    void Player::step (double seconds)
    {
        if (seq_.playing())
        {
            scratch_.clear();
            seq_.render (seconds * bpm_ / 60.0, scratch_);
            emit (scratch_);
            position_ = seq_.loopPosition();
        }

        for (auto it = previews_.begin(); it != previews_.end();)
        {
            it->secondsLeft -= seconds;

            if (it->secondsLeft <= 0)
            {
                const uint8_t off[3] = { (uint8_t) (0x80 | it->channel), (uint8_t) it->note, 0 };
                sink_.send (it->output, off, 3);
                it = previews_.erase (it);
            }
            else
            {
                ++it;
            }
        }
    }

    void Player::advanceSeconds (double seconds)
    {
        std::lock_guard<std::mutex> lock (mutex_);
        step (seconds);
    }

    void Player::run()
    {
        using clock = std::chrono::steady_clock;
        auto last = clock::now();
        std::unique_lock<std::mutex> lock (mutex_);

        while (! quit_)
        {
            const bool busy = seq_.playing() || ! previews_.empty();

            // Idle: sleep until something is played (play() and preview() wake the thread).
            if (busy)
                wake_.wait_for (lock, std::chrono::milliseconds (1));
            else
                wake_.wait_for (lock, std::chrono::milliseconds (100));

            const auto now = clock::now();
            const double seconds = restart_ ? 0.0 : std::chrono::duration<double> (now - last).count();
            last = now;
            restart_ = false;

            if (quit_)
                break;

            // A long pause (the device was asleep) is not caught up note by note.
            step (std::min (seconds, 0.25));
        }
    }
}
