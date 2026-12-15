#include "project.h"

#include <algorithm>
#include <cmath>

namespace voltaseq
{
    namespace
    {
        // The keys this program reads and writes itself; everything else of a track or of the
        // project goes to `extra` and back out unchanged.
        const char* const kTrackKeys[] = { "id", "name", "color", "channel", "instrument", "velocity", "muted", "notes", "handheldOutput" };
        const char* const kProjectKeys[] = { "app", "version", "bpm", "loopBars", "quantize", "activeId", "tracks" };

        template <size_t N>
        bool known (const char* const (&keys)[N], const std::string& key)
        {
            for (const char* k : keys)
                if (key == k)
                    return true;

            return false;
        }

        // `value || fallback`, as the web app's loader reads most fields.
        double orNumber (const Json& v, double fallback)
        {
            return v.truthy() && v.isNumber() ? v.asNumber() : fallback;
        }
    }

    const std::vector<std::string>& trackColors()
    {
        static const std::vector<std::string> colors { "#b7ed82", "#7dc9dd", "#c0a0e9", "#e9bb6c", "#ef9da7", "#8fb3ed", "#7ed6b1", "#d9ab85" };
        return colors;
    }

    Track* Project::track (int id) noexcept
    {
        for (auto& t : tracks)
            if (t.id == id)
                return &t;

        return nullptr;
    }

    const Track* Project::track (int id) const noexcept
    {
        for (const auto& t : tracks)
            if (t.id == id)
                return &t;

        return nullptr;
    }

    int Project::nextTrackId() const noexcept
    {
        int id = 0;

        for (const auto& t : tracks)
            id = std::max (id, t.id);

        return id + 1;
    }

    Track newTrack (int id, const std::string& color)
    {
        Track t;
        t.id = id;
        t.name = "Track " + std::to_string (id);
        t.color = color;
        t.extra.set ("inst", Json::object());
        return t;
    }

    Project newProject()
    {
        Project p;
        p.tracks.push_back (newTrack (1, trackColors().front()));
        p.activeId = 1;
        return p;
    }

    void tidy (Project& p)
    {
        if (! std::isfinite (p.bpm) || p.bpm <= 0)
            p.bpm = 120.0;

        p.bpm = std::clamp (p.bpm, 20.0, 300.0);
        p.loopBars = std::clamp (p.loopBars, 1, kMaxBars);

        if (! std::isfinite (p.quantize) || p.quantize < 0)
            p.quantize = 0.25;

        const double end = p.loopBeats();

        for (auto& t : p.tracks)
        {
            t.channel = std::clamp (t.channel, 0, 15);
            t.velocity = std::clamp (t.velocity, 1, 127);

            for (auto& n : t.notes)
            {
                n.note = std::clamp (n.note, 0, 127);
                n.velocity = std::clamp (n.velocity, 1, 127);

                if (! std::isfinite (n.startBeat) || n.startBeat < 0) n.startBeat = 0;
                if (! std::isfinite (n.durBeats) || n.durBeats <= 0) n.durBeats = 0.25;
            }

            // What starts past the loop is dropped and what runs past it is cut, as when the web
            // app shortens a loop.
            t.notes.erase (std::remove_if (t.notes.begin(), t.notes.end(), [&] (const Note& n) { return n.startBeat >= end; }), t.notes.end());

            for (auto& n : t.notes)
                if (n.endBeat() > end)
                    n.durBeats = end - n.startBeat;
        }

        if (p.tracks.empty())
            p.tracks.push_back (newTrack (1, trackColors().front()));

        if (p.track (p.activeId) == nullptr)
            p.activeId = p.tracks.front().id;
    }

    Json toJson (const Project& p)
    {
        Json j = Json::object();
        j.set ("app", "voltaseq");
        j.set ("version", 2);
        j.set ("bpm", p.bpm);
        j.set ("loopBars", p.loopBars);
        j.set ("quantize", p.quantize);
        j.set ("activeId", p.activeId);

        Json tracks = Json::array();

        for (const auto& t : p.tracks)
        {
            // The web app's order of keys, so that a file saved here reads the same.
            Json o = Json::object();
            o.set ("id", t.id);
            o.set ("name", t.name);
            o.set ("color", t.color);
            o.set ("channel", t.channel);
            o.set ("instrument", t.instrument);

            for (const char* key : { "inst", "view" })
                o.set (key, t.extra.has (key) ? t.extra[key] : (std::string (key) == "inst" ? Json::object() : Json()));

            o.set ("velocity", t.velocity);
            o.set ("muted", t.muted);

            for (const char* key : { "inputId", "outputId", "script" })
                o.set (key, t.extra[key]);

            for (const auto& m : t.extra.members())
                if (! o.has (m.first))
                    o.set (m.first, m.second);

            if (! t.output.empty())
                o.set ("handheldOutput", t.output);

            Json notes = Json::array();

            for (const auto& n : t.notes)
            {
                Json nj = Json::object();
                nj.set ("note", n.note);
                nj.set ("velocity", n.velocity);
                nj.set ("startBeat", n.startBeat);
                nj.set ("durBeats", n.durBeats);
                notes.push (std::move (nj));
            }

            o.set ("notes", std::move (notes));
            tracks.push (std::move (o));
        }

        j.set ("tracks", std::move (tracks));

        for (const auto& m : p.extra.members())
            if (! j.has (m.first))
                j.set (m.first, m.second);

        return j;
    }

    bool fromJson (const Json& j, Project& out, std::string& error)
    {
        if (! j.isObject())
        {
            error = "project.json does not hold a project";
            return false;
        }

        if (j.has ("app") && j["app"].asString() != "voltaseq")
        {
            error = "this is not a VoltaSeq project (app: \"" + j["app"].asString() + "\")";
            return false;
        }

        Project p;
        p.bpm = orNumber (j["bpm"], 120.0);
        p.loopBars = std::max (1, (int) std::lround (orNumber (j["loopBars"], 4.0)));
        p.quantize = j["quantize"].isNumber() ? j["quantize"].asNumber() : 0.25;
        p.activeId = j["activeId"].asInt (0);

        for (const auto& m : j.members())
            if (! known (kProjectKeys, m.first))
                p.extra.set (m.first, m.second);

        int colour = 0;

        for (const auto& tj : j["tracks"].items())
        {
            if (! tj.isObject())
                continue;

            Track t;
            t.id = tj["id"].asInt (p.nextTrackId());
            t.instrument = tj["instrument"].truthy() ? tj["instrument"].asString ("midi") : "midi";
            t.name = tj["name"].truthy() ? tj["name"].asString ("Track " + std::to_string (t.id)) : "Track " + std::to_string (t.id);
            t.color = tj["color"].truthy() ? tj["color"].asString (trackColors()[0]) : trackColors()[(size_t) colour % trackColors().size()];
            ++colour;
            t.channel = (int) std::lround (orNumber (tj["channel"], 0.0));
            t.velocity = (int) std::lround (orNumber (tj["velocity"], 100.0));
            t.muted = tj["muted"].truthy();
            t.output = tj["handheldOutput"].asString();
            t.extra = Json::object();

            for (const auto& m : tj.members())
                if (! known (kTrackKeys, m.first))
                    t.extra.set (m.first, m.second);

            for (const auto& nj : tj["notes"].items())
            {
                if (! nj.isObject() || ! nj["note"].isNumber() || ! nj["startBeat"].isNumber())
                    continue;

                Note n;
                n.note = nj["note"].asInt (60);
                n.velocity = nj["velocity"].asInt (100);
                n.startBeat = nj["startBeat"].asNumber();
                n.durBeats = nj["durBeats"].asNumber (0.25);
                t.notes.push_back (n);
            }

            p.tracks.push_back (std::move (t));
        }

        tidy (p);
        out = std::move (p);
        return true;
    }

    zip::Bytes saveZip (const Project& p)
    {
        const std::string text = toJson (p).dump (2);
        std::vector<zip::Entry> entries (1);
        entries[0].name = "project.json";
        entries[0].data.assign (text.begin(), text.end());
        return zip::write (entries);
    }

    bool loadZip (const zip::Bytes& archive, Project& out, std::string& error)
    {
        zip::Bytes data;

        if (! zip::readFile (archive, "project.json", data, error))
        {
            if (error == "'project.json' is not in the zip")
                error = "this is not a VoltaSeq project: project.json is not in the zip";

            return false;
        }

        Json j;
        std::string why;

        if (! Json::parse (std::string (data.begin(), data.end()), j, &why))
        {
            error = "project.json cannot be read: " + why;
            return false;
        }

        return fromJson (j, out, error);
    }
}
