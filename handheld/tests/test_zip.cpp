// Tests for the stored-only zip reader and writer.

#include <string>
#include <vector>

#include "minitest.h"
#include "zip.h"

using namespace voltaseq;

namespace
{
    zip::Bytes bytes (const std::string& s) { return zip::Bytes (s.begin(), s.end()); }
}

KTEST (Zip, the_checksum_is_the_standard_crc32)
{
    const auto b = bytes ("123456789");
    EXPECT_EQ ((double) zip::crc32 (b.data(), b.size()), (double) 0xCBF43926u);
    EXPECT_EQ ((double) zip::crc32 (nullptr, 0), 0.0);
}

KTEST (Zip, what_is_written_is_read_back)
{
    std::vector<zip::Entry> in (3);
    in[0].name = "project.json";
    in[0].data = bytes ("{\"app\":\"voltaseq\"}");
    in[1].name = "samples/kick.wav";
    in[1].data = zip::Bytes (1000, 7);
    in[2].name = "Gravação.txt";
    in[2].data = {};

    const auto archive = zip::write (in);
    std::vector<zip::Entry> out;
    std::string error;
    EXPECT (zip::read (archive, out, error));
    EXPECT_EQ ((int) out.size(), 3);

    for (size_t i = 0; i < out.size() && i < in.size(); ++i)
    {
        EXPECT (out[i].name == in[i].name);
        EXPECT (out[i].data == in[i].data);
    }

    zip::Bytes one;
    EXPECT (zip::readFile (archive, "samples/kick.wav", one, error));
    EXPECT_EQ ((int) one.size(), 1000);
    EXPECT (! zip::readFile (archive, "nothing", one, error));
    EXPECT (error.find ("not in the zip") != std::string::npos);

    // The same entries give the same bytes (no time stamp from the clock).
    EXPECT (zip::write (in) == archive);
}

KTEST (Zip, a_zip_comment_and_a_folder_entry_are_fine)
{
    std::vector<zip::Entry> in (2);
    in[0].name = "folder/";
    in[1].name = "folder/a.txt";
    in[1].data = bytes ("a");
    auto archive = zip::write (in);

    // Give the archive a comment: the end record says how long it is.
    const std::string comment = "made by hand";
    archive[archive.size() - 2] = (uint8_t) comment.size();
    archive.insert (archive.end(), comment.begin(), comment.end());

    std::vector<zip::Entry> out;
    std::string error;
    EXPECT (zip::read (archive, out, error));
    EXPECT_EQ ((int) out.size(), 1);
    EXPECT (! out.empty() && out[0].name == "folder/a.txt");
}

KTEST (Zip, compressed_damaged_and_foreign_files_are_refused_with_a_reason)
{
    std::vector<zip::Entry> in (1);
    in[0].name = "project.json";
    in[0].data = bytes ("{}");
    const auto good = zip::write (in);
    std::vector<zip::Entry> out;
    std::string error;

    // compression method 8 (deflate) in both headers
    auto deflated = good;
    deflated[8] = 8;
    const size_t central = good.size() - 22 - 46 - in[0].name.size();
    deflated[central + 10] = 8;
    EXPECT (! zip::read (deflated, out, error));
    EXPECT (error.find ("compressed") != std::string::npos);

    auto damaged = good;
    damaged[30 + in[0].name.size()] ^= 1;     // a byte of the data
    EXPECT (! zip::read (damaged, out, error));
    EXPECT (error.find ("checksum") != std::string::npos);

    EXPECT (! zip::read (bytes ("PK"), out, error));
    EXPECT (! zip::read (bytes (std::string (100, 'x')), out, error));
    EXPECT (error.find ("not a zip") != std::string::npos);

    // Cut anywhere: refused, never a crash.
    for (size_t n = 0; n < good.size(); ++n)
    {
        const zip::Bytes cut (good.begin(), good.begin() + (std::ptrdiff_t) n);
        EXPECT (! zip::read (cut, out, error));
    }
}
