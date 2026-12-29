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
#include "wire.h"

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
    Line operator+(const Line& more) const { return Line(shown + more.shown, logged + more.logged); }
};
using wire::IdOf;

/* part: only some of the sender's changes, so what is not in it says nothing. resets: the keys the sender put back to
 * default. One that is only missing may have been refused by their editor. */
struct Offer { uint32_t id = 0; uint64_t from = 0; std::string name; preset::Fields fields; bool part = false; std::vector<std::string> resets = {}; };
using OfferPtr = std::shared_ptr<const Offer>;

struct Peer { std::string name, version; uint64_t seen = 0; };
/* Something the player was told, for the panel's history. step: what it did, for its UNDO (undo.h), 0 nothing. */
struct Event { uint64_t at; std::string text; int step; };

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
    Lobby();
    Lobby(const Lobby&) = delete;
    Lobby& operator=(const Lobby&) = delete;
    /* Takes a line for the mod's log; may be left out. */
    std::function<void(const std::string&)> log;

    void Tick(uint64_t now, bool inLobby);
    void Message(uint64_t from, const void* data, size_t bytes, uint64_t now);

    /* These return "" or why not. */
    std::string SendChanges(const preset::Fields& fields, bool part = false, uint64_t to = EVERYONE, const std::vector<std::string>& resets = {});
    std::string AskForce(const preset::Fields& fields);
    void Answer(bool yes);
    void StopForce(); /* the asker's vote, or an agreed one's panel */
    void ForceApplied();
    /* The offer was merged (its fields are now the base with its sender) or put away. notTaken: where this player kept
     * another value. left: where theirs did not take, which is no choice of this player's, so the base stays as it was. */
    void Merged(const OfferPtr& offer, const std::set<std::string>& notTaken = {}, const std::set<std::string>& left = {});
    void Dismiss(const OfferPtr& offer);

    /* A muted player's offers are dropped and their force-applies refused, until this player leaves the lobby. */
    void Mute(uint64_t peer, bool on);
    bool Muted(uint64_t peer) const { return muted.count(peer) != 0; }

    const std::map<uint64_t, Peer>& Peers() const { return peers; }
    const std::map<uint64_t, OfferPtr>& Offers() const { return offers; }
    const Force& Current() const { return force; }
    const preset::Fields& Base(uint64_t peer) const;
    std::string NameOf(uint64_t peer) const;
    /* How many of these fields one player, or the one who lacks most, does not have like this; a reset one they were told of counts. */
    size_t UnsentTo(uint64_t peer, const preset::Fields& mine) const;
    size_t Unsent(const preset::Fields& mine) const;
    bool Sent(const std::string& key, const std::string& value) const;
    /* 0 to 1 while an offer goes out, else -1. */
    float Sending() const;
    /* The last thing that happened, for the panel; the number changes with each. */
    const std::string& Note() const { return note; }
    int NoteCount() const { return notes; }
    /* The last things the player was told, the newest first; the panel adds its own. */
    const std::deque<Event>& History() const { return history; }
    void Remember(const std::string& text, int step = 0);
    uint64_t Now() const { return clock; }

private:
    std::map<uint64_t, Peer> peers;
    std::map<uint64_t, OfferPtr> offers;
    wire::Inbox inbox;
    std::set<uint64_t> strangers; /* players whose version speaks another protocol, each told of once */
    std::map<std::pair<uint64_t, uint32_t>, int> resent;
    std::deque<Event> history;
    std::map<uint64_t, preset::Fields> bases;
    std::map<uint32_t, OfferPtr> sent; /* the last few, for the merge of one sent before the newest */
    std::set<uint32_t> forced; /* which of the sends were force-applies: one that is over is not sent again */
    std::map<uint64_t, preset::Fields> given; /* what each player has of this one's: sent to them, or taken from them */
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
    void Say(const Line& line) { note = line.shown; notes++; Remember(line.shown); Log(line.logged); }
    Line About(uint64_t peer, const std::string& what) const { return Line(NameOf(peer), IdOf(peer)) + what; }
    std::string ForceId() const;
    std::string CannotSend(const preset::Fields& fields, const std::vector<std::string>& resets) const;
    void Keep(const OfferPtr& offer);
    void AllHave(const preset::Fields& fields);
    std::string Waiting() const;
    void Leave();
    void Expire();
    void Pump();
    void Stuck();
    void ForceTick();
    void EndForce(const Line& why, bool tell);
    void Upload(const OfferPtr& offer, bool isForce, uint64_t to = EVERYONE);
    void Hello();
    void Received(uint64_t from, const wire::Transfer& t);
    void OnHello(uint64_t from, const std::string& body);
    void OnBegin(uint64_t from, uint32_t id, const std::string& body);
    void OnChunk(uint64_t from, uint32_t id, const std::string& body);
    void OnLost(uint64_t from, uint32_t id);
    void Stranger(uint64_t from);
    void OnMerged(uint64_t from, uint32_t id, const std::string& kept);
    void OnVote(uint64_t from, uint32_t id, bool yes);
    void OnForceStep(uint64_t from, uint32_t id, uint8_t type);
    bool ForceIs(uint32_t id, uint64_t owner) const;
};
} // namespace lobby
