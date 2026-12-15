#include "zip.h"

#include <array>

namespace voltaseq::zip
{
    namespace
    {
        constexpr uint32_t kLocalHeader = 0x04034b50;
        constexpr uint32_t kCentralHeader = 0x02014b50;
        constexpr uint32_t kEndOfCentral = 0x06054b50;

        const std::array<uint32_t, 256>& crcTable()
        {
            static const auto table = []
            {
                std::array<uint32_t, 256> t {};

                for (uint32_t i = 0; i < 256; ++i)
                {
                    uint32_t c = i;

                    for (int k = 0; k < 8; ++k)
                        c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;

                    t[i] = c;
                }

                return t;
            }();

            return table;
        }

        uint16_t u16 (const Bytes& b, size_t at) { return (uint16_t) (b[at] | (b[at + 1] << 8)); }
        uint32_t u32 (const Bytes& b, size_t at) { return (uint32_t) b[at] | ((uint32_t) b[at + 1] << 8) | ((uint32_t) b[at + 2] << 16) | ((uint32_t) b[at + 3] << 24); }

        void put16 (Bytes& b, uint32_t v) { b.push_back ((uint8_t) v); b.push_back ((uint8_t) (v >> 8)); }
        void put32 (Bytes& b, uint32_t v) { put16 (b, v & 0xFFFF); put16 (b, v >> 16); }

        struct Central
        {
            std::string name;
            uint16_t method = 0;
            uint16_t flags = 0;
            uint32_t crc = 0;
            uint32_t packedSize = 0;
            uint32_t size = 0;
            uint32_t localOffset = 0;
        };

        bool directory (const Bytes& a, std::vector<Central>& out, std::string& error)
        {
            if (a.size() < 22)
            {
                error = "not a zip file (too short)";
                return false;
            }

            // The end record is at the end, after a comment of at most 65535 bytes.
            size_t end = std::string::npos;
            const size_t lowest = a.size() > 22 + 65535 ? a.size() - 22 - 65535 : 0;

            for (size_t at = a.size() - 22 + 1; at-- > lowest;)
            {
                if (u32 (a, at) == kEndOfCentral)
                {
                    end = at;
                    break;
                }
            }

            if (end == std::string::npos)
            {
                error = "not a zip file (no end record)";
                return false;
            }

            const uint16_t count = u16 (a, end + 10);
            const uint32_t dirSize = u32 (a, end + 12);
            const uint32_t dirOffset = u32 (a, end + 16);

            if (count == 0xFFFF || dirOffset == 0xFFFFFFFFu)
            {
                error = "the zip uses the 64-bit format, which is not supported";
                return false;
            }

            if ((uint64_t) dirOffset + dirSize > end)
            {
                error = "the zip's directory is damaged";
                return false;
            }

            size_t at = dirOffset;

            for (int i = 0; i < count; ++i)
            {
                if (at + 46 > end || u32 (a, at) != kCentralHeader)
                {
                    error = "the zip's directory is damaged";
                    return false;
                }

                Central c;
                c.flags = u16 (a, at + 8);
                c.method = u16 (a, at + 10);
                c.crc = u32 (a, at + 16);
                c.packedSize = u32 (a, at + 20);
                c.size = u32 (a, at + 24);
                const uint16_t nameLength = u16 (a, at + 28);
                const uint16_t extraLength = u16 (a, at + 30);
                const uint16_t commentLength = u16 (a, at + 32);
                c.localOffset = u32 (a, at + 42);

                if (at + 46 + nameLength > end)
                {
                    error = "the zip's directory is damaged";
                    return false;
                }

                c.name.assign (reinterpret_cast<const char*> (a.data() + at + 46), nameLength);
                out.push_back (std::move (c));
                at += 46 + (size_t) nameLength + extraLength + commentLength;
            }

            return true;
        }

        bool extract (const Bytes& a, const Central& c, Bytes& out, std::string& error)
        {
            if (c.flags & 1)
            {
                error = "'" + c.name + "' is encrypted";
                return false;
            }

            if (c.method != 0)
            {
                error = "'" + c.name + "' is compressed (method " + std::to_string (c.method) + "); only zips saved without compression can be opened";
                return false;
            }

            const size_t at = c.localOffset;

            if ((uint64_t) at + 30 > a.size() || u32 (a, at) != kLocalHeader)
            {
                error = "'" + c.name + "' cannot be found in the zip";
                return false;
            }

            const size_t start = at + 30 + u16 (a, at + 26) + u16 (a, at + 28);

            if (c.packedSize != c.size || (uint64_t) start + c.size > a.size())
            {
                error = "'" + c.name + "' is damaged";
                return false;
            }

            out.assign (a.begin() + (std::ptrdiff_t) start, a.begin() + (std::ptrdiff_t) (start + c.size));

            if (crc32 (out.data(), out.size()) != c.crc)
            {
                error = "'" + c.name + "' is damaged (wrong checksum)";
                return false;
            }

            return true;
        }
    }

    uint32_t crc32 (const uint8_t* data, size_t size, uint32_t crc) noexcept
    {
        const auto& table = crcTable();
        crc = ~crc;

        for (size_t i = 0; i < size; ++i)
            crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);

        return ~crc;
    }

    bool read (const Bytes& archive, std::vector<Entry>& out, std::string& error)
    {
        std::vector<Central> dir;

        if (! directory (archive, dir, error))
            return false;

        std::vector<Entry> result;

        for (const auto& c : dir)
        {
            if (! c.name.empty() && c.name.back() == '/')
                continue;

            Entry e;
            e.name = c.name;

            if (! extract (archive, c, e.data, error))
                return false;

            result.push_back (std::move (e));
        }

        out = std::move (result);
        return true;
    }

    bool readFile (const Bytes& archive, const std::string& name, Bytes& out, std::string& error)
    {
        std::vector<Central> dir;

        if (! directory (archive, dir, error))
            return false;

        for (const auto& c : dir)
            if (c.name == name)
                return extract (archive, c, out, error);

        error = "'" + name + "' is not in the zip";
        return false;
    }

    Bytes write (const std::vector<Entry>& entries, uint16_t dosTime, uint16_t dosDate)
    {
        Bytes out, dir;

        for (const auto& e : entries)
        {
            const uint32_t offset = (uint32_t) out.size();
            const uint32_t crc = crc32 (e.data.data(), e.data.size());
            const uint32_t size = (uint32_t) e.data.size();

            // A name with characters beyond ASCII is marked as UTF-8 (flag bit 11).
            bool utf8 = false;

            for (const char ch : e.name)
                utf8 = utf8 || (unsigned char) ch >= 0x80;

            const uint16_t flags = utf8 ? 0x0800 : 0;

            put32 (out, kLocalHeader);
            put16 (out, 10);                 // version needed: 1.0
            put16 (out, flags);
            put16 (out, 0);                  // stored
            put16 (out, dosTime);
            put16 (out, dosDate);
            put32 (out, crc);
            put32 (out, size);
            put32 (out, size);
            put16 (out, (uint32_t) e.name.size());
            put16 (out, 0);
            out.insert (out.end(), e.name.begin(), e.name.end());
            out.insert (out.end(), e.data.begin(), e.data.end());

            put32 (dir, kCentralHeader);
            put16 (dir, 20);                 // made by: MS-DOS, 2.0
            put16 (dir, 10);
            put16 (dir, flags);
            put16 (dir, 0);
            put16 (dir, dosTime);
            put16 (dir, dosDate);
            put32 (dir, crc);
            put32 (dir, size);
            put32 (dir, size);
            put16 (dir, (uint32_t) e.name.size());
            put16 (dir, 0);                  // extra
            put16 (dir, 0);                  // comment
            put16 (dir, 0);                  // disk
            put16 (dir, 0);                  // internal attributes
            put32 (dir, 0);                  // external attributes
            put32 (dir, offset);
            dir.insert (dir.end(), e.name.begin(), e.name.end());
        }

        const uint32_t dirOffset = (uint32_t) out.size();
        out.insert (out.end(), dir.begin(), dir.end());

        put32 (out, kEndOfCentral);
        put16 (out, 0);
        put16 (out, 0);
        put16 (out, (uint32_t) entries.size());
        put16 (out, (uint32_t) entries.size());
        put32 (out, (uint32_t) dir.size());
        put32 (out, dirOffset);
        put16 (out, 0);
        return out;
    }
}
