#include "lobby.h"
#include <stdio.h>
#include <algorithm>
#include "version.h"

namespace lobby
{
using namespace wire;
namespace
{
constexpr size_t SENT_KEPT = 8;
constexpr size_t MAX_PEERS = 16, MAX_NAME = 32, MAX_VERSION = 16, HISTORY = 200;
constexpr int RESENDS = 2; /* of one send to one player, so a broken link is not fed for ever */
/* The channel takes 64 messages a second from a mod; this leaves room for the lobby's other messages. */
constexpr uint64_t SEND_EVERY = 40, RETRY_AFTER = 500, GIVE_UP_AFTER = 15000;
constexpr uint64_t HELLO_EVERY = 4000, GONE_AFTER = 15000;
/* A vote waits this long at least, so a player whose hello is still on its way is not left out of it. */
constexpr uint64_t VOTE_LEAST = 6000, VOTE_MOST = 180000;

/* These fields over the ones there, or in place of them. */
void Lay(const Offer& offer, preset::Fields* over)
{
    if (!offer.part) { *over = offer.fields; return; }
    for (auto& f : offer.fields) (*over)[f.first] = f.second;
}
} // namespace

Lobby::Lobby()
{
    inbox.log = [this](const std::string& line) { Log(line); };
    inbox.again = [this](uint64_t from, uint32_t id) { urgent.emplace_back(from, Head(LOST, id)); };
}

void Lobby::Remember(const std::string& text, int step)
{
    history.push_front({clock, text, step});
    if (history.size() > HISTORY) history.pop_back();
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
    urgent.emplace_back(EVERYONE, Head(HELLO, 0) + VERSION + "\n" + preset::Clean(name, MAX_NAME));
}

/* Out of the lobby: everything about it goes but the bases, which hold again when the same players meet. */
void Lobby::Leave()
{
    inbox.Leave();
    if (force.phase != Phase::None) Log(ForceId() + " is over: this player left the lobby");
    if (!bulk.empty()) Log("sending stopped: this player left the lobby");
    Log("left the lobby");
    strangers.clear();
    resent.clear();
    peers.clear();
    offers.clear();
    urgent.clear();
    bulk.clear();
    force = Force();
    sent.clear();
    given.clear();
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
    inbox.Tick(now);
    ForceTick();
    Pump();
}

void Lobby::Expire()
{
    for (auto it = peers.begin(); it != peers.end();)
    {
        uint64_t id = it->first;
        if (clock - it->second.seen < GONE_AFTER) { ++it; continue; }
        Line gone = About(id, " left, so nobody's settings are replaced");
        bool owner = force.offer && force.offer->from == id && !force.mine;
        inbox.Drop(id, "its sender left");
        Log(IdOf(id) + " is gone: not heard from for " + std::to_string(GONE_AFTER / 1000) + " seconds");
        it = peers.erase(it);
        given.erase(id);
        if (force.phase == Phase::Voting && (owner || force.votes.count(id))) EndForce(gone, force.mine);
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
    bool everyone = queue.front().first == EVERYONE;
    queue.pop_front();
    if (fromBulk && bulk.empty() && everyone) Say(force.mine && force.phase == Phase::Voting ? "Asked everyone to agree" : "Your changes were sent");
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

void Lobby::Upload(const OfferPtr& offer, bool isForce, uint64_t to)
{
    std::string data = preset::Pack(offer->fields, offer->resets);
    std::string begin = Head(BEGIN, offer->id);
    begin += (char)((isForce ? FORCE : 0) | (offer->part ? PART : 0));
    Put32(begin, (uint32_t)data.size());
    Put32(begin, Hash(data));
    Log(Named(offer->id, isForce) + (to == EVERYONE ? "" : " to " + IdOf(to)) + " going out: " + std::to_string(offer->fields.size()) + " fields, " + Size(data.size(), Hash(data)));
    if (bulk.empty()) bulkTotal = 0;
    size_t before = bulk.size();
    bulk.emplace_back(to, begin);
    for (size_t at = 0, index = 0; at < data.size(); at += CHUNK_BYTES, index++)
    {
        std::string chunk = Head(CHUNK, offer->id);
        Put32(chunk, (uint32_t)index);
        bulk.emplace_back(to, chunk + data.substr(at, CHUNK_BYTES));
    }
    bulkTotal += bulk.size() - before;
}

void Lobby::Keep(const OfferPtr& offer)
{
    sent[offer->id] = offer;
    if (sent.size() > SENT_KEPT) sent.erase(sent.begin());
}

void Lobby::AllHave(const preset::Fields& fields) { for (auto& p : peers) given[p.first] = fields; }

/* A player missed a piece of a send: it goes out to them once more. */
void Lobby::OnLost(uint64_t from, uint32_t id)
{
    auto found = sent.find(id);
    bool vote = force.mine && force.phase == Phase::Voting && ForceIs(id, 0);
    bool old = found == sent.end() || (!vote && forced.count(id) != 0);
    if (old || ++resent[{from, id}] > RESENDS) { Log(IdOf(from) + " missed a piece of " + std::to_string(id) + ": not sent again"); return; }
    Say(About(from, " missed a piece, so they get it again"));
    Upload(found->second, vote, from);
}

static std::string Refusal(const preset::Fields& fields, const std::vector<std::string>& resets)
{
    if (fields.empty() && resets.empty()) return "There are no changes to send";
    if (fields.size() > preset::MAX_FIELDS || preset::Pack(fields, resets).size() > preset::MAX_BYTES) return "There are too many changes to send at once";
    return "";
}

std::string Lobby::CannotSend(const preset::Fields& fields, const std::vector<std::string>& resets) const
{
    if (!in || peers.empty()) return "Nobody else is here";
    if (!bulk.empty()) return "Still sending the last one";
    if (force.phase != Phase::None) return "Everyone is being asked to use one player's settings: that comes first";
    return Refusal(fields, resets);
}

std::string Lobby::SendChanges(const preset::Fields& fields, bool part, uint64_t to, const std::vector<std::string>& resets)
{
    std::string why = CannotSend(fields, resets);
    if (!why.empty()) return why;
    OfferPtr offer = std::make_shared<Offer>(Offer{nextId++, 0, name, fields, part, resets});
    Keep(offer);
    Upload(offer, false, to);
    for (auto& p : peers) if (to == EVERYONE || to == p.first) Lay(*offer, &given[p.first]);
    return "";
}

std::string Lobby::AskForce(const preset::Fields& fields)
{
    std::string why = CannotSend(fields, {});
    if (!why.empty()) return why;
    force = Force();
    force.phase = Phase::Voting;
    force.mine = true;
    force.started = clock;
    force.offer = std::make_shared<Offer>(Offer{nextId++, 0, name, fields, false});
    forced.insert(force.offer->id);
    for (auto& p : peers) force.votes[p.first] = Vote::Waiting;
    Keep(force.offer);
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
        std::string text = "Not everyone answered, so nothing changes";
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
    AllHave(force.offer->fields);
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
    if (!yes) EndForce("You refused: your settings stay as they are", false);
}

void Lobby::StopForce()
{
    if (force.phase == Phase::Voting && force.mine) EndForce("You called it off: nothing changes", true);
    else if (force.phase == Phase::Apply) { Log(ForceId() + " is closed"); force = Force(); }
}

void Lobby::ForceApplied()
{
    if (force.phase != Phase::Apply || force.mine) return;
    bases[force.offer->from] = force.offer->fields;
    AllHave(force.offer->fields);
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

/* The keys a merge left as they were, a line each; one line of "*" when they are too many for a message. */
static std::string KeptList(const std::set<std::string>& keys)
{
    std::string out;
    for (auto& key : keys) out += key + "\n";
    return out.size() <= CHUNK_BYTES ? out : "*\n";
}

void Lobby::Merged(const OfferPtr& offer, const std::set<std::string>& kept, const std::set<std::string>& left)
{
    std::set<std::string> notTaken = kept;
    notTaken.insert(left.begin(), left.end());
    preset::Fields& base = bases[offer->from];
    const preset::Fields before = base;
    Lay(*offer, &base);
    for (auto& key : left)
        if (auto was = before.find(key); was != before.end()) base[key] = was->second; else base.erase(key);
    /* A value kept against theirs is news to them once and no more, or two players who keep their own would send for ever. */
    preset::Fields& has = given[offer->from];
    for (auto& f : offer->fields) if (!notTaken.count(f.first)) has[f.first] = f.second; else has.insert(f);
    for (auto& key : offer->resets) if (!notTaken.count(key)) has.erase(key);
    Log(Named(offer->id, false) + " from " + IdOf(offer->from) + " is merged here");
    if (peers.count(offer->from)) urgent.emplace_back(offer->from, Head(MERGED, offer->id) + KeptList(notTaken));
    Dismiss(offer);
}

void Lobby::Mute(uint64_t peer, bool on)
{
    if (!on) { muted.erase(peer); Log(IdOf(peer) + " is no longer muted"); return; }
    muted.insert(peer);
    inbox.Drop(peer, "its sender was muted");
    offers.erase(peer);
    if (force.phase == Phase::Voting && !force.mine && force.offer->from == peer) Answer(false);
    Say(About(peer, " is muted until you leave this lobby"));
}

bool Lobby::ForceIs(uint32_t id, uint64_t owner) const { return force.offer && force.offer->id == id && force.offer->from == owner; }

void Lobby::Received(uint64_t from, const Transfer& t)
{
    preset::Fields fields;
    std::vector<std::string> resets;
    std::string what = Named(t.id, t.Force()) + " from " + IdOf(from);
    if (!preset::Unpack(t.data, &fields, t.Force() ? nullptr : &resets) || (fields.empty() && resets.empty()))
    {
        Say({"What " + NameOf(from) + " sent could not be read", what + " dropped: its fields cannot be read"});
        return;
    }
    Log(what + " is here: " + std::to_string(fields.size()) + " fields, " + Size(t.data.size(), t.hash));
    OfferPtr offer = std::make_shared<Offer>(Offer{t.id, from, NameOf(from), std::move(fields), (t.flags & PART) != 0, std::move(resets)});
    if (!t.Force())
    {
        offers[from] = offer;
        if (offer->fields.empty()) Say(About(from, " put all of their changes back to default"));
        else Say(About(from, " sent " + std::to_string(offer->fields.size()) + (offer->fields.size() == 1 ? " change" : " changes")));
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
    Say(About(from, " wants everyone to use their settings"));
}

void Lobby::OnBegin(uint64_t from, uint32_t id, const std::string& body)
{
    if (inbox.Begin(from, id, body, Muted(from), clock)) urgent.emplace_back(from, Head(VOTE, id) + '\0');
}

void Lobby::OnChunk(uint64_t from, uint32_t id, const std::string& body)
{
    Transfer whole;
    if (inbox.Chunk(from, id, body, clock, &whole)) Received(from, whole);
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
    if (type == STOP) inbox.Drop(from, "its sender called it off");
    if (force.mine || force.phase != Phase::Voting || !ForceIs(id, from)) return;
    if (type == STOP) { EndForce("Not everyone agreed, so nothing changes", false); return; }
    if (force.own != Vote::Yes) { Log("the go-ahead for " + ForceId() + " is ignored: this player has not agreed"); return; } /* nobody's word but this player's */
    force.phase = Phase::Apply;
    Say({"Everyone agreed", ForceId() + " goes ahead: everyone agreed"});
}

/* What they kept of their own does not go into the base: it would look like settled here, and theirs would then replace
 * this player's value unasked. */
void Lobby::OnMerged(uint64_t from, uint32_t id, const std::string& kept)
{
    auto offer = sent.find(id);
    if (offer == sent.end()) return;
    if (kept.empty()) Lay(*offer->second, &bases[from]);
    else if (kept != "*\n")
    {
        auto took = [&kept](const std::string& key) { return ("\n" + kept).find("\n" + key + "\n") == std::string::npos; };
        for (auto& f : offer->second->fields) if (took(f.first)) bases[from][f.first] = f.second;
        for (auto& key : offer->second->resets) if (took(key)) bases[from].erase(key);
    }
    Say({NameOf(from) + " merged your changes", IdOf(from) + " merged send " + std::to_string(id)});
}

static bool Has(const preset::Fields& fields, const std::string& key, const std::string& value)
{
    auto found = fields.find(key);
    return found != fields.end() && preset::SameValue(found->second.value, value);
}

bool Lobby::Sent(const std::string& key, const std::string& value) const
{
    return std::all_of(peers.begin(), peers.end(), [&](auto& p) { auto g = given.find(p.first); return g != given.end() && Has(g->second, key, value); });
}

size_t Lobby::UnsentTo(uint64_t peer, const preset::Fields& mine) const
{
    auto found = given.find(peer);
    if (found == given.end()) return mine.size();
    size_t n = 0;
    for (auto& f : mine) n += !Has(found->second, f.first, f.second.value);
    for (auto& f : found->second) n += !mine.count(f.first);
    return n;
}

size_t Lobby::Unsent(const preset::Fields& mine) const
{
    size_t most = 0;
    for (auto& p : peers) most = std::max(most, UnsentTo(p.first, mine));
    return most;
}

void Lobby::OnHello(uint64_t from, const std::string& body)
{
    Peer& peer = peers[from];
    size_t end = body.find('\n');
    if (end == std::string::npos) return;
    std::string version = preset::Clean(body.substr(0, end), MAX_VERSION);
    if (version != peer.version) Log(IdOf(from) + " has Editor Sync " + version);
    peer.version = version;
    peer.name = preset::Clean(body.substr(end + 1), MAX_NAME);
}

/* A copy of the mod that speaks another protocol: neither side can use what the other sends, so the player is told. */
void Lobby::Stranger(uint64_t from)
{
    if (strangers.size() >= MAX_PEERS || !strangers.insert(from).second) return;
    Say(About(from, " has another version of Editor Sync: everyone needs the same one"));
}

void Lobby::Message(uint64_t from, const void* data, size_t bytes, uint64_t now)
{
    std::string m((const char*)data, bytes);
    if (!in || m.size() < HEADER || m[0] != 'E' || m[1] != 'S') return;
    if ((uint8_t)m[2] != PROTOCOL) { Stranger(from); return; }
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
    case HELLO: OnHello(from, body); break;
    case BEGIN: OnBegin(from, id, body); break;
    case CHUNK: OnChunk(from, id, body); break;
    case LOST: OnLost(from, id); break;
    case MERGED: OnMerged(from, id, body); break;
    case VOTE: OnVote(from, id, body == std::string(1, '\1')); break;
    case GO: case STOP: case DONE: OnForceStep(from, id, type); break;
    default: break;
    }
}
} // namespace lobby
