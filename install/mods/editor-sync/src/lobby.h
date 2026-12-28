/* What the mod's copies in a lobby tell each other: who is here, offers of changes, and the force-apply vote. It sends
 * through a function it is given and reads no clock, so test/ runs several of them against each other. */
#pragma once
#include <stdint.h>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include "preset.h"

namespace lobby
{
constexpr uint64_t EVERYONE = ~0ull;

/* What the player reads, and the log's wording of it: players share their logs, so those hold IDs and no Steam names. */
struct Line
{
    std::string shown, logged;
    Line(const char* text) : shown(text), logged(text) {}
    Line(const std::string& text) : shown(text), logged(text) {}
    Line(const std::string& toShow, const std::string& toLog) : shown(toShow), logged(toLog) {}
    Line operator+(const std::string& more) const { return Line(shown + more, logged + more); }
};
/* A player, as the log names them. */
std::string IdOf(uint64_t peer);

struct Offer { uint32_t id = 0; uint64_t from = 0; std::string name; preset::Fields fields; };
using OfferPtr = std::shared_ptr<const Offer>;

struct Peer { std::string name; uint64_t seen = 0; };

enum class Vote { Waiting, Yes, No };
enum class Phase { None, Voting, Apply };

/* The one force-apply at a time. votes: every player but the one who asked. */
struct Force
{
    Phase phase = Phase::None;
    bool mine = false;        /* this player asked */
    OfferPtr offer;
    std::map<uint64_t, Vote> votes;
    std::map<uint64_t, bool> done;
    Vote own = Vote::Waiting; /* this player's vote, when another asked */
    uint64_t started = 0;
};

class Lobby
{
public:
    /* send: true when the message was taken. */
    std::function<bool(uint64_t to, const std::string& data)> send;
    std::string name; /* this player's */
    /* Takes a line for the mod's log; may be left out. */
    std::function<void(const std::string&)> log;

    void Tick(uint64_t now, bool inLobby);
    void Message(uint64_t from, const void* data, size_t bytes, uint64_t now);

    /* These return "" or why not. */
    std::string SendChanges(const preset::Fields& fields);
    std::string AskForce(const preset::Fields& fields);
    void Answer(bool yes);
    void StopForce(); /* the asker's vote, or an agreed one's panel */
    void ForceApplied();
    /* The offer was merged (its fields are now the base with its sender) or put away. */
    void Merged(const OfferPtr& offer);
    void Dismiss(const OfferPtr& offer);

    /* A muted player's offers are dropped and their force-applies refused, until this player leaves the lobby. */
    void Mute(uint64_t peer, bool on);
    bool Muted(uint64_t peer) const { return muted.count(peer) != 0; }

    const std::map<uint64_t, Peer>& Peers() const { return peers; }
    const std::map<uint64_t, OfferPtr>& Offers() const { return offers; }
    const Force& Current() const { return force; }
    const preset::Fields& Base(uint64_t peer) const;
    std::string NameOf(uint64_t peer) const;
    /* How many of these fields are not as this player last sent them, or as a force-apply last left everyone. */
    size_t Unsent(const preset::Fields& mine) const;
    /* 0 to 1 while an offer goes out, else -1. */
    float Sending() const;
    /* The last thing that happened, for the panel; the number changes with each. */
    const std::string& Note() const { return note; }
    int NoteCount() const { return notes; }

private:
    struct Transfer { uint32_t id = 0, hash = 0; bool force = false; size_t total = 0; uint32_t next = 0; std::string data; uint64_t last = 0; bool stalled = false; };

    std::map<uint64_t, Peer> peers;
    std::map<uint64_t, OfferPtr> offers;
    std::map<uint64_t, Transfer> transfers;
    std::map<uint64_t, uint32_t> dropped; /* the last send given up on, so its other pieces are not logged one by one */
    std::map<uint64_t, preset::Fields> bases;
    std::map<uint32_t, OfferPtr> sent; /* the last few, for the merge of one sent before the newest */
    preset::Fields shared;
    std::set<uint64_t> muted;
    Force force;
    std::deque<std::pair<uint64_t, std::string>> urgent, bulk;
    size_t bulkTotal = 0;
    uint64_t clock = 0, lastHello = 0, lastSend = 0, stuckSince = 0;
    uint32_t nextId = 1;
    bool in = false;
    std::string note;
    int notes = 0;

    void Log(const std::string& line) const { if (log) log(line); }
    void Say(const Line& line) { note = line.shown; notes++; Log(line.logged); }
    Line About(uint64_t peer, const std::string& what) const { return Line(NameOf(peer), IdOf(peer)) + what; }
    std::string ForceId() const;
    std::string Waiting() const;
    void Drop(uint64_t from, const std::string& why);
    void Leave();
    void Expire();
    void Stalled();
    void Pump();
    void Stuck();
    void ForceTick();
    void EndForce(const Line& why, bool tell);
    void Upload(const OfferPtr& offer, bool isForce);
    void Hello();
    void Received(uint64_t from, const Transfer& t);
    void OnBegin(uint64_t from, uint32_t id, const std::string& body);
    void OnChunk(uint64_t from, uint32_t id, const std::string& body);
    void OnMerged(uint64_t from, uint32_t id);
    void OnVote(uint64_t from, uint32_t id, bool yes);
    void OnForceStep(uint64_t from, uint32_t id, uint8_t type);
    bool ForceIs(uint32_t id, uint64_t owner) const;
};
} // namespace lobby
