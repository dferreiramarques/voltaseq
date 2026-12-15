#pragma once

// Just enough of the zip format for VoltaSeq's project files.
//
// The web app saves projects with JSZip's default settings, which store the files without
// compression. So this reads stored entries (and says so plainly when an entry is compressed),
// and writes stored entries. No library needed.

#include <cstdint>
#include <string>
#include <vector>

namespace voltaseq::zip
{
    using Bytes = std::vector<uint8_t>;

    struct Entry
    {
        std::string name;
        Bytes data;
    };

    uint32_t crc32 (const uint8_t* data, size_t size, uint32_t crc = 0) noexcept;

    // Reads every file of the archive. On failure returns false and says why in `error`
    // ("the zip is compressed", "not a zip file", ...). Folders are skipped.
    bool read (const Bytes& archive, std::vector<Entry>& out, std::string& error);

    // The data of one file of the archive, by name. False, with the reason, when it is missing.
    bool readFile (const Bytes& archive, const std::string& name, Bytes& out, std::string& error);

    // Writes the entries without compression. `dosTime` / `dosDate` are the MS-DOS time stamp of
    // every entry (0 / 0x21 = 1980-01-01, which keeps the output the same from run to run).
    Bytes write (const std::vector<Entry>& entries, uint16_t dosTime = 0, uint16_t dosDate = 0x21);
}
