/* Editor Sync's merge and lobby, without the game:
 *   c++ -std=c++17 -Wall -Werror -fsanitize=address,undefined test/editor_sync_test.cpp src/preset.cpp src/merge.cpp src/lobby.cpp -o editor_sync_test */
#include <stdio.h>
#include <memory>
#include <vector>
#include "../install/mods/editor-sync/src/lobby.h"
#include "../install/mods/editor-sync/src/merge.h"
#include "../install/mods/editor-sync/src/undo.h"
#include "../install/mods/editor-sync/src/version.h"

static int g_failed;
static void Check(bool ok, const char* what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) g_failed++; }

using merge::Choice;
using merge::State;
using preset::Fields;

static Fields F(std::initializer_list<std::pair<const char*, const char*>> list)
{
    Fields out;
    for (auto& e : list) out[e.first] = {e.second, std::string("Label ") + e.first};
    return out;
}

static const merge::Row* RowOf(const merge::Plan& plan, const char* key)
{
    for (auto& r : plan.rows) if (r.key == key) return &r;
    return nullptr;
}

static bool Is(const merge::Plan& plan, const char* key, State state, Choice choice)
{
    const merge::Row* r = RowOf(plan, key);
    return r != nullptr && r->state == state && r->choice == choice;
}

static void TestPreset()
{
    preset::Preset p;
    std::string error;
    std::string text = "\xEF\xBB\xBF{\"format\":\"hd2r-editor-preset\",\"version\":1,\"name\":\"A \\\"b\\\"\",\"editor\":\"HellForge\",\"fields\":["
        "{\"key\":\"pw|ar|dmg\",\"value\":90.5,\"label\":\"AR \xC2\xB7 Damage\"},{\"key\":\"b\",\"value\":true,\"label\":\"B\"},"
        "{\"key\":\"c\",\"value\":{\"ref\":\"output\",\"id\":\"x1\"}},{\"key\":\"d\",\"value\":[640,\"auto\",false]},{\"key\":\"e\",\"value\":\"unlimited\"}]}";
    Check(preset::Read(text, &p, &error) && p.fields.size() == 5 && p.name == "A \"b\"", "an editor's preset is read");
    Check(p.fields["c"].value == "{\"ref\":\"output\",\"id\":\"x1\"}" && p.fields["d"].value == "[640,\"auto\",false]", "references and lists keep their value");
    preset::Preset again;
    Check(preset::Read(preset::Write("Mine", p.fields), &again, &error) && again.fields.size() == 5 && again.fields["pw|ar|dmg"].value == "90.5" &&
        again.fields["pw|ar|dmg"].label == "AR \xC2\xB7 Damage" && again.editor == "Editor Sync", "what is written reads back the same");
    Fields back;
    Check(preset::Unpack(preset::Pack(p.fields), &back) && back.size() == 5 && back["d"].value == p.fields["d"].value, "packed and unpacked");

    std::vector<std::string> resets;
    std::string both = preset::Pack(p.fields, {"r1", "r2"});
    Check(preset::Unpack(both, &back, &resets) && back.size() == 5 && resets.size() == 2 && resets[1] == "r2" && !preset::Unpack(both, &back), "resets are packed too, and refused where none may be");
    Check(!preset::Unpack(preset::Pack(p.fields, {"d"}), &back, &resets), "a field is not set and reset at once");
    std::string packed = preset::Pack(p.fields);
    bool survived = true;
    for (size_t i = 0; i < packed.size(); i++)
    {
        Fields out;
        preset::Unpack(packed.substr(0, i), &out);
        for (int bit = 0; bit < 8; bit++) { std::string bad = packed; bad[i] = (char)(bad[i] ^ (1 << bit)); preset::Unpack(bad, &out); }
    }
    Check(survived, "damaged data never breaks the reader");
    auto refuses = [](const char* value) { Fields f, out; f["k"] = {value, ""}; return !preset::Unpack(preset::Pack(f), &out); };
    Check(refuses("{\"a\":1}") && refuses("[[1]]") && refuses("null") && refuses("1e999") && refuses("01") && refuses("1}") && refuses("") &&
        refuses("[[[[[[[[[[[[1]]]]]]]]]]]]"), "values no preset has are refused");
    Check(!preset::Read("{\"format\":\"hd2r-editor-preset\",\"fields\":[{\"key\":\"a\",\"value\":null}]}", &p, &error), "a preset with an unreadable field is refused whole");
    Check(preset::SameValue("90", "90.0") && !preset::SameValue("90", "\"90\"") && !preset::SameValue("true", "1"), "numbers compare by value");
    Check(preset::Clean("a\nb\xFF" "c\xC2\xB7", 5) == "a?b?c", "text from others is cleaned and cut between characters");
}

static void TestForTheEditor()
{
    preset::Preset p;
    std::string error, text = preset::Write("n", F({{"a", "1"}}), {"b"});
    Check(preset::Read(text, &p, &error) && p.fields.size() == 1 && p.leftOut.empty(), "a preset with resets is read back");
    Check(preset::Read("{\"format\":\"hd2r-editor-preset\",\"left_out\":[\"Bile Titan\",7],\"fields\":[]}", &p, &error) && p.leftOut.size() == 2 && p.leftOut[0] == "Bile Titan", "what a preset cannot hold is read");
}

static void TestMerge()
{
    Fields base = F({{"both", "1"}, {"iChanged", "1"}, {"theyChanged", "1"}, {"gone", "1"}, {"reset", "1"}, {"agree", "1"}});
    Fields mine = F({{"both", "2"}, {"iChanged", "2"}, {"theyChanged", "1"}, {"reset", "1"}, {"agree", "5"}, {"onlyMine", "7"}, {"noBase", "1"}});
    Fields theirs = F({{"both", "3"}, {"iChanged", "1"}, {"theyChanged", "3"}, {"gone", "1"}, {"agree", "5.0"}, {"onlyTheirs", "8"}, {"noBase", "2"}});
    merge::Plan plan = merge::Compare(mine, theirs, base);
    Check(Is(plan, "both", State::Conflict, Choice::None), "both changed it: a conflict, undecided");
    Check(Is(plan, "noBase", State::Conflict, Choice::None), "different with nothing in common yet: a conflict");
    Check(Is(plan, "iChanged", State::Kept, Choice::Mine), "only I changed it: mine is kept");
    Check(Is(plan, "theyChanged", State::Update, Choice::Theirs), "only they changed it: theirs is taken");
    Check(Is(plan, "onlyTheirs", State::Add, Choice::Theirs), "new from them: taken");
    Check(Is(plan, "gone", State::Conflict, Choice::None), "gone here since the last merge: asked");
    Check(Is(plan, "reset", State::Removed, Choice::Mine), "they reset it: shown, mine stays");
    Check(RowOf(plan, "onlyMine") == nullptr && RowOf(plan, "agree") == nullptr && plan.same == 1, "my own changes and equal ones are left alone");
    Check(plan.Unresolved() == 3 && plan.rows[0].state == State::Conflict, "conflicts are counted and come first");
    Fields taken = plan.Taken();
    Check(taken.size() == 2 && taken.count("theyChanged") && taken.count("onlyTheirs"), "an undecided conflict is never written");

    for (auto& r : plan.rows) if (r.state == State::Conflict) r.choice = r.key == "both" ? Choice::Theirs : Choice::Mine;
    Check(plan.Unresolved() == 0 && plan.Taken()["both"].value == "3" && !plan.Taken().count("noBase"), "each conflict goes the way it was decided");
    mine["noBase"].value = "4";
    merge::Plan again = merge::Compare(mine, theirs, base);
    merge::KeepChoices(plan, &again);
    Check(Is(again, "both", State::Conflict, Choice::Theirs) && Is(again, "noBase", State::Conflict, Choice::None), "a decision lapses when the value under it changes");
}

/* Lobbies joined by a perfect wire. */
struct Net
{
    struct Node { lobby::Lobby lobby; bool in = true; std::vector<std::string> log; };
    std::vector<std::unique_ptr<Node>> nodes;
    uint64_t now = 1000;
    bool wire = true;
    size_t biggest = 0;
    std::function<bool(const std::string&)> loses; /* a message the wire takes and loses */

    explicit Net(int count)
    {
        for (int i = 0; i < count; i++) Join();
    }
    void Join()
    {
        size_t me = nodes.size();
        nodes.push_back(std::make_unique<Node>());
        nodes[me]->lobby.name = "P" + std::to_string(me + 1);
        nodes[me]->lobby.log = [node = nodes[me].get()](const std::string& line) { node->log.push_back(line); };
        nodes[me]->lobby.send = [this, me](uint64_t to, const std::string& data) {
            if (!wire) return false;
            biggest = std::max(biggest, data.size());
            if (loses && loses(data)) return true;
            for (size_t i = 0; i < nodes.size(); i++)
                if (i != me && nodes[i]->in && (to == lobby::EVERYONE || to == i + 1)) nodes[i]->lobby.Message(me + 1, data.data(), data.size(), now);
            return true;
        };
    }
    void Run(int seconds) { for (int i = 0; i < seconds * 50; i++) { now += 20; for (auto& n : nodes) n->lobby.Tick(now, n->in); } }
    /* The lines of a player's log that hold the text. */
    int Logged(int i, const std::string& text) const
    {
        int n = 0;
        for (auto& line : nodes[(size_t)i]->log) n += line.find(text) != std::string::npos;
        return n;
    }
    lobby::Lobby& operator[](int i) { return nodes[(size_t)i]->lobby; }
};

static void TestOffers()
{
    Net net(3);
    net.Run(1);
    Check(net[0].Peers().size() == 2 && net[0].NameOf(2) == "P2", "players find each other");
    Fields big;
    for (int i = 0; i < 1500; i++) big["key" + std::to_string(i)] = {std::to_string(i), "A label of some length " + std::to_string(i)};
    Check(net[0].SendChanges(big).empty(), "changes are sent");
    Check(!net[0].SendChanges(big).empty(), "one at a time");
    net.Run(10);
    Check(net[1].Offers().count(1) && net[1].Offers().at(1)->fields.size() == 1500 && net[2].Offers().count(1), "everyone gets all of them");
    Check(net.biggest <= 1024, "no message is over the channel's limit");
    lobby::OfferPtr offer = net[1].Offers().at(1);
    net[1].Merged(offer);
    net.Run(1);
    Check(net[1].Offers().empty() && net[1].Base(1).size() == 1500 && net[0].Base(2).size() == 1500 && net[0].Base(3).empty(), "a merge gives both sides a base, and only them");
    Fields later = big;
    later["key7"].value = "777";
    merge::Plan plan = merge::Compare(big, later, net[1].Base(1));
    Check(plan.rows.size() == 1 && plan.rows[0].state == State::Update, "the next change merges without a conflict");
    net[2].Dismiss(net[2].Offers().at(1));
    Check(net[2].Offers().empty() && net[2].Base(1).empty(), "a dismissed offer leaves no base");
    net.wire = false;
    net[0].SendChanges(big);
    net.Run(17);
    Check(net[0].Sending() < 0, "a dead link is given up on");
}

static void TestForce()
{
    Fields mine = F({{"a", "1"}});
    using lobby::Phase;
    {
        Net net(3);
        net.Run(1);
        Check(net[1].AskForce(mine).empty(), "anyone can ask, not only the host");
        net.Run(7);
        Check(net[0].Current().phase == Phase::Voting && net[2].Current().offer->from == 2, "everyone is asked");
        net[0].Answer(true);
        net.Run(20);
        Check(net[0].Current().phase == Phase::Voting && net[1].Current().phase == Phase::Voting, "one yes of two is not enough");
        net[2].Answer(true);
        net.Run(1);
        Check(net[0].Current().phase == Phase::Apply && net[1].Current().phase == Phase::Apply && net[2].Current().phase == Phase::Apply, "all agreed: it goes ahead");
        net[0].ForceApplied();
        net.Run(1);
        Check(net[1].Current().done.at(1) && !net[1].Current().done.at(3) && net[1].Base(1).size() == 1, "who has applied it is shown");
    }
    {
        Net net(3);
        net.Run(1);
        net[0].AskForce(mine);
        net.Run(2);
        net[1].Answer(true);
        net[2].Answer(false);
        net.Run(8);
        Check(net[0].Current().phase == Phase::None && net[1].Current().phase == Phase::None, "one no stops it for everyone");
    }
    {
        Net net(2);
        net.Run(1);
        net[0].AskForce(mine);
        net.Run(1);
        net[1].Answer(true);
        net.Join();
        net.Run(8);
        Check(net[0].Current().phase == Phase::None && net[1].Current().phase == Phase::None, "a player who joins during the vote stops it");
    }
    {
        Net net(3);
        net.Run(1);
        net[0].AskForce(mine);
        net.Run(1);
        net[1].Answer(true);
        net.nodes[2]->in = false;
        net.Run(20);
        Check(net[0].Current().phase == Phase::None && net[1].Current().phase == Phase::None, "a player who leaves during the vote stops it");
    }
    {
        Net net(3);
        net.Run(1);
        net[0].AskForce(mine);
        net[1].AskForce(mine);
        net.Run(8);
        bool applied = false;
        int asking = 0;
        for (int i = 0; i < 3; i++) { applied |= net[i].Current().phase == Phase::Apply; asking += net[i].Current().mine; }
        Check(!applied && asking <= 1, "two asked at once: one vote at most is left, and it still needs every yes");
    }
    {
        Net net(3);
        net.Run(1);
        net[0].AskForce(mine);
        net.Run(1);
        uint32_t id = net[1].Current().offer->id;
        std::string go = {'E', 'S', (char)wire::PROTOCOL, 6, (char)id, 0, 0, 0};
        net[1].Message(1, go.data(), go.size(), net.now);
        Check(net[1].Current().phase == Phase::Voting, "a go-ahead without my own yes is ignored");
        net[1].Answer(true);
        net[1].Message(3, go.data(), go.size(), net.now);
        Check(net[1].Current().phase == Phase::Voting, "a go-ahead from anyone but who asked is ignored");
        net.Run(200);
        Check(net[0].Current().phase == Phase::None && net[1].Current().phase == Phase::None, "no answer runs out");
    }
}

static void TestSends()
{
    preset::Fields first, second;
    first["a"] = {"1", "A"};
    second["a"] = {"2", "A"};
    second["b"] = {"3", "B"};
    Net net(2);
    net.Run(1);
    Check(net[0].Unsent(first) == 1, "nothing sent yet: every change is unsent");
    net[0].SendChanges(first);
    net.Run(2);
    Check(net[0].Unsent(first) == 0 && net[0].Unsent(second) == 2 && net[0].Unsent({}) == 1, "changed, new and reset since the send are counted");
    lobby::OfferPtr reviewed = net[1].Offers().begin()->second;
    net[0].SendChanges(second);
    net.Run(2);
    net[1].Merged(reviewed);
    net.Run(1);
    Check(net[0].Base(net[1].Offers().empty() ? 0 : 2).count("a") && net[0].Base(2).at("a").value == "1", "the merge of the send before the newest counts for its sender");
    Check(net[1].Offers().size() == 1 && net[1].Offers().begin()->second->fields.size() == 2, "and the newest still waits");
    net[1].AskForce(first);
    net.Run(1);
    net[0].Answer(true);
    net.Run(8);
    net[0].ForceApplied();
    Check(net[0].Unsent(first) == 0 && net[1].Unsent(first) == 0, "after a force-apply everyone has the same");
}

static void TestMute()
{
    preset::Fields mine;
    mine["a"] = {"1", "A"};
    Net net(3);
    net.Run(1);
    net[0].SendChanges(mine);
    net.Run(2);
    net[1].Mute(1, true);
    Check(net[1].Offers().empty() && net[2].Offers().size() == 1, "muting drops what they sent, for this player only");
    net[0].SendChanges(mine);
    net[2].SendChanges(mine);
    net.Run(3);
    Check(net[1].Offers().size() == 1 && net[1].Offers().count(3), "only the muted player's sends stay out");
    net[0].AskForce(mine);
    net.Run(3);
    Check(net[0].Current().phase == lobby::Phase::None && net[1].Current().phase == lobby::Phase::None, "their force-apply is refused unasked");
    net[1].Mute(1, false);
    net[0].AskForce(mine);
    net.Run(2);
    Check(net[1].Current().phase == lobby::Phase::Voting, "unmuted, they can ask again");
    net[1].Mute(1, true);
    net.Run(2);
    Check(net[0].Current().phase == lobby::Phase::None, "muting during the vote is a no");
}

static void TestParts()
{
    Net net(2);
    net.Run(1);
    Fields all = F({{"a", "1"}, {"b", "1"}, {"c", "1"}});
    net[0].SendChanges(all);
    net.Run(2);
    net[1].Merged(net[1].Offers().at(1));
    net.Run(1);
    Fields later = F({{"a", "2"}, {"b", "2"}, {"c", "1"}});
    net[0].SendChanges(F({{"a", "2"}}), true);
    net.Run(2);
    lobby::OfferPtr offer = net[1].Offers().at(1);
    Check(offer->part, "a part of the changes goes out");
    Check(net[0].Unsent(later) == 1, "the rest is still unsent");
    merge::Plan plan = merge::Compare(all, offer->fields, net[1].Base(1), offer->part);
    Check(plan.rows.size() == 1 && Is(plan, "a", State::Update, Choice::Theirs), "what a part leaves out is not taken for a reset");
    net[1].Merged(offer);
    net.Run(1);
    Check(net[1].Base(1).size() == 3 && net[1].Base(1).at("a").value == "2" && net[0].Base(2).size() == 3, "its merge goes into the base on both sides");
    net[0].SendChanges(F({{"a", "2"}, {"b", "2"}}));
    net.Run(2);
    offer = net[1].Offers().at(1);
    plan = merge::Compare(later, offer->fields, net[1].Base(1), offer->part);
    Check(Is(plan, "c", State::Removed, Choice::Mine) && plan.Resets().empty(), "a whole send without a field: they reset it, mine stays");
    for (auto& r : plan.rows) if (r.key == "c") r.choice = Choice::Theirs;
    Check(plan.Resets().size() == 1 && !plan.Taken().count("c"), "unless the player says so");
    preset::Preset p;
    std::string error, text = preset::Write("x", plan.Taken(), plan.Resets());
    Check(preset::Read(text, &p, &error) && text.find("\"reset\": [\"c\"]") != std::string::npos, "and the preset for the editor names it");
    Check(merge::GroupOf("AR-23 \xC2\xB7 Damage") == "AR-23" && merge::RestOf("AR-23 \xC2\xB7 Damage") == "Damage" && merge::GroupOf("x") == "Other", "a label's item and field");
}

/* What each player has is counted on its own: one who comes late has nothing, and what I took from one is no news to them. */
static void TestUnsent()
{
    Net net(3);
    net.nodes[2]->in = false;
    net.Run(1);
    Fields all = F({{"a", "1"}, {"b", "2"}});
    net[0].SendChanges(all);
    net.Run(2);
    Check(net[0].Unsent(all) == 0 && net[0].Sent("a", "1"), "everyone here has it");
    net.nodes[2]->in = true;
    net.Run(2);
    Check(net[0].UnsentTo(2, all) == 0 && net[0].UnsentTo(3, all) == 2 && net[0].Unsent(all) == 2 && !net[0].Sent("a", "1"), "one who came later has not");
    size_t before = net[1].History().size();
    Check(net[0].SendChanges(all, false, 3).empty(), "it goes to them alone");
    net.Run(2);
    Check(net[0].Unsent(all) == 0 && net[2].Offers().count(1) == 1 && net[1].History().size() == before, "it reaches them, and nobody else");
    net[2].Merged(net[2].Offers().at(1), {"b"});
    net.Run(1);
    Check(net[0].Base(3).size() == 1 && net[0].Base(3).count("a"), "their merge of it counts, but for what they kept");
    Check(net[2].UnsentTo(1, all) == 0, "what they took from me is no news to me");
    Fields kept = F({{"a", "1"}, {"b", "9"}});
    Check(net[2].UnsentTo(1, kept) == 1, "what they kept is");
    net[2].SendChanges(kept, false, 1);
    net.Run(2);
    Check(net[2].UnsentTo(1, kept) == 0, "once");
    net[0].Merged(net[0].Offers().at(3), {"b"});
    Check(net[0].UnsentTo(3, all) == 0, "and mine, which they had, is not sent again");
    net.nodes[2]->in = false;
    net.Run(20);
    net.nodes[2]->in = true;
    net.Run(2);
    Check(net[0].UnsentTo(3, all) == 2, "gone and back: they are given it again");
}

static void TestVersions()
{
    Net net(2);
    net.Run(1);
    Check(net[0].Peers().at(2).version == VERSION, "each knows the other's version");
    std::string old = {'E', 'S', 1, 1, 0, 0, 0, 0, 'Z'};
    for (int i = 0; i < 5; i++) net[0].Message(9, old.data(), old.size(), net.now);
    Check(net.Logged(0, "player 9 has another version of Editor Sync") == 1 && !net[0].Peers().count(9), "one that speaks another protocol is told of, once");
    Check(net[0].History().size() == 1 && net[0].History()[0].text.find("Player 0009 has another version") == 0, "and it is in the history");
}

constexpr char BEGIN = 2, CHUNK = 3;
static Fields Big()
{
    Fields big;
    for (int i = 0; i < 200; i++) big["key" + std::to_string(i)] = {std::to_string(i), "A label of some length"};
    return big;
}

static void TestTransferLog()
{
    Net net(2);
    net.Run(1);
    Fields big = Big();
    net[0].SendChanges(big);
    net.Run(3);
    std::string out, in;
    for (auto& line : net.nodes[0]->log) if (line.find("send 1 going out: ") == 0) out = line.substr(18);
    for (auto& line : net.nodes[1]->log) if (line.find("send 1 from player 1 is here: ") == 0) in = line.substr(30);
    Check(!out.empty() && out == in && out.find("200 fields, ") == 0, "both sides log a send's ID, fields, size and hash alike");

    auto sendLosing = [&](char type, char index) {
        net.loses = [=, lost = false](const std::string& m) mutable { return !lost && (lost = m[3] == type && (type == BEGIN || m[8] == index)); };
        net[0].SendChanges(big);
        net.Run(3);
        net.loses = nullptr;
        net.Run(3);
    };
    sendLosing(CHUNK, 1);
    Check(net.Logged(1, "send 2 from player 1 dropped: piece 1 is missing, piece 2 came") == 1 && net.Logged(1, "send 2 from player 1 is here: 200 fields") == 1, "a lost piece is logged once, and the send comes again");
    sendLosing(BEGIN, 0);
    Check(net.Logged(1, "send 3 from player 1 dropped: its start is missing") == 1 && net.Logged(1, "send 3 from player 1 is here") == 1, "a lost start too");
    int last = (int)(preset::Pack(big).size() - 1) / 960;
    sendLosing(CHUNK, (char)last);
    net.Run(60);
    Check(net.Logged(1, "send 4 from player 1 dropped: piece " + std::to_string(last) + " never came") == 1 && net.Logged(1, "send 4 from player 1 is here") == 1, "and a lost last piece");
    net.loses = [](const std::string& m) { return m[3] == CHUNK && m[8] == 1; };
    net[0].SendChanges(big);
    net.Run(30);
    net.loses = nullptr;
    Check(net.Logged(0, "send 5 to player 2 going out") == 2 && net.Logged(0, "missed a piece of 5: not sent again") == 1, "a piece that is always lost is not sent for ever");

    auto begin = [&](char id, uint32_t bytes, char hash) {
        std::string m = {'E', 'S', (char)wire::PROTOCOL, BEGIN, id, 0, 0, 0, 0};
        for (int i = 0; i < 4; i++) m += (char)(bytes >> (8 * i) & 0xFF);
        m += {hash, 0, 0, 0};
        net[1].Message(1, m.data(), m.size(), net.now);
    };
    begin(50, 1u << 30, 0);
    Check(net.Logged(1, "send 50 from player 1 dropped: too big, 1073741824 bytes") == 1, "one that is too big is logged");
    begin(51, 1, 7);
    std::string chunk = {'E', 'S', (char)wire::PROTOCOL, CHUNK, 51, 0, 0, 0, 0, 0, 0, 0, 'x'};
    net[1].Message(1, chunk.data(), chunk.size(), net.now);
    Check(net.Logged(1, "send 51 from player 1 dropped: wrong hash, 1 bytes") == 1, "a wrong hash is logged");
    net[1].Mute(1, true);
    sendLosing(0, 0);
    Check(net.Logged(1, "send 6 from player 1 dropped: its sender is muted") == 1 && net.Logged(1, "send 6 ") == 1, "a muted player's send is logged, once");
}

static void TestVoteLog()
{
    Fields mine = F({{"a", "1"}});
    Net net(3);
    net.Run(1);
    net[0].AskForce(mine);
    net.Run(2);
    net[1].Answer(true);
    net[2].Answer(true);
    net.Run(8);
    net[1].ForceApplied();
    net.Run(1);
    Check(net.Logged(0, "player 2 votes yes on force-apply 1") == 1 && net.Logged(0, "player 3 votes yes on force-apply 1") == 1, "the one who asked logs each vote");
    Check(net.Logged(1, "this player's vote on force-apply 1 from player 1: yes") == 1, "each player logs their own");
    Check(net.Logged(0, "force-apply 1 from this player goes ahead") == 1 && net.Logged(1, "force-apply 1 from player 1 goes ahead") == 1, "everyone logs that it goes ahead");
    Check(net.Logged(0, "player 2 has applied force-apply 1") == 1, "and who has applied it");
    net[0].StopForce();
    net[2].ForceApplied();
    net.Run(1);
    net[0].AskForce(mine);
    net.Run(2);
    net[1].Answer(false);
    net.Run(2);
    Check(net.Logged(0, "force-apply 2 from this player is over: player 2 refused") == 1 && net.Logged(2, "force-apply 2 from player 1 is over: ") == 1, "why it stopped is logged");
    net[0].AskForce(mine);
    net.Run(2);
    net[1].Answer(true);
    net.Run(200);
    Check(net.Logged(0, "force-apply 3 from this player is over: Not everyone answered, so nothing changes (no answer from player 3)") == 1, "and who did not answer");
}

static void TestLogKeepsOut()
{
    Fields mine = F({{"a", "1"}});
    Net net(3);
    const char* names[] = {"Zoe-Steam", "Yan-Steam", "Xia-Steam"};
    for (int i = 0; i < 3; i++) net[i].name = names[i];
    net.Run(5);
    Check(net[0].NameOf(2) == "Yan-Steam", "the panel keeps the names");
    size_t before = net.nodes[1]->log.size();
    net.Run(300);
    Check(net.nodes[1]->log.size() == before, "nothing happens, nothing is logged");

    net[0].SendChanges(mine);
    net.Run(2);
    net[1].Merged(net[1].Offers().at(1));
    net[2].Dismiss(net[2].Offers().at(1));
    for (bool yes : {true, false})
    {
        net[0].AskForce(mine);
        net.Run(2);
        net[1].Answer(true);
        net[2].Answer(yes);
        net.Run(8);
        net[1].ForceApplied();
        net[2].ForceApplied();
        net.Run(1);
        net[0].StopForce();
    }
    net[1].Mute(1, true);
    net[1].Mute(1, false);
    net[0].AskForce(mine);
    net.Run(1);
    net.Join();
    net[3].name = "Wim-Steam";
    net.Run(3);
    net[0].AskForce(mine);
    net.Run(1);
    net.nodes[2]->in = false;
    net.Run(20);
    net[0].SendChanges(mine);
    net.wire = false;
    net.Run(40);
    int lines = 0, named = 0;
    for (auto& n : net.nodes) for (auto& line : n->log) { lines++; named += line.find("Steam") != std::string::npos; }
    Check(lines > 50 && named == 0, "no name reaches the log");
    Check(net.Logged(0, " is over: player 4 joined during the vote") == 1 && net.Logged(0, " is over: player 3 left") == 1, "who joined or left is logged by ID");

    size_t at = net.nodes[1]->log.size();
    int notes = net[1].NoteCount();
    net[1].Mute(1, true);
    net[1].Mute(3, true);
    Check(net[1].NoteCount() == notes + 2 && net.nodes[1]->log.size() == at + 2, "two notes at once are both logged");
}

/* A player's settings, with merges applied to them and undone. */
struct Game
{
    undo::Steps steps;
    Fields mine;
    int Merge(const char* name, const Fields& to) { Fields was = mine; for (auto& f : to) mine[f.first] = f.second; return steps.Add(name, was, mine); }
    int Replace(const Fields& to) { Fields was = mine; mine = to; return steps.Add("all", was, mine); }
    undo::Change Undo(int id)
    {
        undo::Change change = steps.PlanOf(id, mine);
        for (auto& f : change.fields) mine[f.first] = f.second;
        for (auto& key : change.resets) mine.erase(key);
        if (change.moves) steps.Toggle(id);
        return change;
    }
    std::string Is(const char* key) const { auto f = mine.find(key); return f != mine.end() ? f->second.value : "default"; }
};

static void TestUndo()
{
    Game g;
    g.mine = F({{"a", "70"}, {"b", "1"}});
    int one = g.Merge("one", F({{"a", "80"}, {"n", "5"}})), two = g.Merge("two", F({{"a", "90"}, {"b", "2"}}));
    Check(g.Merge("same", F({{"a", "90"}})) == 0 && g.steps.Last()->id == two && g.steps.Of(one)->count == 2, "a merge that changes nothing is no step");
    undo::Change c = g.Undo(one);
    Check(g.Is("a") == "90" && g.Is("n") == "default" && c.later == 1 && c.labels.size() == 1, "undoing the older one leaves what the newer one set");
    g.Undo(two);
    Check(g.Is("a") == "70" && g.Is("b") == "1" && g.steps.Last() == nullptr, "then the newer one goes back to before both");
    g.Undo(one);
    Check(g.Is("a") == "80" && g.Is("n") == "5", "an undo taken back");
    g.Undo(two);
    Check(g.Is("a") == "90" && g.Is("b") == "2", "and the other, both are on again");
    g.Undo(two); g.Undo(one);
    Check(g.Is("a") == "70" && g.mine.size() == 2, "the newest first comes to the same");

    Game h;
    h.mine = F({{"a", "70"}, {"b", "1"}});
    one = h.Merge("one", F({{"a", "80"}, {"b", "2"}}));
    h.mine["a"].value = "85";
    c = h.Undo(one);
    Check(h.Is("a") == "85" && h.Is("b") == "1" && c.later == 1, "what the player changed since stays");
    h.Undo(one);
    h.mine["a"].value = "85";
    two = h.Merge("two", F({{"a", "90"}}));
    h.Undo(two);
    Check(h.Is("a") == "85", "undoing goes back to the player's own change in between");
    h.mine["b"].value = "3";
    Check(!h.Undo(one).moves && h.steps.Of(one)->on && h.Is("a") == "85" && h.Is("b") == "3", "all of it changed since: it stays as it is, and is not marked undone");

    Game r;
    r.mine = F({{"a", "1"}, {"b", "2"}});
    int all = r.Replace(F({{"b", "9"}, {"c", "3"}})), sync = r.Merge("sync", F({{"d", "4"}}));
    r.Undo(all);
    Check(r.Is("a") == "1" && r.Is("b") == "2" && r.Is("c") == "default" && r.Is("d") == "4", "a replace is undone after a merge by SYNC, which stays");
    int line = r.steps.Of(all)->undone;
    Check(line > sync && r.steps.Of(line)->id == all && r.steps.Toggle(all) == 0 && r.steps.Of(line) == nullptr, "the line that says so leads to its step until it is taken back");
}

static void TestVersion()
{
    std::string text(4096, '\0');
    FILE* file = fopen("install/mods/editor-sync/hellforge-mod.json", "rb");
    if (file != nullptr) { text.resize(fread(&text[0], 1, text.size(), file)); fclose(file); }
    Check(text.find(std::string("\"version\": \"") + VERSION + "\"") != std::string::npos, "the version logged is the manifest's (run from editor-sync/)");
}

int main()
{
    TestPreset();
    TestForTheEditor();
    TestMerge();
    TestOffers();
    TestForce();
    TestSends();
    TestMute();
    TestParts();
    TestUnsent();
    TestVersions();
    TestTransferLog();
    TestVoteLog();
    TestLogKeepsOut();
    TestUndo();
    TestVersion();
    printf(g_failed ? "%d FAILED\n" : "all passed\n", g_failed);
    return g_failed != 0;
}
