#pragma once

// A small JSON value with a parser and a writer, enough for VoltaSeq's project.json.
//
// Objects keep the order their keys were added in, so a project that is read and written again
// keeps its layout, and keys this program does not know (an instrument's settings, a script) are
// carried through untouched. Numbers are doubles, as in JavaScript.

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace voltaseq
{
    class Json
    {
    public:
        enum class Type { null, boolean, number, string, array, object };

        using Array = std::vector<Json>;
        using Member = std::pair<std::string, Json>;
        using Object = std::vector<Member>;

        Json() = default;
        Json (std::nullptr_t) {}
        Json (bool b) : type_ (Type::boolean), bool_ (b) {}
        Json (int n) : type_ (Type::number), number_ (n) {}
        Json (double n) : type_ (Type::number), number_ (n) {}
        Json (const char* s) : type_ (Type::string), string_ (s) {}
        Json (std::string s) : type_ (Type::string), string_ (std::move (s)) {}

        static Json array() { Json j; j.type_ = Type::array; return j; }
        static Json object() { Json j; j.type_ = Type::object; return j; }

        Type type() const noexcept { return type_; }
        bool isNull() const noexcept { return type_ == Type::null; }
        bool isBool() const noexcept { return type_ == Type::boolean; }
        bool isNumber() const noexcept { return type_ == Type::number; }
        bool isString() const noexcept { return type_ == Type::string; }
        bool isArray() const noexcept { return type_ == Type::array; }
        bool isObject() const noexcept { return type_ == Type::object; }

        // Reading with a fallback: the wrong type gives the fallback, never an exception.
        bool asBool (bool fallback = false) const noexcept { return isBool() ? bool_ : fallback; }
        double asNumber (double fallback = 0.0) const noexcept { return isNumber() ? number_ : fallback; }
        int asInt (int fallback = 0) const noexcept;
        const std::string& asString() const noexcept;           // "" unless a string
        std::string asString (const std::string& fallback) const { return isString() ? string_ : fallback; }

        // JavaScript truthiness, for fields the web app reads as `!!value`.
        bool truthy() const noexcept;

        // Arrays.
        const Array& items() const noexcept;                    // empty unless an array
        Array& items();                                         // makes this an array if it is not
        void push (Json value) { items().push_back (std::move (value)); }

        // Objects.
        const Object& members() const noexcept;                 // empty unless an object
        bool has (const std::string& key) const noexcept { return find (key) != nullptr; }
        const Json* find (const std::string& key) const noexcept;
        const Json& operator[] (const std::string& key) const noexcept;   // a null value when missing
        Json& set (const std::string& key, Json value);          // replaces, or appends a new key; makes this an object
        void erase (const std::string& key);

        bool operator== (const Json& other) const noexcept;
        bool operator!= (const Json& other) const noexcept { return ! (*this == other); }

        // Parses a whole document. On failure returns false and says where in `error`.
        static bool parse (const std::string& text, Json& out, std::string* error = nullptr);

        // Writes the value. indent > 0 gives the layout of JSON.stringify (value, null, indent).
        std::string dump (int indent = 0) const;

    private:
        void write (std::string& out, int indent, int depth) const;

        Type type_ = Type::null;
        bool bool_ = false;
        double number_ = 0.0;
        std::string string_;
        Array array_;
        Object object_;
    };
}
