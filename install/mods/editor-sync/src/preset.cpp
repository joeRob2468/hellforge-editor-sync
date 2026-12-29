#include "preset.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <utility>
#include <vector>

namespace preset
{
namespace
{
constexpr int MAX_DEPTH = 8;

struct Json
{
    enum Kind { Null, Bool, Number, String, Array, Object } kind = Null;
    bool boolean = false;
    std::string text;
    std::vector<Json> items;
    std::vector<std::pair<std::string, Json>> members;

    const Json* Find(const char* name) const
    {
        for (auto& m : members) if (m.first == name) return &m.second;
        return nullptr;
    }
    std::string Text(const char* name) const
    {
        const Json* v = Find(name);
        return v != nullptr && v->kind == String ? v->text : "";
    }
};

/* A character of the basic plane (a \u escape's) as UTF-8. */
std::string Utf8(unsigned code)
{
    if (code >= 0xD800 && code < 0xE000) return "?"; /* half of a pair */
    if (code < 0x80) return std::string(1, (char)code);
    std::string tail(1, (char)(0x80 | (code & 0x3F)));
    if (code < 0x800) return (char)(0xC0 | (code >> 6)) + tail;
    tail.insert(tail.begin(), (char)(0x80 | ((code >> 6) & 0x3F)));
    return (char)(0xE0 | (code >> 12)) + tail;
}

int HexDigit(char c)
{
    static const char digits[] = "0123456789abcdefABCDEF";
    const char* found = c != 0 ? strchr(digits, c) : nullptr;
    int at = found != nullptr ? (int)(found - digits) : -1;
    return at < 16 ? at : at - 6;
}

struct Reader
{
    const char* at;
    const char* end;

    void Space() { while (at < end && (*at == ' ' || *at == '\t' || *at == '\r' || *at == '\n')) at++; }
    bool Eat(char c) { Space(); if (at < end && *at == c) { at++; return true; } return false; }

    bool Word(const char* word)
    {
        size_t n = strlen(word);
        if ((size_t)(end - at) < n || memcmp(at, word, n) != 0) return false;
        at += n;
        return true;
    }

    bool HexEscape(std::string& out)
    {
        if (end - at < 4) return false;
        unsigned code = 0;
        for (int i = 0; i < 4; i++)
        {
            int digit = HexDigit(*at++);
            if (digit < 0) return false;
            code = code << 4 | (unsigned)digit;
        }
        out += Utf8(code);
        return true;
    }

    bool Escape(std::string& out)
    {
        if (at >= end) return false;
        char c = *at++;
        if (c == 'u') return HexEscape(out);
        static const char from[] = "\"\\/bfnrt", to[] = "\"\\/\b\f\n\r\t";
        const char* found = c != 0 ? strchr(from, c) : nullptr;
        if (found == nullptr) return false;
        out += to[found - from];
        return true;
    }

    bool Text(std::string& out)
    {
        if (!Eat('"')) return false;
        while (at < end && *at != '"')
        {
            if (*at != '\\') { out += *at++; continue; }
            at++;
            if (!Escape(out)) return false;
        }
        if (at >= end) return false;
        at++;
        return true;
    }

    bool Digits() { const char* from = at; while (at < end && *at >= '0' && *at <= '9') at++; return at > from; }

    bool One(const char* of) { if (at < end && *at != 0 && strchr(of, *at) != nullptr) { at++; return true; } return false; }

    bool Number(std::string& out)
    {
        const char* from = at;
        One("-");
        const char* first = at;
        if (!Digits() || (*first == '0' && at - first > 1)) return false;
        if (One(".") && !Digits()) return false;
        if (One("eE")) { One("+-"); if (!Digits()) return false; }
        out.assign(from, at);
        return out.size() <= 40 && isfinite(strtod(out.c_str(), nullptr));
    }

    bool List(Json& v, int depth)
    {
        v.kind = Json::Array;
        at++;
        if (Eat(']')) return true;
        do
        {
            v.items.emplace_back();
            if (!Value(v.items.back(), depth + 1)) return false;
        } while (Eat(','));
        return Eat(']');
    }

    bool Members(Json& v, int depth)
    {
        v.kind = Json::Object;
        at++;
        if (Eat('}')) return true;
        do
        {
            std::string name;
            if (!Text(name) || !Eat(':')) return false;
            v.members.emplace_back(std::move(name), Json());
            if (!Value(v.members.back().second, depth + 1)) return false;
        } while (Eat(','));
        return Eat('}');
    }

    bool Value(Json& v, int depth)
    {
        Space();
        if (at >= end || depth > MAX_DEPTH) return false;
        switch (*at)
        {
        case '{': return Members(v, depth);
        case '[': return List(v, depth);
        case '"': v.kind = Json::String; return Text(v.text);
        case 't': v.kind = Json::Bool; v.boolean = true; return Word("true");
        case 'f': v.kind = Json::Bool; return Word("false");
        case 'n': return Word("null");
        default: v.kind = Json::Number; return Number(v.text);
        }
    }
};

bool Parse(const std::string& text, Json* out)
{
    Reader r{text.data(), text.data() + text.size()};
    if (!r.Value(*out, 0)) return false;
    r.Space();
    return r.at == r.end;
}

std::string Quoted(const std::string& text)
{
    std::string out = "\"";
    for (char c : text)
    {
        if (c == '"' || c == '\\') { out += '\\'; out += c; }
        else if ((unsigned char)c < 0x20) { char hex[8]; snprintf(hex, sizeof hex, "\\u%04x", (unsigned char)c); out += hex; }
        else out += c;
    }
    return out + "\"";
}

/* A number, flag or string: what a preset's value or a slot list's entry may be. */
bool Scalar(const Json& v, std::string* out)
{
    if (v.kind == Json::Number) { *out = v.text; return true; }
    if (v.kind == Json::Bool) { *out = v.boolean ? "true" : "false"; return true; }
    if (v.kind == Json::String) { *out = Quoted(v.text); return true; }
    return false;
}

bool CanonicalList(const Json& v, std::string* out)
{
    std::string list;
    for (auto& item : v.items)
    {
        std::string one;
        if (!Scalar(item, &one)) return false;
        list += (list.empty() ? "" : ",") + one;
    }
    *out = "[" + list + "]";
    return true;
}

/* {"ref": ..., "id": ...}, the id optional. */
bool CanonicalReference(const Json& v, std::string* out)
{
    const Json* ref = v.Find("ref");
    const Json* id = v.Find("id");
    if (ref == nullptr || ref->kind != Json::String || v.members.size() != (id != nullptr ? 2u : 1u)) return false;
    if (id != nullptr && id->kind != Json::String) return false;
    *out = "{\"ref\":" + Quoted(ref->text) + (id != nullptr ? ",\"id\":" + Quoted(id->text) : "") + "}";
    return true;
}

/* The value written again from what was read, in one spelling; false for a shape no preset has. */
bool Canonical(const Json& v, std::string* out)
{
    bool ok = v.kind == Json::Array ? CanonicalList(v, out) : v.kind == Json::Object ? CanonicalReference(v, out) : Scalar(v, out);
    return ok && out->size() <= MAX_VALUE;
}

/* The bytes of the printable UTF-8 character at i, or 0 when there is none. */
size_t CharacterAt(const std::string& text, size_t i)
{
    unsigned char c = (unsigned char)text[i];
    if (c < 0x80) return c >= 0x20 && c != 0x7F ? 1 : 0;
    size_t n = c < 0xC2 || c > 0xF4 ? 0 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
    if (i + n > text.size()) return 0;
    for (size_t k = 1; k < n; k++) if (((unsigned char)text[i + k] & 0xC0) != 0x80) return 0;
    return n;
}

bool GoodKey(const std::string& key) { return !key.empty() && key.size() <= MAX_KEY && Clean(key, MAX_KEY) == key; }

bool Part(const std::string& bytes, size_t* at, size_t limit, std::string* out)
{
    if (bytes.size() - *at < 2) return false;
    size_t n = (size_t)(unsigned char)bytes[*at] | (size_t)(unsigned char)bytes[*at + 1] << 8;
    *at += 2;
    if (n > limit || bytes.size() - *at < n) return false;
    out->assign(bytes, *at, n);
    *at += n;
    return true;
}

void PutPart(std::string& out, const std::string& part)
{
    out += (char)(part.size() & 0xFF);
    out += (char)(part.size() >> 8);
    out += part;
}
} // namespace

std::string Clean(const std::string& text, size_t max)
{
    std::string out;
    for (size_t i = 0; i < text.size();)
    {
        size_t n = CharacterAt(text, i);
        std::string one = n > 0 ? text.substr(i, n) : "?";
        if (out.size() + one.size() > max) break;
        out += one;
        i += std::max<size_t>(n, 1);
    }
    return out;
}

bool Read(const std::string& text, Preset* out, std::string* error)
{
    Json root;
    size_t skip = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
    *out = Preset();
    if (!Parse(text.substr(skip), &root) || root.kind != Json::Object) { *error = "it is not JSON"; return false; }
    if (root.Text("format") != "hd2r-editor-preset") { *error = "it is not an editor preset"; return false; }
    const Json* fields = root.Find("fields");
    if (fields == nullptr || fields->kind != Json::Array) { *error = "it has no fields"; return false; }
    out->name = Clean(root.Text("name"), MAX_LABEL);
    out->editor = Clean(root.Text("editor"), MAX_LABEL);
    for (auto& f : fields->items)
    {
        std::string key = f.Text("key"), value;
        const Json* v = f.Find("value");
        /* Refused whole: a field left out quietly would look like one the player never changed. */
        if (!GoodKey(key) || v == nullptr || !Canonical(*v, &value)) { *error = "a field cannot be read: " + Clean(key, 60); return false; }
        out->fields[key] = {value, Clean(f.Text("label"), MAX_LABEL)};
    }
    if (const Json* left = root.Find("left_out"); left != nullptr && left->kind == Json::Array)
        for (auto& label : left->items) out->leftOut.push_back(Clean(label.text, MAX_LABEL));
    if (out->fields.size() > MAX_FIELDS) { *error = "it has too many fields to send"; return false; }
    return true;
}

std::string Write(const std::string& name, const Fields& fields, const std::vector<std::string>& reset)
{
    std::string out = "{\n  \"format\": \"hd2r-editor-preset\",\n  \"version\": 1,\n  \"name\": " + Quoted(name) +
        ",\n  \"editor\": \"Editor Sync\",\n  ";
    const char* comma = "";
    if (!reset.empty()) out += "\"reset\": [";
    for (auto& key : reset) { out += comma + Quoted(key); comma = ", "; }
    out += std::string(reset.empty() ? "" : "],\n  ") + "\"fields\": [";
    comma = "";
    for (auto& f : fields)
    {
        out += std::string(comma) + "\n    {\"key\": " + Quoted(f.first) + ", \"value\": " + f.second.value + ", \"label\": " + Quoted(f.second.label) + "}";
        comma = ",";
    }
    return out + "\n  ]\n}\n";
}

/* A reset is a field without a value. */
std::string Pack(const Fields& fields, const std::vector<std::string>& resets)
{
    std::string out;
    for (auto& f : fields) { PutPart(out, f.first); PutPart(out, f.second.value); PutPart(out, f.second.label); }
    for (auto& key : resets) { PutPart(out, key); PutPart(out, ""); PutPart(out, ""); }
    return out;
}

bool Unpack(const std::string& bytes, Fields* out, std::vector<std::string>* resets)
{
    out->clear();
    if (resets != nullptr) resets->clear();
    if (bytes.size() > MAX_BYTES) return false;
    for (size_t at = 0; at < bytes.size();)
    {
        std::string key, text, label, value;
        Json v;
        if (!Part(bytes, &at, MAX_KEY, &key) || !Part(bytes, &at, MAX_VALUE, &text) || !Part(bytes, &at, MAX_LABEL, &label)) return false;
        if (text.empty() && resets != nullptr)
        {
            if (!GoodKey(key) || !label.empty() || out->count(key) || resets->size() >= MAX_FIELDS) return false;
            resets->push_back(key);
            continue;
        }
        if (!GoodKey(key) || !Parse(text, &v) || !Canonical(v, &value) || out->size() >= MAX_FIELDS) return false;
        if (!out->emplace(key, Field{value, Clean(label, MAX_LABEL)}).second) return false;
    }
    return true;
}

bool SameValue(const std::string& a, const std::string& b)
{
    if (a == b) return true;
    auto number = [](const std::string& s) { return !s.empty() && (s[0] == '-' || (s[0] >= '0' && s[0] <= '9')); };
    return number(a) && number(b) && strtod(a.c_str(), nullptr) == strtod(b.c_str(), nullptr);
}

static std::string ShownScalar(const Json& v) { return v.kind == Json::Bool ? (v.boolean ? "yes" : "no") : v.text; }

std::string Shown(const std::string& value)
{
    Json v;
    if (!Parse(value, &v)) return "?";
    if (v.kind == Json::Object) return Clean(v.Text(v.Find("id") != nullptr ? "id" : "ref"), 60);
    if (v.kind != Json::Array) return Clean(ShownScalar(v), 60);
    std::string out;
    for (auto& item : v.items) out += (out.empty() ? "" : ", ") + ShownScalar(item);
    return Clean(out.empty() ? "empty" : out, 60);
}
} // namespace preset
