// Tests for the project: reading what the web app saves, writing it back without losing anything,
// and the defaults and repairs of the web app's loader.

#include <string>

#include "minitest.h"
#include "project.h"

using namespace voltaseq;

namespace
{
    // What the web app's saveProject() writes (JSON.stringify (project, null, 2)), with a TD-3
    // track that has an instrument's settings and a script.
    const char* const kWebProject = R"({
  "app": "voltaseq",
  "version": 2,
  "bpm": 132,
  "loopBars": 2,
  "quantize": 0.25,
  "activeId": 2,
  "tracks": [
    {
      "id": 1,
      "name": "Bass",
      "color": "#b7ed82",
      "channel": 1,
      "instrument": "td3",
      "inst": {
        "steps": [
          {
            "note": 36,
            "accent": true
          }
        ],
        "mode": "voltaseq"
      },
      "view": "notes",
      "velocity": 100,
      "muted": false,
      "inputId": null,
      "outputId": "output-3",
      "script": {
        "code": "function process(notes) { return notes; }",
        "values": {},
        "live": true
      },
      "notes": [
        {
          "note": 36,
          "velocity": 127,
          "startBeat": 0,
          "durBeats": 0.25
        },
        {
          "note": 48,
          "velocity": 90,
          "startBeat": 1.5,
          "durBeats": 0.5
        }
      ]
    },
    {
      "id": 2,
      "name": "Keys",
      "color": "#7dc9dd",
      "channel": 0,
      "instrument": "midi",
      "inst": {},
      "view": null,
      "velocity": 80,
      "muted": true,
      "inputId": null,
      "outputId": null,
      "script": null,
      "notes": []
    }
  ]
})";

    Project load (const std::string& text)
    {
        Json j;
        std::string error;
        EXPECT (Json::parse (text, j, &error));
        Project p;
        EXPECT (fromJson (j, p, error));
        return p;
    }
}

KTEST (Project, a_web_project_is_read)
{
    const Project p = load (kWebProject);
    EXPECT_NEAR (p.bpm, 132.0, 1e-9);
    EXPECT_EQ (p.loopBars, 2);
    EXPECT_NEAR (p.quantize, 0.25, 1e-9);
    EXPECT_EQ (p.activeId, 2);
    EXPECT_EQ ((int) p.tracks.size(), 2);

    const Track& bass = p.tracks[0];
    EXPECT (bass.name == "Bass" && bass.instrument == "td3");
    EXPECT_EQ (bass.channel, 1);
    EXPECT_EQ ((int) bass.notes.size(), 2);
    EXPECT (bass.notes.size() == 2 && bass.notes[1].note == 48 && bass.notes[1].velocity == 90);
    EXPECT_NEAR (bass.notes[1].startBeat, 1.5, 1e-9);
    EXPECT (bass.extra["inst"]["mode"].asString() == "voltaseq");
    EXPECT (bass.extra["script"]["live"].asBool());
    EXPECT (bass.extra["outputId"].asString() == "output-3");

    EXPECT (p.tracks[1].muted);
    EXPECT_EQ (p.tracks[1].velocity, 80);
}

KTEST (Project, writing_it_back_gives_the_web_apps_own_text)
{
    // Read and written again, the file is the one the web app wrote, byte for byte.
    const Project p = load (kWebProject);
    EXPECT_TEXT (toJson (p).dump (2), std::string (kWebProject));
}

KTEST (Project, the_handhelds_own_output_is_kept_and_unknown_keys_survive)
{
    Project p = load (kWebProject);
    p.tracks[0].output = "Behringer TD-3";
    p.extra.set ("futureThing", 42);

    const Project again = load (toJson (p).dump (2));
    EXPECT (again.tracks[0].output == "Behringer TD-3");
    EXPECT_EQ (again.extra["futureThing"].asInt(), 42);
    EXPECT (toJson (again).dump() == toJson (p).dump());
}

KTEST (Project, the_zip_round_trip_keeps_everything)
{
    const Project p = load (kWebProject);
    const auto archive = saveZip (p);
    Project q;
    std::string error;
    EXPECT (loadZip (archive, q, error));
    EXPECT (toJson (q).dump() == toJson (p).dump());

    zip::Bytes data;
    EXPECT (zip::readFile (archive, "project.json", data, error));
    EXPECT (std::string (data.begin(), data.end()) == std::string (kWebProject));
}

KTEST (Project, missing_fields_get_the_web_apps_defaults)
{
    const Project p = load (R"({"tracks":[{"notes":[{"note":60,"startBeat":1}]},{"id":7,"channel":3}]})");
    EXPECT_NEAR (p.bpm, 120.0, 1e-9);
    EXPECT_EQ (p.loopBars, 4);
    EXPECT_NEAR (p.quantize, 0.25, 1e-9);
    EXPECT_EQ ((int) p.tracks.size(), 2);
    EXPECT (p.tracks[0].instrument == "midi");
    EXPECT_EQ (p.tracks[0].velocity, 100);
    EXPECT_EQ (p.tracks[0].notes[0].velocity, 100);
    EXPECT_NEAR (p.tracks[0].notes[0].durBeats, 0.25, 1e-9);
    EXPECT (p.tracks[1].name == "Track 7");
    EXPECT_EQ (p.tracks[1].channel, 3);
    EXPECT_EQ (p.activeId, p.tracks[0].id);          // no activeId: the first track

    // quantize 0 is "off", not "missing"
    EXPECT_NEAR (load (R"({"quantize":0,"tracks":[]})").quantize, 0.0, 1e-9);

    // no tracks at all: one empty track, as the web app makes
    const Project empty = load (R"({"app":"voltaseq","version":2})");
    EXPECT_EQ ((int) empty.tracks.size(), 1);
}

KTEST (Project, odd_values_are_made_sensible)
{
    const Project p = load (R"({"bpm":5000,"loopBars":1,"tracks":[{"id":1,"channel":40,"notes":[
        {"note":200,"velocity":0,"startBeat":-2,"durBeats":-1},
        {"note":60,"velocity":100,"startBeat":3.5,"durBeats":4},
        {"note":61,"velocity":100,"startBeat":9,"durBeats":1},
        {"note":"x","startBeat":0}]}]})");
    EXPECT_NEAR (p.bpm, 300.0, 1e-9);
    EXPECT_EQ (p.tracks[0].channel, 15);
    EXPECT_EQ ((int) p.tracks[0].notes.size(), 2);                 // past the loop: dropped; not a number: skipped
    EXPECT_EQ (p.tracks[0].notes[0].note, 127);
    EXPECT_EQ (p.tracks[0].notes[0].velocity, 1);
    EXPECT_NEAR (p.tracks[0].notes[0].startBeat, 0.0, 1e-9);
    EXPECT_NEAR (p.tracks[0].notes[0].durBeats, 0.25, 1e-9);
    EXPECT_NEAR (p.tracks[0].notes[1].durBeats, 0.5, 1e-9);        // cut at the loop's end
}

KTEST (Project, something_else_is_refused)
{
    Project p;
    std::string error;
    Json j;
    EXPECT (Json::parse (R"({"app":"kerf"})", j, nullptr));
    EXPECT (! fromJson (j, p, error));
    EXPECT (error.find ("not a VoltaSeq project") != std::string::npos);
    EXPECT (! fromJson (Json (3), p, error));

    std::vector<zip::Entry> other (1);
    other[0].name = "readme.txt";
    EXPECT (! loadZip (zip::write (other), p, error));
    EXPECT (error.find ("project.json") != std::string::npos);

    other[0].name = "project.json";
    other[0].data = { '{', 'x' };
    EXPECT (! loadZip (zip::write (other), p, error));
    EXPECT (error.find ("cannot be read") != std::string::npos);
}

KTEST (Project, a_new_project_has_one_track)
{
    const Project p = newProject();
    EXPECT_EQ ((int) p.tracks.size(), 1);
    EXPECT_EQ (p.activeId, 1);
    EXPECT_EQ (p.nextTrackId(), 2);
    EXPECT (toJson (p).dump().find ("\"inst\":{}") != std::string::npos);
}
