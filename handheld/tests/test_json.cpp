// Tests for the JSON value: parsing, writing in JSON.stringify's layout, and the fallbacks.

#include <string>

#include "json.h"
#include "minitest.h"

using voltaseq::Json;

namespace
{
    Json parse (const std::string& text)
    {
        Json j;
        std::string error;
        EXPECT (Json::parse (text, j, &error));
        return j;
    }

    bool fails (const std::string& text)
    {
        Json j;
        std::string error;
        return ! Json::parse (text, j, &error) && ! error.empty();
    }
}

KTEST (Json, scalars_and_containers_are_read)
{
    EXPECT (parse ("null").isNull());
    EXPECT (parse ("true").asBool());
    EXPECT (! parse ("false").asBool (true));
    EXPECT_NEAR (parse ("-12.5e1").asNumber(), -125.0, 1e-12);
    EXPECT_NEAR (parse ("0.25").asNumber(), 0.25, 1e-12);
    EXPECT (parse ("\"hi\"").asString() == "hi");

    const Json j = parse (" { \"a\" : [1, 2, {\"b\": null}], \"c\": \"x\" } ");
    EXPECT_EQ ((int) j["a"].items().size(), 3);
    EXPECT (j["a"].items()[2]["b"].isNull());
    EXPECT (j["c"].asString() == "x");
    EXPECT (j["missing"].isNull());
    EXPECT (j["missing"]["deeper"].isNull());
}

KTEST (Json, escapes_and_unicode_come_out_as_utf8)
{
    EXPECT (parse ("\"a\\\"b\\\\c\\/d\\n\\t\"").asString() == "a\"b\\c/d\n\t");
    EXPECT (parse ("\"\\u00e7\\u00e3o\"").asString() == "\xc3\xa7\xc3\xa3o");        // "ção"
    EXPECT (parse ("\"\\ud83c\\udfb9\"").asString() == "\xf0\x9f\x8e\xb9");          // a surrogate pair: U+1F3B9
    EXPECT (parse ("\"\\ud83c\"").asString() == "\xef\xbf\xbd");                     // a lone half: U+FFFD
    EXPECT (parse ("\"Gravação\"").asString() == "Gravação");                        // raw UTF-8 passes through
}

KTEST (Json, broken_text_is_refused_with_a_reason)
{
    EXPECT (fails (""));
    EXPECT (fails ("{"));
    EXPECT (fails ("[1,]"));
    EXPECT (fails ("{\"a\" 1}"));
    EXPECT (fails ("\"open"));
    EXPECT (fails ("01"));
    EXPECT (fails ("1."));
    EXPECT (fails ("nul"));
    EXPECT (fails ("[1] 2"));
    EXPECT (fails ("\"a\nb\""));
    EXPECT (fails (std::string (1000, '[')));                 // nested too deeply, not a crash
}

KTEST (Json, objects_keep_their_order_and_a_repeated_key_keeps_the_last_value)
{
    const Json j = parse ("{\"z\":1,\"a\":2,\"m\":3,\"a\":4}");
    EXPECT_EQ ((int) j.members().size(), 3);
    EXPECT (j.members()[0].first == "z" && j.members()[1].first == "a" && j.members()[2].first == "m");
    EXPECT_EQ (j["a"].asInt(), 4);
}

KTEST (Json, writing_matches_json_stringify)
{
    Json j = Json::object();
    j.set ("app", "voltaseq");
    j.set ("version", 2);
    j.set ("bpm", 128.5);
    j.set ("quantize", 0.25);
    j.set ("big", 1e21);
    j.set ("empty", Json::array());
    j.set ("obj", Json::object());
    Json list = Json::array();
    list.push (1);
    list.push (Json());
    list.push ("q\"uote");
    j.set ("list", list);

    EXPECT (j.dump() == "{\"app\":\"voltaseq\",\"version\":2,\"bpm\":128.5,\"quantize\":0.25,\"big\":1e+21,\"empty\":[],\"obj\":{},\"list\":[1,null,\"q\\\"uote\"]}");

    const std::string pretty = j.dump (2);
    EXPECT (pretty.find ("{\n  \"app\": \"voltaseq\",\n  \"version\": 2,") == 0);
    EXPECT (pretty.find ("\"list\": [\n    1,\n    null,\n    \"q\\\"uote\"\n  ]\n}") != std::string::npos);
}

KTEST (Json, what_is_written_reads_back_the_same)
{
    const std::string text = "{\"a\":[0.1,-3,1e-7,{\"b\":\"\\u0001x\\u00ff\"}],\"t\":true,\"n\":null}";
    const Json j = parse (text);
    EXPECT (parse (j.dump()) == j);
    EXPECT (parse (j.dump (2)) == j);
    EXPECT (j.dump().find ("\\u0001") != std::string::npos);  // a control character stays escaped
}

KTEST (Json, wrong_types_give_the_fallback)
{
    const Json j = parse ("{\"s\":\"5\",\"n\":7.6,\"z\":0,\"e\":\"\",\"o\":{}}");
    EXPECT_EQ (j["s"].asInt (3), 3);
    EXPECT_EQ (j["n"].asInt(), 8);
    EXPECT (j["n"].asString().empty());
    EXPECT (j["n"].asString ("fallback") == "fallback");
    EXPECT (! j["z"].truthy());
    EXPECT (! j["e"].truthy());
    EXPECT (j["o"].truthy());
    EXPECT (j["s"].items().empty());
}
