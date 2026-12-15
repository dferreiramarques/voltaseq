#include "json.h"

#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace voltaseq
{
    namespace
    {
        const std::string kEmptyString;
        const Json::Array kEmptyArray;
        const Json::Object kEmptyObject;
        const Json kNull;

        // ------------------------------------------------------------------------------- parsing

        class Parser
        {
        public:
            explicit Parser (const std::string& text) : s_ (text) {}

            bool document (Json& out, std::string* error)
            {
                skipSpace();

                if (! value (out, 0))
                    return fail (error);

                skipSpace();

                if (at_ != s_.size())
                {
                    why_ = "unexpected text after the value";
                    return fail (error);
                }

                return true;
            }

        private:
            static constexpr int kMaxDepth = 256;

            bool fail (std::string* error) const
            {
                if (error != nullptr)
                    *error = why_ + " at byte " + std::to_string (at_);

                return false;
            }

            void skipSpace()
            {
                while (at_ < s_.size() && (s_[at_] == ' ' || s_[at_] == '\t' || s_[at_] == '\n' || s_[at_] == '\r'))
                    ++at_;
            }

            bool literal (const char* word)
            {
                const size_t n = std::strlen (word);

                if (s_.compare (at_, n, word) != 0)
                {
                    why_ = "unknown word";
                    return false;
                }

                at_ += n;
                return true;
            }

            bool value (Json& out, int depth)
            {
                if (depth > kMaxDepth)
                {
                    why_ = "nested too deeply";
                    return false;
                }

                if (at_ >= s_.size())
                {
                    why_ = "the text ends where a value was expected";
                    return false;
                }

                const char c = s_[at_];

                switch (c)
                {
                    case 'n': if (! literal ("null")) return false; out = Json(); return true;
                    case 't': if (! literal ("true")) return false; out = Json (true); return true;
                    case 'f': if (! literal ("false")) return false; out = Json (false); return true;
                    case '"': { std::string s; if (! string (s)) return false; out = Json (std::move (s)); return true; }
                    case '[': return array (out, depth);
                    case '{': return object (out, depth);
                    default:
                        if (c == '-' || (c >= '0' && c <= '9'))
                            return number (out);

                        why_ = "unexpected character";
                        return false;
                }
            }

            bool number (Json& out)
            {
                const size_t start = at_;

                if (s_[at_] == '-')
                    ++at_;

                auto digits = [&]
                {
                    const size_t from = at_;

                    while (at_ < s_.size() && s_[at_] >= '0' && s_[at_] <= '9')
                        ++at_;

                    return at_ > from;
                };

                if (at_ < s_.size() && s_[at_] == '0')
                    ++at_;
                else if (! digits())
                {
                    why_ = "a number without digits";
                    return false;
                }

                if (at_ < s_.size() && s_[at_] == '.')
                {
                    ++at_;

                    if (! digits())
                    {
                        why_ = "a number without digits after the point";
                        return false;
                    }
                }

                if (at_ < s_.size() && (s_[at_] == 'e' || s_[at_] == 'E'))
                {
                    ++at_;

                    if (at_ < s_.size() && (s_[at_] == '+' || s_[at_] == '-'))
                        ++at_;

                    if (! digits())
                    {
                        why_ = "a number without an exponent";
                        return false;
                    }
                }

                double v = 0.0;
                const auto result = std::from_chars (s_.data() + start, s_.data() + at_, v);

                if (result.ec != std::errc() && result.ec != std::errc::result_out_of_range)
                {
                    why_ = "a number that cannot be read";
                    return false;
                }

                out = Json (v);
                return true;
            }

            static void appendUtf8 (std::string& out, uint32_t cp)
            {
                if (cp < 0x80)
                {
                    out += (char) cp;
                }
                else if (cp < 0x800)
                {
                    out += (char) (0xC0 | (cp >> 6));
                    out += (char) (0x80 | (cp & 0x3F));
                }
                else if (cp < 0x10000)
                {
                    out += (char) (0xE0 | (cp >> 12));
                    out += (char) (0x80 | ((cp >> 6) & 0x3F));
                    out += (char) (0x80 | (cp & 0x3F));
                }
                else
                {
                    out += (char) (0xF0 | (cp >> 18));
                    out += (char) (0x80 | ((cp >> 12) & 0x3F));
                    out += (char) (0x80 | ((cp >> 6) & 0x3F));
                    out += (char) (0x80 | (cp & 0x3F));
                }
            }

            bool hex4 (uint32_t& out)
            {
                if (at_ + 4 > s_.size())
                {
                    why_ = "a \\u escape that is cut off";
                    return false;
                }

                out = 0;

                for (int i = 0; i < 4; ++i)
                {
                    const char c = s_[at_++];
                    out <<= 4;

                    if (c >= '0' && c <= '9') out |= (uint32_t) (c - '0');
                    else if (c >= 'a' && c <= 'f') out |= (uint32_t) (c - 'a' + 10);
                    else if (c >= 'A' && c <= 'F') out |= (uint32_t) (c - 'A' + 10);
                    else
                    {
                        why_ = "a \\u escape with a character that is not hexadecimal";
                        return false;
                    }
                }

                return true;
            }

            bool string (std::string& out)
            {
                ++at_; // the opening quote

                while (at_ < s_.size())
                {
                    const char c = s_[at_++];

                    if (c == '"')
                        return true;

                    if ((unsigned char) c < 0x20)
                    {
                        why_ = "a control character inside a string";
                        return false;
                    }

                    if (c != '\\')
                    {
                        out += c;
                        continue;
                    }

                    if (at_ >= s_.size())
                        break;

                    const char e = s_[at_++];

                    switch (e)
                    {
                        case '"': out += '"'; break;
                        case '\\': out += '\\'; break;
                        case '/': out += '/'; break;
                        case 'b': out += '\b'; break;
                        case 'f': out += '\f'; break;
                        case 'n': out += '\n'; break;
                        case 'r': out += '\r'; break;
                        case 't': out += '\t'; break;
                        case 'u':
                        {
                            uint32_t cp = 0;

                            if (! hex4 (cp))
                                return false;

                            // A surrogate pair is one character; a lone half becomes U+FFFD.
                            if (cp >= 0xD800 && cp <= 0xDBFF && at_ + 6 <= s_.size() && s_[at_] == '\\' && s_[at_ + 1] == 'u')
                            {
                                const size_t back = at_;
                                at_ += 2;
                                uint32_t low = 0;

                                if (! hex4 (low))
                                    return false;

                                if (low >= 0xDC00 && low <= 0xDFFF)
                                    cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                                else
                                {
                                    at_ = back;
                                    cp = 0xFFFD;
                                }
                            }
                            else if (cp >= 0xD800 && cp <= 0xDFFF)
                            {
                                cp = 0xFFFD;
                            }

                            appendUtf8 (out, cp);
                            break;
                        }
                        default:
                            why_ = "an unknown escape";
                            return false;
                    }
                }

                why_ = "a string that is not closed";
                return false;
            }

            bool array (Json& out, int depth)
            {
                ++at_;
                out = Json::array();
                skipSpace();

                if (at_ < s_.size() && s_[at_] == ']')
                {
                    ++at_;
                    return true;
                }

                for (;;)
                {
                    skipSpace();
                    Json item;

                    if (! value (item, depth + 1))
                        return false;

                    out.push (std::move (item));
                    skipSpace();

                    if (at_ < s_.size() && s_[at_] == ',') { ++at_; continue; }
                    if (at_ < s_.size() && s_[at_] == ']') { ++at_; return true; }

                    why_ = "expected , or ] in an array";
                    return false;
                }
            }

            bool object (Json& out, int depth)
            {
                ++at_;
                out = Json::object();
                skipSpace();

                if (at_ < s_.size() && s_[at_] == '}')
                {
                    ++at_;
                    return true;
                }

                for (;;)
                {
                    skipSpace();

                    if (at_ >= s_.size() || s_[at_] != '"')
                    {
                        why_ = "expected a key in an object";
                        return false;
                    }

                    std::string key;

                    if (! string (key))
                        return false;

                    skipSpace();

                    if (at_ >= s_.size() || s_[at_] != ':')
                    {
                        why_ = "expected : after a key";
                        return false;
                    }

                    ++at_;
                    skipSpace();
                    Json item;

                    if (! value (item, depth + 1))
                        return false;

                    out.set (key, std::move (item));   // a repeated key keeps the last value, as JSON.parse does
                    skipSpace();

                    if (at_ < s_.size() && s_[at_] == ',') { ++at_; continue; }
                    if (at_ < s_.size() && s_[at_] == '}') { ++at_; return true; }

                    why_ = "expected , or } in an object";
                    return false;
                }
            }

            const std::string& s_;
            size_t at_ = 0;
            std::string why_;
        };

        // ------------------------------------------------------------------------------- writing

        void writeString (std::string& out, const std::string& s)
        {
            out += '"';

            for (const char ch : s)
            {
                const auto c = (unsigned char) ch;

                switch (c)
                {
                    case '"': out += "\\\""; break;
                    case '\\': out += "\\\\"; break;
                    case '\b': out += "\\b"; break;
                    case '\f': out += "\\f"; break;
                    case '\n': out += "\\n"; break;
                    case '\r': out += "\\r"; break;
                    case '\t': out += "\\t"; break;
                    default:
                        if (c < 0x20)
                        {
                            char buf[8];
                            std::snprintf (buf, sizeof buf, "\\u%04x", c);
                            out += buf;
                        }
                        else
                        {
                            out += ch;
                        }
                }
            }

            out += '"';
        }

        void writeNumber (std::string& out, double v)
        {
            if (! std::isfinite (v))
            {
                out += "null";   // as JSON.stringify does
                return;
            }

            if (v == 0.0)
            {
                out += '0';      // also -0, as JavaScript writes it
                return;
            }

            char buf[32];
            const auto result = std::to_chars (buf, buf + sizeof buf, v);
            out.append (buf, result.ptr);
        }

        void newline (std::string& out, int indent, int depth)
        {
            if (indent <= 0)
                return;

            out += '\n';
            out.append ((size_t) (indent * depth), ' ');
        }
    }

    int Json::asInt (int fallback) const noexcept
    {
        if (! isNumber() || ! std::isfinite (number_))
            return fallback;

        if (number_ >= 2147483647.0) return 2147483647;
        if (number_ <= -2147483648.0) return -2147483647 - 1;
        return (int) std::lround (number_);
    }

    const std::string& Json::asString() const noexcept { return isString() ? string_ : kEmptyString; }

    bool Json::truthy() const noexcept
    {
        switch (type_)
        {
            case Type::null: return false;
            case Type::boolean: return bool_;
            case Type::number: return number_ != 0.0 && ! std::isnan (number_);
            case Type::string: return ! string_.empty();
            default: return true;
        }
    }

    const Json::Array& Json::items() const noexcept { return isArray() ? array_ : kEmptyArray; }

    Json::Array& Json::items()
    {
        if (! isArray())
        {
            *this = array();
        }

        return array_;
    }

    const Json::Object& Json::members() const noexcept { return isObject() ? object_ : kEmptyObject; }

    const Json* Json::find (const std::string& key) const noexcept
    {
        if (! isObject())
            return nullptr;

        for (const auto& m : object_)
            if (m.first == key)
                return &m.second;

        return nullptr;
    }

    const Json& Json::operator[] (const std::string& key) const noexcept
    {
        const Json* found = find (key);
        return found != nullptr ? *found : kNull;
    }

    Json& Json::set (const std::string& key, Json value)
    {
        if (! isObject())
            *this = object();

        for (auto& m : object_)
        {
            if (m.first == key)
            {
                m.second = std::move (value);
                return m.second;
            }
        }

        object_.emplace_back (key, std::move (value));
        return object_.back().second;
    }

    void Json::erase (const std::string& key)
    {
        for (auto it = object_.begin(); it != object_.end(); ++it)
        {
            if (it->first == key)
            {
                object_.erase (it);
                return;
            }
        }
    }

    bool Json::operator== (const Json& other) const noexcept
    {
        if (type_ != other.type_)
            return false;

        switch (type_)
        {
            case Type::null: return true;
            case Type::boolean: return bool_ == other.bool_;
            case Type::number: return number_ == other.number_;
            case Type::string: return string_ == other.string_;
            case Type::array: return array_ == other.array_;
            case Type::object: return object_ == other.object_;
        }

        return false;
    }

    bool Json::parse (const std::string& text, Json& out, std::string* error)
    {
        Parser p (text);
        Json result;

        if (! p.document (result, error))
            return false;

        out = std::move (result);
        return true;
    }

    std::string Json::dump (int indent) const
    {
        std::string out;
        write (out, indent, 0);
        return out;
    }

    void Json::write (std::string& out, int indent, int depth) const
    {
        switch (type_)
        {
            case Type::null: out += "null"; return;
            case Type::boolean: out += bool_ ? "true" : "false"; return;
            case Type::number: writeNumber (out, number_); return;
            case Type::string: writeString (out, string_); return;

            case Type::array:
                if (array_.empty())
                {
                    out += "[]";
                    return;
                }

                out += '[';

                for (size_t i = 0; i < array_.size(); ++i)
                {
                    if (i > 0)
                        out += ',';

                    newline (out, indent, depth + 1);
                    array_[i].write (out, indent, depth + 1);
                }

                newline (out, indent, depth);
                out += ']';
                return;

            case Type::object:
                if (object_.empty())
                {
                    out += "{}";
                    return;
                }

                out += '{';

                for (size_t i = 0; i < object_.size(); ++i)
                {
                    if (i > 0)
                        out += ',';

                    newline (out, indent, depth + 1);
                    writeString (out, object_[i].first);
                    out += indent > 0 ? ": " : ":";
                    object_[i].second.write (out, indent, depth + 1);
                }

                newline (out, indent, depth);
                out += '}';
                return;
        }
    }
}
