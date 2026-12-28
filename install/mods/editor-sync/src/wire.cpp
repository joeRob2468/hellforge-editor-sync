#include "wire.h"
#include <stdio.h>
#include "preset.h"

namespace wire
{
/* Longer than a sender goes on trying, so only a lost piece takes this long. */
constexpr uint64_t STALLED_AFTER = 20000;

void Put32(std::string& out, uint32_t v) { for (int i = 0; i < 4; i++) out += (char)(v >> (8 * i) & 0xFF); }
uint32_t Get32(const std::string& s, size_t at)
{
    uint32_t v = 0;
    for (size_t i = 0; i < 4; i++) v |= (uint32_t)(unsigned char)s[at + i] << (8 * i);
    return v;
}

std::string Head(Type type, uint32_t id)
{
    std::string out = "ES";
    out += (char)PROTOCOL;
    out += (char)type;
    Put32(out, id);
    return out;
}

uint32_t Hash(const std::string& data)
{
    uint32_t h = 2166136261u;
    for (char c : data) h = (h ^ (unsigned char)c) * 16777619u;
    return h;
}

std::string Size(size_t bytes, uint32_t hash)
{
    char text[48];
    snprintf(text, sizeof text, "%zu bytes, hash %08x", bytes, (unsigned)hash);
    return text;
}

std::string Named(uint32_t id, bool isForce) { return (isForce ? "force-apply " : "send ") + std::to_string(id); }

std::string IdOf(uint64_t peer)
{
    char text[32];
    snprintf(text, sizeof text, "player %llx", (unsigned long long)peer);
    return text;
}

void Inbox::Drop(uint64_t from, const std::string& why, bool ask)
{
    auto found = open.find(from);
    if (found == open.end()) return;
    const Transfer& t = found->second;
    uint32_t id = t.id;
    log(Named(id, t.Force()) + " from " + IdOf(from) + " dropped: " + why + " (" + std::to_string(t.data.size()) + " of " + std::to_string(t.total) + " bytes were here)");
    dropped[from] = id;
    open.erase(found);
    if (ask) again(from, id);
}

bool Inbox::Begin(uint64_t from, uint32_t id, const std::string& body, bool muted, uint64_t now)
{
    Drop(from, "its sender began another");
    dropped[from] = id; /* until its start is found good */
    if (body.size() < 9 || body.size() > 9 + MAX_NOTE) { log(Named(id, false) + " from " + IdOf(from) + " dropped: its start cannot be read"); return false; }
    Transfer t;
    t.id = id;
    t.flags = (uint8_t)body[0];
    t.total = Get32(body, 1);
    t.hash = Get32(body, 5);
    t.note = preset::Clean(body.substr(9), MAX_NOTE);
    t.last = now;
    std::string what = Named(id, t.Force()) + " from " + IdOf(from);
    if (t.total == 0 || t.total > preset::MAX_BYTES)
    {
        log(what + " dropped: " + (t.total == 0 ? "it is empty" : "too big, " + std::to_string(t.total) + " bytes"));
        return false;
    }
    if (muted) { log(what + " dropped: its sender is muted"); return t.Force(); }
    log(what + " coming in: " + Size(t.total, t.hash));
    dropped.erase(from);
    open[from] = std::move(t);
    return false;
}

bool Inbox::Chunk(uint64_t from, uint32_t id, const std::string& body, uint64_t now, Transfer* whole)
{
    auto found = open.find(from);
    if (found == open.end() || found->second.id != id)
    {
        auto known = dropped.find(from);
        if (known != dropped.end() && known->second == id) return false;
        dropped[from] = id;
        log("send " + std::to_string(id) + " from " + IdOf(from) + " dropped: its start is missing");
        again(from, id);
        return false;
    }
    Transfer& t = found->second;
    size_t bytes = body.size() < 4 ? 0 : body.size() - 4;
    if (bytes == 0) { Drop(from, "an empty piece came"); return false; }
    uint32_t index = Get32(body, 0);
    if (index != t.next) { Drop(from, "piece " + std::to_string(t.next) + " is missing, piece " + std::to_string(index) + " came", true); return false; }
    if (t.data.size() + bytes > t.total) { Drop(from, "more came than announced"); return false; }
    t.data.append(body, 4, bytes);
    t.next++;
    t.last = now;
    if (t.data.size() < t.total) return false;
    if (uint32_t hash = Hash(t.data); hash != t.hash) { Drop(from, "wrong hash, " + Size(t.data.size(), hash), true); return false; }
    *whole = std::move(t);
    open.erase(found);
    return true;
}

/* A lost last piece has no piece after it to show the gap. */
void Inbox::Tick(uint64_t now)
{
    for (auto it = open.begin(); it != open.end();)
    {
        uint64_t from = it->first;
        const Transfer& t = it->second;
        ++it;
        if (now - t.last >= STALLED_AFTER) Drop(from, "piece " + std::to_string(t.next) + " never came", true);
    }
}

void Inbox::Leave()
{
    while (!open.empty()) Drop(open.begin()->first, "this player left the lobby");
    dropped.clear();
}
} // namespace wire
