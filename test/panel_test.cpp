/* Two players, each with the real F7 panel and F8 requests, a stand-in for the editor, and buttons pressed by their label. */
#include <stdio.h>
#include <string.h>
#include <memory>
#include "panel.h"

static int g_failed;
static files::Mine g_export; /* what the newest EXPORT holds, for a player without the API */
static std::vector<std::string> g_written;

namespace files
{
void Start(const std::string&) {}
Mine ReadMine() { return g_export; }
std::string WriteForImport(const std::string& title, const preset::Fields&, std::string*) { g_written.push_back(title); return "P " + title; }
}

using preset::Fields;

/* What the drawing functions were given, which are plain functions: one screen at a time. */
struct Drawn { float x, y; std::string text; };
static std::vector<Drawn> g_drawn;
static int g_clips;
static void Rect(float, float, float, float, HfColour, HfColour, float) {}
static float TextWidth(const char* s, float size, uint32_t) { return (float)strlen(s) * size * 0.5f; }
static float Text(float x, float y, const char* s, float size, uint32_t face, uint32_t align, HfColour)
{
    float w = TextWidth(s, size, face);
    g_drawn.push_back({align == HF_ALIGN_LEFT ? x + 1 : align == HF_ALIGN_RIGHT ? x - 1 : x, y, s});
    return w;
}
static void ClipPush(float, float, float, float) { g_clips++; }
static void ClipPop() { g_clips--; }

/* An editor with the API. */
struct Desk : editor_link::Link
{
    bool found = true, newer = true, refuse = false, f8 = false;
    Fields saved;
    std::string stuck;                 /* a key it does not take */
    uint32_t number = 1;
    std::vector<std::string> leftOut; /* changes a preset cannot hold */
    std::string backup;                /* what the last apply called its backup */
    int often = 0, over = 0, instead = 0, reads = 0, press = 0;
    std::vector<std::function<void()>> queue;
    editor_link::Bar bar;
    std::vector<editor_link::Tone> tones;

    bool Found() override { return found; }
    bool CanReset() override { return found && newer; }
    bool Changes(uint32_t* out) override { *out = number; return found && newer; }
    editor_link::Theme Look() override { return {}; }
    void Sound(editor_link::Tone tone) override { tones.push_back(tone); }
    bool ShowBar(const editor_link::Bar& b, int* pressed) override { bar = b; *pressed = press; press = 0; return f8; }
    void Poll(uint64_t) override { auto now = std::move(queue); queue.clear(); for (auto& f : now) f(); }
    void Set(const char* key, const char* value) { saved[key] = {value, saved.count(key) ? saved[key].label : std::string("Gun \xC2\xB7 ") + key}; number++; }
    std::string WithLeftOut() const
    {
        std::string text = preset::Write("x", saved), list;
        for (auto& label : leftOut) list += (list.empty() ? "\"" : ", \"") + label + "\"";
        return text.insert(1, "\"left_out\": [" + list + "],");
    }
    void Ask(editor_link::What what, const std::string& text, editor_link::Then then) override
    {
        queue.push_back([=] {
            if (what == editor_link::CHANGES) { reads++; then(true, WithLeftOut()); return; }
            if (refuse) { then(false, "nope"); return; }
            preset::Preset p;
            std::string error;
            preset::Read(text, &p, &error);
            if (what == editor_link::APPLY_INSTEAD) { instead++; saved.clear(); leftOut.clear(); } else over++;
            often += what == editor_link::APPLY_OFTEN;
            size_t name = text.find("\"backup_name\": \"");
            backup = name == std::string::npos ? "" : text.substr(name + 16, text.find('"', name + 16) - name - 16);
            size_t at = text.find("\"reset\": ["), end = at == std::string::npos ? at : text.find(']', at);
            for (auto it = saved.begin(); it != saved.end();)
                if (at != std::string::npos && text.substr(at, end - at).find("\"" + it->first + "\"") != std::string::npos) it = saved.erase(it); else ++it;
            for (auto& f : p.fields) saved[f.first] = f.first == stuck ? preset::Field{"-1", f.second.label} : f.second;
            number++;
            then(true, "ok");
        });
    }
};

struct World;
struct Player
{
    lobby::Lobby lobby;
    Desk desk;
    panel::Panel panel{lobby, desk};
    std::vector<std::string> log;
    bool open = false;
};

struct World
{
    std::vector<std::unique_ptr<Player>> players;
    uint64_t now = 1000;
    HfDraw draw = {};

    explicit World(int count)
    {
        g_export = files::Mine();
        g_written.clear();
        draw.size = sizeof draw; draw.width = 1920; draw.height = 1080; draw.pixels = 1;
        draw.rect = Rect; draw.text = Text; draw.text_width = TextWidth; draw.clip_push = ClipPush; draw.clip_pop = ClipPop;
        static const char* const names[] = {"Kay-Steam", "Jay-Steam", "Zed-Steam"};
        for (int i = 0; i < count; i++)
        {
            players.push_back(std::make_unique<Player>());
            Player* p = players.back().get();
            p->lobby.name = names[i];
            p->lobby.log = [p](const std::string& line) { p->log.push_back(line); };
            p->panel.log = p->lobby.log;
            p->lobby.send = [this, i](uint64_t to, const std::string& data) {
                for (size_t j = 0; j < players.size(); j++)
                    if ((int)j != i && (to == lobby::EVERYONE || to == j + 1)) players[j]->lobby.Message((uint64_t)i + 1, data.data(), data.size(), now);
                return true;
            };
        }
        Run(1);
    }
    Player& operator[](int i) { return *players[(size_t)i]; }
    static panel::Status InLobby() { panel::Status s; s.inLobby = true; return s; }
    void Run(int seconds)
    {
        for (int i = 0; i < seconds * 50; i++)
        {
            now += 20;
            for (auto& p : players) { p->lobby.Tick(now, true); p->panel.Tick(InLobby(), now); }
        }
    }
    HfInput Input() { HfInput in = {}; in.size = sizeof in; in.x = in.y = -1; return in; }
    void Frame(int who, const HfInput& in)
    {
        if (!players[(size_t)who]->open) { players[(size_t)who]->panel.Opened(true); players[(size_t)who]->open = true; }
        g_drawn.clear();
        players[(size_t)who]->panel.Draw(InLobby(), draw, in, 0.1f);
        now += 20;
        for (auto& p : players) { p->lobby.Tick(now, true); p->panel.Tick(InLobby(), now); }
    }
    void Look(int who) { for (int i = 0; i < 4; i++) Frame(who, Input()); }
    void Close(int who) { players[(size_t)who]->panel.Opened(false); players[(size_t)who]->open = false; }
    /* The nth text on the screen that is this, or begins with it. */
    static const Drawn* Find(const std::string& text, int nth = 0)
    {
        for (auto& d : g_drawn) if (d.text.compare(0, text.size(), text) == 0 && nth-- == 0) return &d;
        return nullptr;
    }
    bool Click(int who, const std::string& label, int nth = 0)
    {
        Look(who);
        const Drawn* at = Find(label, nth);
        if (at == nullptr) return false;
        HfInput in = Input();
        in.x = at->x; in.y = at->y; in.pressed = in.down = HF_MOUSE_LEFT;
        Frame(who, in);
        Look(who);
        return true;
    }
    void Type(int who, const std::string& keys)
    {
        for (char c : keys) { HfInput in = Input(); in.keys[0] = (uint32_t)c; in.key_count = 1; Frame(who, in); }
        Look(who);
    }
};

static bool Saw(const std::string& text) { for (auto& d : g_drawn) if (d.text.find(text) != std::string::npos) return true; return false; }
static bool Logged(Player& p, const std::string& text) { for (auto& l : p.log) if (l.find(text) != std::string::npos) return true; return false; }
static void Check(bool ok, const char* what)
{
    printf("%s %s\n", ok ? "  ok  " : "  FAIL", what);
    if (ok) return;
    g_failed++;
    for (auto& d : g_drawn) printf("      | %s\n", d.text.c_str());
}

static void TestMerge()
{
    World w(2);
    Player &a = w[0], &b = w[1];
    a.desk.Set("1", "90"); a.desk.Set("2", "1200");
    b.desk.Set("1", "75"); b.desk.Set("9", "3");
    w.Look(1);
    Check(Saw("2 changes in F8") && Saw("Kay-Steam"), "my changes come from the editor, the other player is listed");
    int reads = b.desk.reads;
    for (int i = 0; i < 100; i++) w.Frame(1, w.Input());
    Check(b.desk.reads == reads, "they are not read again while nothing changes");
    b.desk.Set("9", "3.5");
    w.Look(1);
    Check(b.desk.reads == reads + 1, "and once when something does");
    Check(w.Click(0, "SEND ALL"), "SEND ALL is there");
    w.Run(2);
    w.Look(1);
    Check(Saw("Kay-Steam sent 2 changes"), "the offer is in the list");
    w.Click(1, "REVIEW", 0);
    Check(Saw("CONFLICT") && Saw("Decide 1 conflict first"), "review is open");
    w.Click(1, "MERGE");
    Check(b.desk.over == 0, "no merge while a conflict is open");
    w.Click(1, "CONFLICTS: ALL THEIRS");
    b.desk.saved["9"].value = "4"; /* without a new number: it changes between the last look and the press */
    w.Click(1, "MERGE");
    Check(b.desk.over == 0 && Saw("Your own changes moved on"), "my change moved on after the review: asked to look again");
    w.Click(1, "MERGE");
    w.Run(1);
    w.Look(1);
    Check(b.desk.over == 1 && b.desk.saved["1"].value == "90" && b.desk.saved["2"].value == "1200" && b.desk.saved["9"].value == "4", "merged, my other change kept");
    Check(Saw("merged and saved") && b.lobby.Offers().empty() && g_written.empty(), "says so, the offer is done, no file needed");
    Check(Logged(b, "panel: merging send 1 from player 1: 1 new, 0 updated, 1 in conflict, 0 kept, 0 reset by them, 0 the same; 2 taken"), "the merge's counts are logged");

    b.desk.Set("7", "7");
    Check(w.Click(1, "UNDO"), "UNDO is there");
    w.Run(1);
    Check(b.desk.saved["1"].value == "75" && !b.desk.saved.count("2") && b.desk.saved["9"].value == "4" && b.desk.saved["7"].value == "7", "it puts back what the merge touched, and only that");
    w.Click(1, "UNDO");
    w.Run(1);
    Check(b.desk.saved["1"].value == "90" && b.desk.saved["2"].value == "1200", "and once more takes it forward again");

    a.desk.saved.erase("2"); a.desk.number++;
    w.Look(0);
    w.Click(0, "SEND ALL");
    w.Run(2);
    w.Click(1, "REVIEW");
    Check(Saw("THEY RESET"), "a field they reset is shown");
    w.Click(1, "MERGE");
    w.Run(1);
    Check(b.desk.saved.count("2") == 1, "and mine stays unless I say so");
    w.Click(0, "SEND ALL");
    w.Run(2);
    w.Click(1, "REVIEW");
    b.desk.newer = false;
    w.Look(1);
    b.desk.newer = true;
}

static void TestReset()
{
    World w(2);
    Player &a = w[0], &b = w[1];
    for (const char* key : {"1", "2"}) { a.desk.Set(key, "5"); b.desk.Set(key, "5"); }
    w.Click(0, "SEND ALL");
    w.Run(2);
    w.Click(1, "REVIEW");
    Check(Saw("You already have all of these changes"), "nothing to merge is said");
    w.Click(1, "MERGE");
    w.Run(1);
    a.desk.saved.erase("2"); a.desk.number++;
    w.Click(0, "SEND ALL");
    w.Run(2);
    w.Click(1, "REVIEW");
    b.desk.newer = false;
    w.Look(1);
    Check(Saw("reset it in F8 to match"), "an editor that cannot reset a field: said so");
    b.desk.newer = true;
    w.Click(1, "THEIRS", 1); /* the item's own, after the column's title */
    w.Click(1, "MERGE");
    w.Run(1);
    Check(!b.desk.saved.count("2") && b.desk.saved.count("1") && b.desk.over == 1, "THEIRS resets it");
    w.Click(1, "UNDO");
    w.Run(1);
    Check(b.desk.saved["2"].value == "5", "UNDO brings it back");
}

static void TestChoose()
{
    World w(2);
    Player &a = w[0], &b = w[1];
    a.desk.Set("damage", "1"); a.desk.Set("recoil", "2"); a.desk.Set("ammo", "3");
    w.Look(0);
    w.Click(0, "CHOOSE WHAT TO SEND");
    Check(Saw("SEND 3 CHOSEN") && Saw("3 of 3"), "it opens with everything not sent yet");
    w.Click(0, "CHOOSE NONE");
    Check(Saw("SEND 0 CHOSEN"), "none");
    w.Click(0, "Search");
    w.Type(0, "RECO");
    Check(Saw("recoil") && !Saw("damage"), "the search finds by what is typed");
    const Drawn* row = World::Find("recoil");
    HfInput in = w.Input();
    in.x = row ? row->x - 30 : -1; in.y = row ? row->y : -1; in.pressed = in.down = HF_MOUSE_LEFT;
    w.Frame(0, in);
    w.Look(0);
    Check(Saw("SEND 1 CHOSEN"), "one is ticked");
    w.Click(0, "Add a note");
    w.Type(0, "LESS KICK\b");
    w.Click(0, "SEND 1 CHOSEN");
    w.Run(2);
    w.Look(1);
    Check(b.lobby.Offers().size() == 1 && b.lobby.Offers().at(1)->part && b.lobby.Offers().at(1)->note == "less kic", "only that goes out, with the note");
    Check(Saw("sent 1 change, part of theirs") && Saw("\"less kic\""), "and shows as a part");
    w.Look(0);
    Check(Saw("2 changes not sent yet"), "the rest is still to send");
}

static void TestForce()
{
    World w(2);
    Player &a = w[0], &b = w[1];
    a.desk.Set("5", "1");
    b.desk.Set("6", "1"); b.desk.Set("5", "3");
    w.Look(0);
    w.Click(0, "REQUEST FORCE-APPLY");
    Check(a.lobby.Current().phase == lobby::Phase::None && w.Click(0, "ASK EVERYONE NOW?"), "asking takes two presses");
    w.Run(2);
    w.Click(1, "SEE WHAT CHANGES");
    Check(Saw("TO DEFAULT") && Saw("REPLACED") && Saw("What Kay-Steam's settings would change for you"), "the preview says what would change");
    Check(b.desk.instead == 0, "nothing yet");
    w.Click(1, "AGREE");
    w.Run(8);
    Check(b.desk.instead == 1 && b.desk.saved.size() == 1 && b.desk.saved["5"].value == "1", "agreed: applied over everything");
    Check(b.lobby.Current().phase == lobby::Phase::None, "and over");
    w.Click(1, "UNDO");
    w.Run(1);
    Check(b.desk.saved.size() == 2 && b.desk.saved["6"].value == "1" && b.desk.saved["5"].value == "3", "UNDO brings all of mine back");

    a.lobby.StopForce();
    b.desk.refuse = true;
    w.Click(0, "REQUEST FORCE-APPLY");
    w.Click(0, "ASK EVERYONE NOW?");
    w.Run(2);
    w.Click(1, "AGREE");
    w.Run(8);
    w.Look(1);
    Check(g_written.size() == 1 && Saw("Press IMPORT on"), "the editor refuses: the steps are shown");
    w.Click(1, "I PRESSED APPLY");
    a.lobby.StopForce();
    b.desk.refuse = false;
    b.desk.stuck = "5";
    w.Run(1);
    w.Click(0, "REQUEST FORCE-APPLY");
    w.Click(0, "ASK EVERYONE NOW?");
    w.Run(2);
    w.Click(1, "AGREE");
    w.Run(8);
    Check(Logged(b, "panel: did not take: 5 (is -1, not 1)"), "a field that did not take is named in the log");
}

/* Changes no preset can hold: said before a yes, on the panel and in F8. */
static void TestGap()
{
    World w(2);
    Player &a = w[0], &b = w[1];
    a.desk.Set("5", "1"); b.desk.Set("5", "3");
    b.desk.leftOut = {"Bile Titan \xC2\xB7 Family", "Patrol \xC2\xB7 Size"};
    b.desk.number++;
    w.Look(1);
    Check(Saw("2 more changes can't be sent or backed up") && Logged(b, "2 changes cannot be sent or backed up: Bile Titan"), "they are counted on the panel and named in the log");
    a.lobby.AskForce(a.desk.saved);
    w.Run(2);
    w.Look(1);
    Check(Saw("gone for good: Bile Titan") && Saw("AGREE"), "the vote names them");
    w.Click(1, "AGREE");
    w.Run(8);
    Check(b.desk.instead == 0 && a.lobby.Current().phase == lobby::Phase::Voting, "the first press only warns");
    w.Look(1);
    Check(w.Click(1, "AGREE AND LOSE 2"), "the button says so");
    w.Run(8);
    Check(b.desk.instead == 1 && b.desk.backup == "Before a force-apply", "the second one agrees");
    a.lobby.StopForce();
    w.Close(1);
    b.desk.leftOut = {"Patrol \xC2\xB7 Size"};
    b.desk.number++;
    b.desk.f8 = true;
    w.Run(10);
    a.lobby.AskForce(a.desk.saved);
    w.Run(2);
    Check(b.desk.bar.text.find("You would lose 1 change, 1 for good (no backup). Kay-Steam asks") == 0, "and F8 says it too");
}

static void TestInEditor()
{
    World w(2);
    Player &a = w[0], &b = w[1];
    a.desk.Set("1", "90"); b.desk.Set("1", "7");
    b.desk.f8 = true;
    a.lobby.SendChanges(a.desk.saved, false, "try it");
    w.Run(2);
    Check(b.desk.bar.yes == "REVIEW" && b.desk.bar.yesClosesEditor && b.desk.bar.text.find("\"try it\"") != std::string::npos && !b.panel.WantsNotice(), "F8 open: asked there, no second notice");
    uint32_t id = b.desk.bar.id;
    b.desk.press = 2;
    w.Run(1);
    Check(b.desk.bar.text.empty() && b.lobby.Offers().size() == 1 && !b.panel.TakeOpen(), "LATER: quiet, still in the list");
    a.lobby.SendChanges(a.desk.saved);
    w.Run(2);
    Check(b.desk.bar.yes == "REVIEW" && b.desk.bar.id != id, "a newer one asks again");
    b.desk.press = 1;
    w.Run(1);
    Check(b.panel.TakeOpen() && !b.panel.TakeOpen(), "REVIEW opens the panel once");
    b.desk.f8 = false;
    w.Look(1);
    Check(Saw("CONFLICT"), "on the review");
    w.Close(1);
    b.desk.f8 = true;
    a.lobby.AskForce(a.desk.saved);
    w.Run(2);
    Check(b.desk.bar.yes == "AGREE" && !b.desk.bar.yesClosesEditor, "a vote comes before an offer");
    Check(b.desk.bar.text.find("You would lose 1 change") != std::string::npos, "says what a yes costs");
    b.desk.press = 1;
    w.Run(8);
    Check(b.desk.instead == 1 && b.desk.saved["1"].value == "90", "AGREE in F8 is a vote, and it is applied");
    Check(b.desk.bar.text.find("applied and saved") != std::string::npos && b.desk.bar.yes.empty(), "and says so there");
    a.lobby.StopForce();
    w.Run(10);
    a.lobby.AskForce(a.desk.saved);
    w.Run(2);
    b.desk.press = 2;
    w.Run(8);
    Check(b.desk.instead == 1, "REFUSE in F8 stops it");
    Check(Logged(b, "panel: AGREE pressed in F8") && Logged(b, "panel: REFUSE pressed in F8") && Logged(b, "panel: LATER pressed in F8"), "the presses are logged");
}

static void TestAuto()
{
    World w(2);
    Player &a = w[0], &b = w[1];
    a.desk.Set("1", "1"); a.desk.Set("2", "1");
    b.desk.Set("2", "9");
    w.Run(1);
    w.Click(0, "AUTO-SEND: OFF");
    w.Run(4);
    Check(b.lobby.Offers().size() == 1 && b.desk.over == 0, "AUTO-SEND sends, and nothing is merged without a yes");
    w.Click(1, "AUTO-MERGE: OFF");
    w.Run(2);
    Check(b.desk.over == 1 && b.desk.saved["1"].value == "1" && b.desk.saved["2"].value == "9", "AUTO-MERGE takes what does not conflict, and leaves what does");
    Check(b.desk.often == 1 && b.desk.backup == "Before AUTO-MERGE", "with one named backup for all in a row");
    Check(b.lobby.Offers().size() == 1, "the conflict waits for a review");
    w.Click(1, "REVIEW");
    w.Click(1, "CONFLICTS: ALL MINE");
    w.Click(1, "MERGE");
    w.Run(1);
    a.desk.Set("1", "2");
    w.Run(6);
    Check(b.desk.saved["1"].value == "2" && b.lobby.Offers().empty(), "a later change arrives by itself");
    b.desk.Set("1", "50");
    w.Run(1);
    a.desk.Set("1", "3");
    w.Run(6);
    Check(b.desk.saved["1"].value == "50" && b.lobby.Offers().size() == 1, "one this player changed too is never overwritten");

    World both(2);
    for (int i : {0, 1}) { both.Click(i, i == 0 ? "AUTO-MERGE: OFF" : "AUTO-MERGE: OFF"); both.Click(i, "AUTO-SEND: OFF"); }
    both[0].desk.Set("a", "1");
    both.Run(8);
    both[1].desk.Set("b", "1");
    both.Run(8);
    size_t lines = both[0].log.size();
    both.Run(60);
    Check(both[0].desk.saved.size() == 2 && both[1].desk.saved.size() == 2, "both ways: both have both");
    Check(both[0].log.size() == lines, "and then it is quiet");
    both.Click(0, "MUTE");
    both[1].desk.Set("c", "1");
    both.Run(8);
    Check(!both[0].desk.saved.count("c"), "a muted player's changes do not merge");
}

/* AUTO-SEND brings one who comes later up to date, and then is quiet. */
static void TestLate()
{
    World w(3);
    Player &a = w[0], &c = w[2];
    std::unique_ptr<Player> away = std::move(w.players[2]);
    w.players.pop_back();
    a.desk.Set("1", "1");
    w.Run(20);
    w.Click(0, "AUTO-SEND: OFF");
    w.Run(4);
    Check(a.lobby.Peers().size() == 1 && w[1].lobby.Offers().size() == 1, "sent to who is here");
    int reads = a.desk.reads;
    w.players.push_back(std::move(away));
    w.Run(8);
    Check(c.lobby.Offers().size() == 1 && c.lobby.Offers().at(1)->fields.size() == 1, "one who came later has it too");
    size_t lines = a.log.size();
    w.Run(30);
    Check(a.log.size() == lines && a.desk.reads <= reads + 2, "once, and then it is quiet");
}

/* A note as another keyboard types it. */
static void TestTyping()
{
    World w(2);
    w[0].desk.Set("1", "1");
    w.Click(0, "Add a note");
    w.Type(0, "AB");
    Check(Saw("ab"), "without a layout: plain letters");
    w[0].panel.TypeWith([](uint32_t key) { return key == 'A' ? std::string("\xC3\x89") : key == 'B' ? std::string("Q!") : key == 'C' ? std::string("\x03") : std::string(); });
    w.Type(0, "ABCA");
    Check(Saw("ab\xC3\x89Q!\xC3\x89"), "with one: capitals, signs and accents, no control characters");
    w.Type(0, "\b\b");
    Check(Saw("ab\xC3\x89Q") && !Saw("ab\xC3\x89Q!"), "Backspace takes whole characters");
    w.Type(0, std::string(90, 'A'));
    w.Click(0, "SEND ALL");
    w.Run(2);
    const std::string note = w[1].lobby.Offers().begin()->second->note;
    Check(note.size() <= wire::MAX_NOTE && note.compare(0, 5, "ab\xC3\x89Q") == 0, "it arrives, cut between characters");
}

static void TestByHand()
{
    World w(2);
    Player &a = w[0], &b = w[1];
    b.desk.found = false;
    a.lobby.SendChanges({{"1", {"5", "Gun \xC2\xB7 1"}}});
    w.Run(2);
    g_export.any = true;
    g_export.name = "mine";
    g_export.fields["3"] = {"1", "x"};
    w.Look(1);
    Check(Saw("Out of date") && !Saw("AUTO-MERGE") && !Saw("AUTO-SEND"), "without the API: the export, and nothing that needs it");
    w.Click(1, "REVIEW");
    w.Click(1, "MERGE WITHOUT EXPORT");
    Check(g_written.empty(), "an old export asks first");
    w.Click(1, "MERGE");
    Check(g_written.size() == 1 && Saw("Press IMPORT on"), "then a preset is written and the steps shown");
    w.Click(1, "I PRESSED APPLY");
    Check(b.lobby.Offers().empty(), "done");
}

static void TestLists()
{
    World w(2);
    Player &a = w[0], &b = w[1];
    Fields many;
    for (int i = 0; i < 400; i++)
    {
        std::string item = "Item " + std::to_string(100 + i / 4), key = "k" + std::to_string(1000 + i);
        many[key] = {"1", item + " \xC2\xB7 Field " + std::to_string(i)};
    }
    b.desk.saved = {{"k1399", {"2", "Item 199 \xC2\xB7 Field 399"}}};
    b.desk.number++;
    a.lobby.SendChanges(many);
    w.Run(4);
    w.Click(1, "REVIEW");
    Check(World::Find("Item 199") && World::Find("Item 199")->y < World::Find("Item 100")->y, "an item with a conflict comes first");
    Check(!Saw("Field 398 ") && !World::Find("Item 150"), "only what is in sight is drawn");
    HfInput in = w.Input();
    in.keys[0] = 0x23; in.key_count = 1; /* End */
    w.Frame(1, in);
    w.Look(1);
    Check(World::Find("Item 198") != nullptr, "End goes to the end");
    in = w.Input();
    float left = (1920 - panel::W) / 2, top = (1080 - panel::H) / 2;
    in.x = left + panel::W - 6; in.y = top + 420; in.pressed = in.down = HF_MOUSE_LEFT;
    w.Frame(1, in);
    in.pressed = 0;
    in.y = top + 100;
    w.Frame(1, in);
    w.Look(1);
    Check(World::Find("Item 100") != nullptr, "the bar is dragged back to the top");
    w.Click(1, "CONFLICTS 1");
    Check(World::Find("Item 199") && !World::Find("Item 100"), "the filter shows the conflict alone");
    w.Click(1, "THEIRS", 1);
    Check(!Saw("Decide 1 conflict first"), "THEIRS for the whole item decides it");
    w.Click(1, "MERGE");
    w.Run(1);
    Check(b.desk.saved.size() == 400, "all of it is merged, the hidden rows too");
}

static void TestScreen()
{
    World w(2);
    for (float width : {1440.0f, 2580.0f})
    {
        w.draw.width = width;
        for (const char* tab : {"HISTORY", "CHOOSE", "LOBBY"}) w.Click(0, tab);
        Check(Saw("SENT TO YOU"), "the pages open on a 4:3 and an ultrawide screen");
    }
    w.Click(0, "HISTORY");
    Check(g_clips == 0, "every clip is taken off again");
    w.draw.width = 1920;
    w[0].desk.Set("1", "1");
    w[0].lobby.SendChanges(w[0].desk.saved);
    w.Run(2);
    w.Look(0);
    Check(Saw("Your changes were sent") && Saw("ago"), "the history has what happened");
    w.Close(1);
    g_drawn.clear();
    w[1].panel.DrawNotice(w.draw);
    Check(w[1].panel.WantsNotice() && Saw("Kay-Steam sent editor changes. F7 to review"), "the banner over the game");
    bool named = false;
    for (int i : {0, 1}) for (auto& line : w[i].log) named |= line.find("Steam") != std::string::npos;
    Check(!named, "no name reaches the log");
}

int main()
{
    TestMerge();
    TestReset();
    TestChoose();
    TestForce();
    TestGap();
    TestInEditor();
    TestLate();
    TestTyping();
    TestAuto();
    TestByHand();
    TestLists();
    TestScreen();
    printf("%d bad\n", g_failed);
    return g_failed;
}
