/* The bytes of the messages between players, and the pieces of a send put together again. No game and no Windows here. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <functional>
#include <map>
#include <string>

namespace wire
{
/* A message: 'E' 'S', the protocol, its type, an id (u32), then the type's own bytes. */
constexpr uint8_t PROTOCOL = 2;
enum Type : uint8_t { HELLO = 1, BEGIN, CHUNK, MERGED, VOTE, GO, STOP, DONE, LOST };
constexpr size_t HEADER = 8, CHUNK_BYTES = 960, MAX_NOTE = 80;
enum Flag : uint8_t { FORCE = 1, PART = 2 }; /* a BEGIN's: a force-apply; only some of the sender's changes */

void Put32(std::string& out, uint32_t v);
uint32_t Get32(const std::string& s, size_t at);
std::string Head(Type type, uint32_t id);
uint32_t Hash(const std::string& data);
/* The same on both sides, so two players' logs can be laid beside each other. */
std::string Size(size_t bytes, uint32_t hash);

struct Transfer
{
    uint32_t id = 0, hash = 0, next = 0;
    uint8_t flags = 0;
    size_t total = 0;
    std::string note, data;
    uint64_t last = 0; /* when its newest piece came */
    bool Force() const { return (flags & FORCE) != 0; }
};

/* "send 3" or "force-apply 3", as the log has it. */
std::string Named(uint32_t id, bool isForce);
/* A player, as the log names them. */
std::string IdOf(uint64_t peer);

/* One send under way from each player. Whatever is wrong with one, it is given up on with a line for the log, and asked
 * for again where that can help. */
class Inbox
{
public:
    std::function<void(const std::string&)> log;
    std::function<void(uint64_t from, uint32_t id)> again;

    /* True: a muted player's force-apply began, which is to be refused. */
    bool Begin(uint64_t from, uint32_t id, const std::string& body, bool muted, uint64_t now);
    /* True with *whole once the last piece is in and right. */
    bool Chunk(uint64_t from, uint32_t id, const std::string& body, uint64_t now, Transfer* whole);
    void Drop(uint64_t from, const std::string& why, bool ask = false);
    void Tick(uint64_t now);
    void Leave();

private:
    std::map<uint64_t, Transfer> open;
    std::map<uint64_t, uint32_t> dropped; /* the last one given up on, so its other pieces are not logged one by one */
};
} // namespace wire
