#include "sequencer.h"

#include <algorithm>
#include <cmath>

namespace voltaseq
{
    namespace
    {
        constexpr int kClockPerBeat = 24;

        MidiEvent systemEvent (double beat, uint8_t status)
        {
            MidiEvent e;
            e.beat = beat;
            e.bytes[0] = status;
            e.size = 1;
            return e;
        }
    }

    MidiEvent channelEvent (double beat, const std::string& output, uint8_t status, uint8_t d1, uint8_t d2)
    {
        MidiEvent e;
        e.beat = beat;
        e.output = output;
        e.bytes[0] = status;
        e.bytes[1] = d1;
        e.bytes[2] = d2;
        e.size = 3;
        return e;
    }

    void Sequencer::setProject (const Project& p)
    {
        parts_.clear();

        for (const auto& t : p.tracks)
        {
            Part part;
            part.output = t.output;
            part.channel = t.channel & 15;
            part.muted = t.muted;
            part.notes = t.notes;
            std::stable_sort (part.notes.begin(), part.notes.end(), [] (const Note& a, const Note& b) { return a.startBeat < b.startBeat; });
            parts_.push_back (std::move (part));
        }

        loopBeats_ = std::max (1.0, p.loopBeats());

        if (loopPos_ >= loopBeats_)
            loopPos_ = std::fmod (loopPos_, loopBeats_);
    }

    void Sequencer::start (std::vector<MidiEvent>& out, double fromLoopBeat)
    {
        if (playing_)
            stop (out);

        playing_ = true;
        elapsed_ = 0.0;
        ticks_ = 0;
        loopPos_ = std::clamp (fromLoopBeat, 0.0, loopBeats_);

        if (loopPos_ >= loopBeats_)
            loopPos_ = 0.0;

        if (clock_)
            out.push_back (systemEvent (0.0, 0xFA));
    }

    void Sequencer::stop (std::vector<MidiEvent>& out)
    {
        if (! playing_)
            return;

        dueUntil (elapsed_, false, out);

        // Whatever is still sounding ends now.
        for (const auto& off : pending_)
            out.push_back (channelEvent (elapsed_, off.output, (uint8_t) (0x80 | off.channel), (uint8_t) off.note, 0));

        pending_.clear();

        if (clock_)
            out.push_back (systemEvent (elapsed_, 0xFC));

        playing_ = false;
    }

    void Sequencer::noteOn (double at, const Part& part, const Note& n, std::vector<MidiEvent>& out)
    {
        // The same note still sounding on the same channel and output: end it first.
        for (auto it = pending_.begin(); it != pending_.end(); ++it)
        {
            if (it->note == n.note && it->channel == part.channel && it->output == part.output)
            {
                out.push_back (channelEvent (at, part.output, (uint8_t) (0x80 | part.channel), (uint8_t) n.note, 0));
                pending_.erase (it);
                break;
            }
        }

        out.push_back (channelEvent (at, part.output, (uint8_t) (0x90 | part.channel), (uint8_t) n.note, (uint8_t) std::clamp (n.velocity, 1, 127)));
        pending_.push_back ({ at + std::max (n.durBeats, 1e-6), part.output, part.channel, n.note });
    }

    void Sequencer::dueUntil (double beat, bool inclusive, std::vector<MidiEvent>& out)
    {
        // Clock ticks and note ends before `beat` (or at it too, with `inclusive`), in time order;
        // a tick goes first when they fall together.
        constexpr double never = 1e300;

        for (;;)
        {
            const double nextTick = clock_ ? (double) ticks_ / kClockPerBeat : never;
            auto first = std::min_element (pending_.begin(), pending_.end(), [] (const Off& x, const Off& y) { return x.beat < y.beat; });
            const double nextEnd = first == pending_.end() ? never : first->beat;

            if ((inclusive ? nextTick <= beat : nextTick < beat) && nextTick <= nextEnd)
            {
                out.push_back (systemEvent (nextTick, 0xF8));
                ++ticks_;
                continue;
            }

            if (inclusive ? nextEnd <= beat : nextEnd < beat)
            {
                out.push_back (channelEvent (first->beat, first->output, (uint8_t) (0x80 | first->channel), (uint8_t) first->note, 0));
                pending_.erase (first);
                continue;
            }

            break;
        }
    }

    void Sequencer::render (double beats, std::vector<MidiEvent>& out)
    {
        if (! playing_ || ! (beats > 0.0))
            return;

        double remaining = beats;

        // One pass per stretch of the loop: from where it is to the end of the time, or to the
        // loop's end, whichever comes first.
        while (remaining > 0.0)
        {
            const double from = loopPos_;
            const double to = std::min (from + remaining, loopBeats_);
            const double base = elapsed_ - from;     // elapsed time at loop position 0 of this pass

            // A rest of time too small to move the position (rounding) is only counted.
            if (! (to > from))
            {
                elapsed_ += remaining;
                break;
            }

            // The starts of every track in this stretch, in time order (tracks in their order at a tie).
            struct Start { double beat; const Part* part; const Note* note; };
            std::vector<Start> starts;

            for (const auto& part : parts_)
            {
                if (part.muted)
                    continue;

                for (const auto& n : part.notes)
                {
                    if (n.startBeat < from)
                        continue;

                    if (n.startBeat >= to)
                        break;

                    starts.push_back ({ n.startBeat, &part, &n });
                }
            }

            std::stable_sort (starts.begin(), starts.end(), [] (const Start& a, const Start& b) { return a.beat < b.beat; });

            // Clock ticks and the ends up to each start come before it.
            for (const auto& s : starts)
            {
                const double at = base + s.beat;
                dueUntil (at, true, out);
                noteOn (at, *s.part, *s.note, out);
            }

            elapsed_ = base + to;
            remaining -= to - from;
            loopPos_ = to >= loopBeats_ ? 0.0 : to;
        }

        dueUntil (elapsed_, false, out);
    }
}
