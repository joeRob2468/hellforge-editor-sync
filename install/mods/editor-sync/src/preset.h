/* Editor presets as Editor Sync reads, compares, sends and writes them. No Windows and no game here: test/ builds it. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <map>
#include <string>
#include <vector>

namespace preset
{
/* A field's value is kept as JSON text this code wrote itself, so what another player sent never reaches the editor's
 * parser as it came. */
struct Field { std::string value, label; };
using Fields = std::map<std::string, Field>;

/* leftOut: changes the editor has and a preset cannot hold, by label. */
struct Preset { std::string name, editor; Fields fields; std::vector<std::string> leftOut; };

constexpr size_t MAX_FIELDS = 5000, MAX_BYTES = 512 * 1024, MAX_KEY = 200, MAX_LABEL = 160, MAX_VALUE = 1024;

/* A .hd2rpreset.json file; false with *error when it is not one, or holds more than the limits. */
bool Read(const std::string& text, Preset* out, std::string* error);
/* For the editor's API, not its IMPORT: reset, keys to put back to default. */
std::string Write(const std::string& name, const Fields& fields, const std::vector<std::string>& reset = {});

/* The fields, and the keys put back to default, as one block of bytes for the mod channel, and back (every part checked).
 * Without resets a block that has some is refused. */
std::string Pack(const Fields& fields, const std::vector<std::string>& resets = {});
bool Unpack(const std::string& bytes, Fields* out, std::vector<std::string>* resets = nullptr);

bool SameValue(const std::string& a, const std::string& b);
/* A value as the panel shows it: a string without quotes, a reference as its id. */
std::string Shown(const std::string& value);
/* One line of printable text of at most max bytes, cut between characters. */
std::string Clean(const std::string& text, size_t max);
} // namespace preset
