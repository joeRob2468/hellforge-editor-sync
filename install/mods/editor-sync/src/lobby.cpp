#include "lobby.h"
#include <stdio.h>
#include <algorithm>

namespace lobby
{
namespace
{
/* A message: 'E' 'S', the protocol, its type, an id (u32), then the type's own bytes. */
constexpr uint8_t PROTOCOL = 1;
enum Type : uint8_t { HELLO = 1, BEGIN, CHUNK, MERGED, VOTE, GO, STOP, DONE };
constexpr size_t SENT_KEPT = 8;
constexpr size_t HEADER = 8, CHUNK_BYTES = 960, MAX_PEERS = 16, MAX_NAME = 32;
/* The channel takes 64 messages a second from a mod; this leaves room for the lobby's other messages. */
constexpr uint64_t SEND_EVERY = 40, RETRY_AFTER = 500, GIVE_UP_AFTER = 15000;
constexpr uint64_t HELLO_EVERY = 4000, GONE_AFTER = 15000;
/* Longer than a sender goes on trying, so only a lost piece takes this long. */
constexpr uint64_t STALLED_AFTER = 20000;
/* A vote waits this long at least, so a player whose hello is still on its way is not left out of it. */
constexpr uint64_t VOTE_LEAST = 6000, VOTE_MOST = 180000;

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

std::string Named(uint32_t id, bool isForce) { return (isForce ? "force-apply " : "send ") + std::to_string(id); }

/* The same on both sides, so two players' logs can be laid beside each other. */
std::string Size(size_t bytes, uint32_t hash)
{
    char text[48];
    snprintf(text, sizeof text, "%zu bytes, hash %08x", bytes, (unsigned)hash);
    return text;
}
} // namespace

std::string IdOf(uint64_t peer)
{
    char text[32];
    snprintf(text, sizeof text, "player %llx", (unsigned long long)peer);
    return text;
}

std::string Lobby::ForceId() const
{
    if (!force.offer) return "force-apply";
    return Named(force.offer->id, true) + " from " + (force.mine ? "this player" : IdOf(force.offer->from));
}

/* The players asked who have not answered. */
std::string Lobby::Waiting() const
{
    std::string out;
    for (auto& v : force.votes) if (v.second == Vote::Waiting) out += (out.empty() ? "" : ", ") + IdOf(v.first);
    return out;
}

const preset::Fields& Lobby::Base(uint64_t peer) const
{
    static const preset::Fields none;
    auto found = bases.find(peer);
    return found != bases.end() ? found->second : none;
}

std::string Lobby::NameOf(uint64_t peer) const
{
    auto found = peers.find(peer);
    if (found != peers.end() && !found->second.name.empty()) return found->second.name;
    char text[32];
    snprintf(text, sizeof text, "Player %04X", (unsigned)(peer & 0xFFFF));
    return text;
}

float Lobby::Sending() const { return bulk.empty() || bulkTotal == 0 ? -1.0f : 1.0f - (float)bulk.size() / (float)bulkTotal; }

void Lobby::Hello()
{
    lastHello = clock;
    urgent.emplace_back(EVERYONE, Head(HELLO, 0) + preset::Clean(name, MAX_NAME));
}

/* Out of the lobby: everything about it goes but the bases, which hold again when the same players meet. */
void Lobby::Leave()
{
    while (!transfers.empty()) Drop(transfers.begin()->first, "this player left the lobby");
    if (force.phase != Phase::None) Log(ForceId() + " is over: this player left the lobby");
    if (!bulk.empty()) Log("sending stopped: this player left the lobby");
    Log("left the lobby");
    dropped.clear();
    peers.clear();
    offers.clear();
    urgent.clear();
    bulk.clear();
    force = Force();
    sent.clear();
    shared.clear();
    muted.clear();
    stuckSince = 0;
}

void Lobby::Tick(uint64_t now, bool inLobby)
{
    clock = now;
    if (in != inLobby)
    {
        in = inLobby;
        if (!in) Leave(); else { Log("in a lobby"); Hello(); }
    }
    if (!in) return;
    if (now - lastHello >= HELLO_EVERY) Hello();
    Expire();
    Stalled();
    ForceTick();
    Pump();
}

void Lobby::Expire()
{
    for (auto it = peers.begin(); it != peers.end();)
    {
        uint64_t id = it->first;
        if (clock - it->second.seen < GONE_AFTER) { ++it; continue; }
        Line gone = About(id, " left, so the force-apply is off");
        bool owner = force.offer && force.offer->from == id && !force.mine;
        Drop(id, "its sender left");
        Log(IdOf(id) + " is gone: not heard from for " + std::to_string(GONE_AFTER / 1000) + " seconds");
        it = peers.erase(it);
        if (force.phase == Phase::Voting && (owner || force.votes.count(id))) EndForce(gone, force.mine);
    }
}

/* A lost last piece has no piece after it to show the gap. */
void Lobby::Stalled()
{
    for (auto& [from, t] : transfers)
    {
        if (t.stalled || clock - t.last < STALLED_AFTER) continue;
        t.stalled = true;
        Log(Named(t.id, t.force) + " from " + IdOf(from) + " has stopped: piece " + std::to_string(t.next) + " never came (" + std::to_string(t.data.size()) +
            " of " + std::to_string(t.total) + " bytes are here)");
    }
}

void Lobby::Pump()
{
    if (urgent.empty() && bulk.empty()) { stuckSince = 0; return; }
    if (clock - lastSend < (stuckSince ? RETRY_AFTER : SEND_EVERY)) return;
    lastSend = clock;
    bool fromBulk = urgent.empty();
    auto& queue = fromBulk ? bulk : urgent;
    if (!send || !send(queue.front().first, queue.front().second)) { Stuck(); return; }
    stuckSince = 0;
    queue.pop_front();
    if (fromBulk && bulk.empty()) Say(force.mine && force.phase == Phase::Voting ? "Asked everyone to agree" : "Your changes were sent");
}

/* A message was not taken: it is tried again for a while, then all of them are dropped. */
void Lobby::Stuck()
{
    if (stuckSince == 0) stuckSince = clock;
    if (clock - stuckSince < GIVE_UP_AFTER) return;
    stuckSince = 0;
    Log(std::to_string(urgent.size() + bulk.size()) + " messages given up on");
    if (force.mine && force.phase == Phase::Voting) Log(ForceId() + " is over: it could not be sent");
    urgent.clear();
    bulk.clear();
    Say("Sending failed: HellForge's co-op link is not answering");
    if (force.mine && force.phase == Phase::Voting) force = Force();
}

void Lobby::Upload(const OfferPtr& offer, bool isForce)
{
    std::string data = preset::Pack(offer->fields);
    std::string begin = Head(BEGIN, offer->id);
    begin += (char)(isForce ? 1 : 0);
    Put32(begin, (uint32_t)data.size());
    Put32(begin, Hash(data));
    Log(Named(offer->id, isForce) + " going out: " + std::to_string(offer->fields.size()) + " fields, " + Size(data.size(), Hash(data)));
    bulk.emplace_back(EVERYONE, begin);
    for (size_t at = 0, index = 0; at < data.size(); at += CHUNK_BYTES, index++)
    {
        std::string chunk = Head(CHUNK, offer->id);
        Put32(chunk, (uint32_t)index);
        bulk.emplace_back(EVERYONE, chunk + data.substr(at, CHUNK_BYTES));
    }
    bulkTotal = bulk.size();
    sent[offer->id] = offer;
    if (sent.size() > SENT_KEPT) sent.erase(sent.begin());
    if (!isForce) shared = offer->fields;
}

static std::string Refusal(const preset::Fields& fields)
{
    if (fields.empty()) return "There are no changes to send";
    if (fields.size() > preset::MAX_FIELDS || preset::Pack(fields).size() > preset::MAX_BYTES) return "There are too many changes to send at once";
    return "";
}

std::string Lobby::SendChanges(const preset::Fields& fields)
{
    if (!in || peers.empty()) return "Nobody else is here";
    if (!bulk.empty()) return "Still sending the last one";
    if (force.phase != Phase::None) return "A force-apply is under way";
    std::string why = Refusal(fields);
    if (!why.empty()) return why;
    Upload(std::make_shared<Offer>(Offer{nextId++, 0, name, fields}), false);
    return "";
}

std::string Lobby::AskForce(const preset::Fields& fields)
{
    if (!in || peers.empty()) return "Nobody else is here";
    if (!bulk.empty()) return "Still sending the last one";
    if (force.phase != Phase::None) return "A force-apply is under way";
    std::string why = Refusal(fields);
    if (!why.empty()) return why;
    force = Force();
    force.phase = Phase::Voting;
    force.mine = true;
    force.started = clock;
    force.offer = std::make_shared<Offer>(Offer{nextId++, 0, name, fields});
    for (auto& p : peers) force.votes[p.first] = Vote::Waiting;
    Upload(force.offer, true);
    return "";
}

void Lobby::EndForce(const Line& why, bool tell)
{
    Line over(why.shown, ForceId() + " is over: " + why.logged);
    if (tell && force.offer) urgent.emplace_back(EVERYONE, Head(STOP, force.offer->id));
    if (force.mine) bulk.clear();
    force = Force();
    Say(over);
}

/* The player who asked counts the votes, against who is in the lobby at that moment: all of them, or nothing. */
void Lobby::ForceTick()
{
    if (force.phase != Phase::Voting) return;
    if (clock - force.started > VOTE_MOST + (force.mine ? 0 : GONE_AFTER))
    {
        std::string text = "Not everyone answered, so the force-apply is off";
        EndForce(force.mine ? Line(text, text + " (no answer from " + Waiting() + ")") : Line(text), force.mine);
        return;
    }
    if (!force.mine) return;
    for (auto& p : peers)
        if (!force.votes.count(p.first)) { EndForce(About(p.first, " joined during the vote: ask again"), true); return; }
    bool all = std::all_of(force.votes.begin(), force.votes.end(), [](auto& v) { return v.second == Vote::Yes; });
    if (!all || !bulk.empty() || clock - force.started < VOTE_LEAST) return;
    urgent.emplace_back(EVERYONE, Head(GO, force.offer->id));
    force.phase = Phase::Apply;
    shared = force.offer->fields;
    for (auto& v : force.votes) force.done[v.first] = false;
    Say({"Everyone agreed", ForceId() + " goes ahead: everyone agreed, " + std::to_string(force.votes.size()) + " asked"});
}

void Lobby::Answer(bool yes)
{
    if (force.phase != Phase::Voting || force.mine || force.own != Vote::Waiting) return;
    force.own = yes ? Vote::Yes : Vote::No;
    Log("this player's vote on " + ForceId() + ": " + (yes ? "yes" : "no"));
    std::string vote = Head(VOTE, force.offer->id);
    vote += (char)(yes ? 1 : 0);
    urgent.emplace_back(force.offer->from, vote);
    if (!yes) EndForce("You refused the force-apply", false);
}

void Lobby::StopForce()
{
    if (force.phase == Phase::Voting && force.mine) EndForce("You called the force-apply off", true);
    else if (force.phase == Phase::Apply) { Log(ForceId() + " is closed"); force = Force(); }
}

void Lobby::ForceApplied()
{
    if (force.phase != Phase::Apply || force.mine) return;
    bases[force.offer->from] = shared = force.offer->fields;
    urgent.emplace_back(force.offer->from, Head(DONE, force.offer->id));
    Line done("Done: you now play with the shared settings", ForceId() + " is applied here");
    force = Force();
    Say(done);
}

void Lobby::Dismiss(const OfferPtr& offer)
{
    auto found = offers.find(offer->from);
    if (found == offers.end() || found->second != offer) return;
    Log(Named(offer->id, false) + " from " + IdOf(offer->from) + " is off the list");
    offers.erase(found);
}

void Lobby::Merged(const OfferPtr& offer)
{
    bases[offer->from] = offer->fields;
    Log(Named(offer->id, false) + " from " + IdOf(offer->from) + " is merged here");
    if (peers.count(offer->from)) urgent.emplace_back(offer->from, Head(MERGED, offer->id));
    Dismiss(offer);
}

void Lobby::Mute(uint64_t peer, bool on)
{
    if (!on) { muted.erase(peer); Log(IdOf(peer) + " is no longer muted"); return; }
    muted.insert(peer);
    Drop(peer, "its sender was muted");
    offers.erase(peer);
    if (force.phase == Phase::Voting && !force.mine && force.offer->from == peer) Answer(false);
    Say(About(peer, " is muted until you leave this lobby"));
}

bool Lobby::ForceIs(uint32_t id, uint64_t owner) const { return force.offer && force.offer->id == id && force.offer->from == owner; }

/* A send under way is given up on. */
void Lobby::Drop(uint64_t from, const std::string& why)
{
    auto found = transfers.find(from);
    if (found == transfers.end()) return;
    const Transfer& t = found->second;
    Log(Named(t.id, t.force) + " from " + IdOf(from) + " dropped: " + why + " (" + std::to_string(t.data.size()) + " of " + std::to_string(t.total) + " bytes were here)");
    dropped[from] = t.id;
    transfers.erase(found);
}

void Lobby::Received(uint64_t from, const Transfer& t)
{
    preset::Fields fields;
    std::string what = Named(t.id, t.force) + " from " + IdOf(from);
    uint32_t hash = Hash(t.data);
    if (hash != t.hash || !preset::Unpack(t.data, &fields) || fields.empty())
    {
        Say({"What " + NameOf(from) + " sent could not be read", what + " dropped: " + (hash != t.hash ? "wrong hash, " : "its fields cannot be read, ") + Size(t.data.size(), hash)});
        return;
    }
    Log(what + " is here: " + std::to_string(fields.size()) + " fields, " + Size(t.data.size(), hash));
    OfferPtr offer = std::make_shared<Offer>(Offer{t.id, from, NameOf(from), std::move(fields)});
    if (!t.force)
    {
        offers[from] = offer;
        Say(About(from, " sent " + std::to_string(offer->fields.size()) + " changes"));
        return;
    }
    if (force.phase != Phase::None)
    {
        Log(what + " refused unasked: " + ForceId() + " is under way");
        std::string busy = Head(VOTE, t.id);
        urgent.emplace_back(from, busy + '\0');
        return;
    }
    force = Force();
    force.phase = Phase::Voting;
    force.started = clock;
    force.offer = offer;
    Say(About(from, " asks to force-apply their settings to everyone"));
}

void Lobby::OnBegin(uint64_t from, uint32_t id, const std::string& body)
{
    Drop(from, "its sender began another");
    dropped[from] = id; /* until its start is found good */
    if (body.size() != 9) { Log(Named(id, false) + " from " + IdOf(from) + " dropped: its start cannot be read"); return; }
    Transfer t;
    t.id = id;
    t.force = body[0] == 1;
    t.total = Get32(body, 1);
    t.hash = Get32(body, 5);
    std::string what = Named(id, t.force) + " from " + IdOf(from);
    if (t.total == 0 || t.total > preset::MAX_BYTES)
    {
        Log(what + " dropped: " + (t.total == 0 ? "it is empty" : "too big, " + std::to_string(t.total) + " bytes"));
        return;
    }
    if (Muted(from))
    {
        Log(what + " dropped: its sender is muted");
        if (t.force) urgent.emplace_back(from, Head(VOTE, id) + '\0');
        return;
    }
    Log(what + " coming in: " + Size(t.total, t.hash));
    dropped.erase(from);
    t.last = clock;
    transfers[from] = std::move(t);
}

void Lobby::OnChunk(uint64_t from, uint32_t id, const std::string& body)
{
    auto found = transfers.find(from);
    if (found == transfers.end() || found->second.id != id)
    {
        auto known = dropped.find(from);
        if (known != dropped.end() && known->second == id) return;
        dropped[from] = id;
        Log("send " + std::to_string(id) + " from " + IdOf(from) + " dropped: its start is missing");
        return;
    }
    Transfer& t = found->second;
    size_t bytes = body.size() < 4 ? 0 : body.size() - 4;
    if (bytes == 0) { Drop(from, "an empty piece came"); return; }
    if (Get32(body, 0) != t.next) { Drop(from, "piece " + std::to_string(t.next) + " is missing, piece " + std::to_string(Get32(body, 0)) + " came"); return; }
    if (t.data.size() + bytes > t.total) { Drop(from, "more came than announced"); return; }
    t.data.append(body, 4, bytes);
    t.next++;
    t.last = clock;
    if (t.data.size() < t.total) return;
    Transfer whole = std::move(t);
    transfers.erase(found);
    Received(from, whole);
}

void Lobby::OnVote(uint64_t from, uint32_t id, bool yes)
{
    bool open = force.mine && force.phase == Phase::Voting && ForceIs(id, 0);
    Log(IdOf(from) + " votes " + (yes ? "yes" : "no") + " on force-apply " + std::to_string(id) + (open ? "" : ": too late, that vote is over"));
    if (!open) return;
    auto vote = force.votes.find(from);
    if (vote == force.votes.end()) return;
    vote->second = yes ? Vote::Yes : Vote::No;
    if (!yes) EndForce(About(from, " refused, so nothing changes"), true);
}

void Lobby::OnForceStep(uint64_t from, uint32_t id, uint8_t type)
{
    if (type == DONE)
    {
        Log(IdOf(from) + " has applied force-apply " + std::to_string(id));
        if (!force.mine || force.phase != Phase::Apply || !ForceIs(id, 0) || !force.done.count(from)) return;
        force.done[from] = true;
        bases[from] = force.offer->fields;
        return;
    }
    if (type == STOP) Drop(from, "its sender called it off");
    if (force.mine || force.phase != Phase::Voting || !ForceIs(id, from)) return;
    if (type == STOP) { EndForce("The force-apply is off: not everyone agreed", false); return; }
    if (force.own != Vote::Yes) { Log("the go-ahead for " + ForceId() + " is ignored: this player has not agreed"); return; } /* nobody's word but this player's */
    force.phase = Phase::Apply;
    Say({"Everyone agreed", ForceId() + " goes ahead: everyone agreed"});
}

void Lobby::OnMerged(uint64_t from, uint32_t id)
{
    auto offer = sent.find(id);
    if (offer == sent.end()) return;
    bases[from] = offer->second->fields;
    Say({NameOf(from) + " merged your changes", IdOf(from) + " merged send " + std::to_string(id)});
}

size_t Lobby::Unsent(const preset::Fields& mine) const
{
    size_t n = 0;
    for (auto& f : mine)
    {
        auto then = shared.find(f.first);
        if (then == shared.end() || !preset::SameValue(then->second.value, f.second.value)) n++;
    }
    for (auto& f : shared) n += !mine.count(f.first);
    return n;
}

void Lobby::Message(uint64_t from, const void* data, size_t bytes, uint64_t now)
{
    std::string m((const char*)data, bytes);
    if (!in || m.size() < HEADER || m[0] != 'E' || m[1] != 'S' || (uint8_t)m[2] != PROTOCOL) return;
    clock = now;
    if (!peers.count(from))
    {
        if (peers.size() >= MAX_PEERS) return;
        Log(IdOf(from) + " is here");
        Hello(); /* so a newcomer knows this player at once */
    }
    peers[from].seen = now;
    uint8_t type = (uint8_t)m[3];
    uint32_t id = Get32(m, 4);
    std::string body = m.substr(HEADER);
    switch (type)
    {
    case HELLO: peers[from].name = preset::Clean(body, MAX_NAME); break;
    case BEGIN: OnBegin(from, id, body); break;
    case CHUNK: OnChunk(from, id, body); break;
    case MERGED: OnMerged(from, id); break;
    case VOTE: OnVote(from, id, body == std::string(1, '\1')); break;
    case GO: case STOP: case DONE: OnForceStep(from, id, type); break;
    default: break;
    }
}
} // namespace lobby
