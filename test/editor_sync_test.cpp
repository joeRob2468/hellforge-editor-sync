/* Editor Sync's merge and lobby, without the game:
 *   c++ -std=c++17 -Wall -Werror -fsanitize=address,undefined test/editor_sync_test.cpp src/preset.cpp src/merge.cpp src/lobby.cpp -o editor_sync_test */
#include <stdio.h>
#include <memory>
#include <vector>
#include "../install/mods/editor-sync/src/lobby.h"
#include "../install/mods/editor-sync/src/merge.h"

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
    struct Node { lobby::Lobby lobby; bool in = true; };
    std::vector<std::unique_ptr<Node>> nodes;
    uint64_t now = 1000;
    bool wire = true;
    size_t biggest = 0;

    explicit Net(int count)
    {
        for (int i = 0; i < count; i++) Join();
    }
    void Join()
    {
        size_t me = nodes.size();
        nodes.push_back(std::make_unique<Node>());
        nodes[me]->lobby.name = "P" + std::to_string(me + 1);
        nodes[me]->lobby.send = [this, me](uint64_t to, const std::string& data) {
            if (!wire) return false;
            biggest = std::max(biggest, data.size());
            for (size_t i = 0; i < nodes.size(); i++)
                if (i != me && nodes[i]->in && (to == lobby::EVERYONE || to == i + 1)) nodes[i]->lobby.Message(me + 1, data.data(), data.size(), now);
            return true;
        };
    }
    void Run(int seconds) { for (int i = 0; i < seconds * 50; i++) { now += 20; for (auto& n : nodes) n->lobby.Tick(now, n->in); } }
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
        std::string go = {'E', 'S', 1, 6, (char)id, 0, 0, 0};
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

int main()
{
    TestPreset();
    TestMerge();
    TestOffers();
    TestForce();
    TestSends();
    TestMute();
    printf(g_failed ? "%d FAILED\n" : "all passed\n", g_failed);
    return g_failed != 0;
}
