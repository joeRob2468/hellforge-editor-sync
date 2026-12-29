/* Two players, each with the real F7 panel and its notice, a stand-in for the editor, and buttons pressed by their label. */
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
static std::vector<float> g_widths; /* of the boxes */
static void Rect(float x0, float, float x1, float, HfColour, HfColour, float) { g_widths.push_back(x1 - x0); }
static float TextWidth(const char* s, float size, uint32_t) { return (float)strlen(s) * size * 0.5f; }
static float Text(float x, float y, const char* s, float size, uint32_t face, uint32_t align, HfColour)
{
    float w = TextWidth(s, size, face);
    if (strstr(s, "\xE2") != nullptr) { printf("  FAIL a character the game's font lacks: %s\n", s); g_failed++; }
    g_drawn.push_back({align == HF_ALIGN_LEFT ? x + 1 : align == HF_ALIGN_RIGHT ? x - 1 : x, y, s});
    return w;
}
static void ClipPush(float, float, float, float) { g_clips++; }
static void ClipPop() { g_clips--; }
static int g_images, g_arrows;
static HfImage* ImageCreate(uint32_t, uint32_t, const void*) { g_images++; return (HfImage*)&g_images; }
static void ImageFree(HfImage*) { g_images--; }
static void Image(HfImage*, const HfRect*, const HfRect*, HfColour) { g_arrows++; }

/* An editor with the API. */
struct Desk : editor_link::Link
{
    bool found = true, newer = true, refuse = false;
    Fields saved;
    std::string stuck;                 /* a key it does not take */
    std::string lacks;                 /* a key it does not have */
    std::string holds;                 /* a key whose value it keeps */
    uint32_t number = 1;
    std::vector<std::string> leftOut; /* changes a preset cannot hold */
    int over = 0, instead = 0, reads = 0;
    std::vector<std::function<void()>> queue;

    bool Found() override { return found; }
    bool CanReset() override { return found && newer; }
    bool Changes(uint32_t* out) override { *out = number; return found && newer; }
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
            size_t at = text.find("\"reset\": ["), end = at == std::string::npos ? at : text.find(']', at);
            for (auto it = saved.begin(); it != saved.end();)
                if (at != std::string::npos && text.substr(at, end - at).find("\"" + it->first + "\"") != std::string::npos) it = saved.erase(it); else ++it;
            p.fields.erase(lacks);
            if (saved.count(holds)) p.fields.erase(holds);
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
        draw.image_create = ImageCreate; draw.image_free = ImageFree; draw.image = Image;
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
        if (label.compare(0, 5, "AGREE") == 0) { Run(1); Look(who); } /* it takes no press as it comes up */
        const Drawn* at = Find(label, nth);
        if (at == nullptr) return false;
        HfInput in = Input();
        in.x = at->x; in.y = at->y; in.pressed = in.down = HF_MOUSE_LEFT;
        Frame(who, in);
        Look(who);
        return true;
    }
    /* The mouse on this text, nothing pressed. */
    void Point(int who, const std::string& label)
    {
        Look(who);
        const Drawn* at = Find(label);
        HfInput in = Input();
        if (at != nullptr) { in.x = at->x; in.y = at->y; }
        Frame(who, in);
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
    Check(Saw("SEND ALL 2 CHANGES") && Saw("Kay-Steam"), "my changes come from the editor, the other player is listed");
    int reads = b.desk.reads;
    for (int i = 0; i < 100; i++) w.Frame(1, w.Input());
    Check(b.desk.reads == reads, "they are not read again while nothing changes");
    b.desk.Set("9", "3.5");
    w.Look(1);
    Check(b.desk.reads == reads + 1, "and once when something does");
    Check(w.Click(0, "SEND ALL"), "SEND ALL is there");
    w.Run(1);
    w.Look(0);
    Check(Saw("ALL SENT"), "and says when there is nothing new");
    w.Run(2);
    w.Look(1);
    Check(Saw("Kay-Steam sent 2 changes"), "the offer is in the list");
    w.Click(1, "REVIEW", 0);
    Check(Saw("Decide 1 conflict first") && Saw("90") && !Saw("1200") && Saw("1 more merges by itself"), "review shows the conflict alone, the rest in a line");
    w.Click(1, "SHOW");
    Check(Saw("CONFLICT") && Saw("1200") && Saw("HIDE"), "SHOW shows the rest");
    w.Click(1, "MERGE");
    Check(b.desk.over == 0, "no merge while a conflict is open");
    w.Click(1, "THEIRS", 1);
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
    Check(b.desk.saved["1"].value == "75" && b.desk.saved["7"].value == "7", "with nothing left to undo it does nothing");
    w.Click(1, "HISTORY");
    Check(Saw("Undone: Kay-Steam's changes (2 settings)") && Saw("UNDONE"), "the history says so, on a line of its own");
    w.Point(1, "UNDO");
    Check(Saw("Puts back in Kay-Steam's changes: Gun \xC2\xB7 1, Gun \xC2\xB7 2"), "its button says what it would change");
    w.Click(1, "UNDO");
    w.Run(1);
    w.Look(1);
    Check(b.desk.saved["1"].value == "90" && b.desk.saved["2"].value == "1200" && Saw("Back in: Kay-Steam's changes") && !Saw("UNDONE"), "and takes the undo back");
    w.Click(1, "LOBBY");

    a.desk.saved.erase("2"); a.desk.number++;
    w.Look(0);
    w.Click(0, "SEND 1 CHANGE");
    w.Run(2);
    w.Click(1, "REVIEW");
    Check(!Saw("THEY RESET") && Saw("stays yours"), "a field they reset is counted");
    w.Click(1, "SHOW");
    Check(Saw("THEY RESET"), "and shown on demand");
    w.Click(1, "MERGE");
    w.Run(1);
    Check(b.desk.saved.count("2") == 1, "and mine stays unless I say so");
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
    w.Click(0, "SEND 1 CHANGE");
    w.Run(2);
    w.Click(1, "REVIEW");
    w.Click(1, "SHOW");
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
    w.Click(0, "SEND");
    Check(Saw("SEND 3 CHOSEN") && Saw("3 of 3") && Saw("Search   Ctrl+F"), "it opens with everything not sent yet, and a search bar");
    w.Click(0, "TICK NONE");
    Check(Saw("SEND 0 CHOSEN") && Saw("TICK ALL"), "none");
    const Drawn* row = World::Find("recoil");
    HfInput in = w.Input();
    in.x = row ? row->x - 30 : -1; in.y = row ? row->y : -1; in.pressed = in.down = HF_MOUSE_LEFT;
    w.Frame(0, in);
    w.Look(0);
    Check(Saw("SEND 1 CHOSEN"), "one is ticked");
    w.Click(0, "HISTORY");
    w.Click(0, "SEND");
    Check(Saw("SEND 1 CHOSEN"), "and stays so over a look at another tab");
    w.Click(0, "SEND 1 CHOSEN");
    w.Run(2);
    w.Look(1);
    Check(b.lobby.Offers().size() == 1 && b.lobby.Offers().at(1)->part, "only that goes out");
    Check(Saw("sent 1 change, part of theirs"), "and shows as a part");
    w.Look(0);
    Check(Saw("SEND ALL 3 CHANGES"), "the rest is still to send");
    w.Click(0, "SEND");
    Check(Saw("SEND 2 CHOSEN"), "and is what is ticked next");
}

static void TestForce()
{
    World w(2);
    Player &a = w[0], &b = w[1];
    a.desk.Set("5", "1");
    b.desk.Set("6", "1"); b.desk.Set("5", "3");
    w.Look(0);
    w.Click(0, "MAKE EVERYONE USE MINE");
    Check(a.lobby.Current().phase == lobby::Phase::None && w.Click(0, "ASK THEM NOW"), "asking takes two presses");
    w.Look(1);
    Check(Saw("Kay-Steam wants everyone to use their settings"), "the other player is asked");
    w.Click(1, "REFUSE");
    w.Run(1);
    w.Click(0, "MAKE EVERYONE USE MINE");
    Check(Saw("only if all of them agree") && w.Click(0, "CANCEL") && !Saw("ASK THEM NOW"), "CANCEL takes the first press back");
    w.Click(0, "MAKE EVERYONE USE MINE");
    w.Click(0, "ASK THEM NOW");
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
    w.Click(0, "MAKE EVERYONE USE MINE");
    w.Click(0, "ASK THEM NOW");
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
    w.Click(0, "MAKE EVERYONE USE MINE");
    w.Click(0, "ASK THEM NOW");
    w.Run(2);
    w.Click(1, "AGREE");
    w.Run(8);
    Check(Logged(b, "panel: did not take: 5 (is -1, not 1)"), "a field that did not take is named in the log");
}

/* Changes no preset can hold: said before a yes. */
static void TestGap()
{
    World w(2);
    Player &a = w[0], &b = w[1];
    a.desk.Set("5", "1"); b.desk.Set("5", "3");
    b.desk.leftOut = {"Bile Titan \xC2\xB7 Family", "Patrol \xC2\xB7 Size"};
    b.desk.number++;
    w.Look(1);
    Check(!Saw("gone for good") && Logged(b, "2 changes cannot be sent, or put back by UNDO: Bile Titan"), "without a vote only the log names them");
    a.lobby.AskForce(a.desk.saved);
    w.Run(2);
    w.Look(1);
    Check(Saw("gone for good, even with UNDO: Bile Titan") && Saw("AGREE"), "the vote names them");
    w.Click(1, "AGREE");
    w.Run(8);
    Check(b.desk.instead == 0 && a.lobby.Current().phase == lobby::Phase::Voting, "the first press only warns");
    w.Look(1);
    Check(w.Click(1, "AGREE AND LOSE 2"), "the button says so");
    w.Run(8);
    Check(b.desk.instead == 1, "the second one agrees");
}

/* What the notice over the game says now; "" none. */
static std::string Notice(World& w, int who)
{
    g_drawn.clear();
    g_widths.clear();
    if (w[who].panel.WantsNotice()) w[who].panel.DrawNotice(w.draw);
    return g_drawn.empty() ? "" : g_drawn[0].text;
}

/* How full the line along its bottom is; -1 there is none. */
static float Left(World& w, int who) { Notice(w, who); return g_widths.size() == 2 ? g_widths[1] / g_widths[0] : -1; }

static void TestNotice()
{
    World w(2);
    Player &a = w[0], &b = w[1];
    a.desk.Set("1", "90"); b.desk.Set("1", "7");
    a.lobby.SendChanges(a.desk.saved);
    w.Run(2);
    Check(Notice(w, 1) == "Kay-Steam sent editor changes. F7 to review" && Notice(w, 0).empty(), "a send is told of, to the one it is for");
    const float early = Left(w, 1);
    w.Run(4);
    const float late = Left(w, 1);
    Check(early > 0.6f && early < 0.9f && late > early - 0.55f && late < early - 0.45f, "its line runs out over 8 seconds");
    w.Run(4);
    Check(Notice(w, 1).empty() && b.lobby.Offers().size() == 1, "it goes by itself, and the send waits in the panel");
    w.Run(20);
    Check(Notice(w, 1).empty(), "and is not told of again");
    a.lobby.SendChanges(a.desk.saved);
    w.Run(2);
    Check(!Notice(w, 1).empty(), "a newer one is");
    w.Look(1);
    w.Close(1);
    w.Run(1);
    Check(Notice(w, 1).empty(), "opening the panel is enough to end it");
    w.Look(1);
    a.lobby.SendChanges(a.desk.saved);
    w.Run(2);
    w.Close(1);
    w.Run(1);
    Check(Notice(w, 1).empty(), "what came while it was open is not told of after");
    a.lobby.SendChanges(a.desk.saved);
    w.Run(4);
    a.lobby.AskForce(a.desk.saved);
    w.Run(30);
    Check(Notice(w, 1).find("wants everyone to use their settings. F7 to answer") != std::string::npos, "a vote comes first, and stays");
    Check(Left(w, 1) == -1, "without a line, as it has no end of its own");
    a.lobby.StopForce();
    w.Run(2);
    Check(Notice(w, 1).find("sent editor changes") != std::string::npos, "a send it interrupted is told of again");
    w.Run(12);
    Check(Notice(w, 1).empty(), "then it is quiet");
    b.desk.refuse = true;
    a.lobby.AskForce(a.desk.saved);
    w.Run(2);
    w.Click(1, "AGREE");
    w.Close(1);
    w.Run(1);
    Check(Notice(w, 1).empty() || Notice(w, 1).find("to answer") == std::string::npos, "an answer ends the vote's");
}

static void TestSync()
{
    World w(2);
    Player &a = w[0], &b = w[1];
    a.desk.Set("1", "1"); a.desk.Set("2", "1");
    b.desk.Set("2", "9");
    w.Run(1);
    w.Click(0, "SYNC: OFF");
    w.Run(4);
    Check(b.lobby.Offers().size() == 1 && b.desk.over == 0, "SYNC sends, and nothing is merged without the other's yes");
    w.Click(1, "SYNC: OFF");
    w.Run(4);
    Check(b.desk.over == 1 && b.desk.saved["1"].value == "1" && b.desk.saved["2"].value == "9", "theirs too: it takes what does not conflict, and leaves what does");
    Check(b.lobby.Offers().size() == 1 && a.lobby.Offers().size() == 1 && a.desk.saved["2"].value == "1", "the conflict waits for a review, on both sides");
    w.Click(1, "REVIEW");
    w.Click(1, "MINE", 0);
    w.Click(1, "MERGE");
    w.Run(1);
    a.desk.Set("1", "2");
    w.Run(6);
    Check(b.desk.saved["1"].value == "2" && b.lobby.Offers().empty(), "a later change arrives by itself");
    b.desk.Set("1", "50");
    w.Run(1);
    a.desk.Set("1", "3");
    w.Run(8);
    Check(a.desk.saved["1"].value == "3" && b.desk.saved["1"].value == "50", "one both changed is never overwritten");
}

/* A field put back to default is a change like any other. */
static void TestSyncResets()
{
    World w(3);
    Player &a = w[0], &b = w[1], &c = w[2];
    for (int i : {0, 1, 2}) for (int n : {0, 0}) { (void)n; w.Click(i, "SYNC: OFF"); }
    for (const char* key : {"1", "2", "3", "4"}) a.desk.Set(key, "5");
    w.Run(10);
    Check(b.desk.saved.size() == 4 && c.desk.saved.size() == 4, "all have the same");
    a.desk.saved.erase("1"); a.desk.number++;
    w.Run(10);
    Check(!b.desk.saved.count("1") && !c.desk.saved.count("1") && b.desk.saved.size() == 3, "SYNC: a reset by who set it reaches everyone");
    b.desk.saved.erase("2"); b.desk.number++;
    w.Run(10);
    Check(!a.desk.saved.count("2") && !c.desk.saved.count("2") && a.desk.saved.size() == 2, "and so does one by who only took it");
    w.Click(2, "UNDO");
    w.Run(10);
    Check(a.desk.saved.count("2") && b.desk.saved.count("2") && c.desk.saved.count("2"), "UNDO puts a value back like any change");
    a.desk.saved.erase("3"); a.desk.number++;
    b.desk.Set("4", "6");
    w.Run(15);
    for (int i : {0, 1, 2}) Check(!w[i].desk.saved.count("3") && w[i].desk.saved["4"].value == "6" && w[i].lobby.Offers().empty(), "a reset and another's change at once: both arrive, nothing is asked");
    a.desk.saved.erase("4"); a.desk.number++;
    c.desk.Set("4", "9");
    w.Run(15);
    Check(c.desk.saved["4"].value == "9", "a reset never takes a value changed since");
    c.desk.saved.erase("4"); c.desk.number++;
    w.Run(15);
    a.desk.saved.clear(); a.desk.number++;
    w.Run(15);
    Check(b.desk.saved.empty() && c.desk.saved.empty(), "everything reset: that arrives too");
    size_t lines = a.log.size() + b.log.size() + c.log.size();
    w.Run(60);
    Check(a.log.size() + b.log.size() + c.log.size() == lines, "and it comes to rest");
}

/* A value that did not take is no change of this player's: it must not go back over the sender's. */
static void TestSyncDidNotTake()
{
    World w(2);
    Player &a = w[0], &b = w[1];
    w.Click(0, "SYNC: OFF");
    w.Click(1, "SYNC: OFF");
    a.desk.Set("1", "5");
    w.Run(8);
    b.desk.holds = "1";
    a.desk.Set("1", "6");
    w.Run(8);
    Check(b.desk.saved["1"].value == "5" && Logged(b, "panel: did not take: 1 (is 5, not 6)"), "SYNC: a value that did not take is said");
    b.desk.Set("2", "1");
    w.Run(10);
    Check(a.desk.saved["1"].value == "6" && a.desk.saved["2"].value == "1", "and the sender keeps theirs when the next change comes");
    int over = b.desk.over;
    a.desk.Set("3", "1");
    w.Run(10);
    size_t said = 0;
    for (auto& line : b.log) said += line.find("did not take: 1 (") != std::string::npos;
    Check(b.desk.over == over + 1 && b.desk.saved["3"].value == "1" && said == 1, "it is not tried and told of again with each change");
    b.desk.holds = "";
    a.desk.Set("1", "7");
    w.Run(10);
    Check(b.desk.saved["1"].value == "7" && a.desk.saved["1"].value == "7", "their next change to it is taken again");
}

/* A field the other's editor refuses is missing there, not reset. */
static void TestSyncRefused()
{
    World w(2);
    Player &a = w[0], &b = w[1];
    b.desk.lacks = "1";
    w.Click(0, "SYNC: OFF");
    w.Click(1, "SYNC: OFF");
    a.desk.Set("1", "5"); a.desk.Set("2", "5");
    w.Run(8);
    b.desk.Set("3", "7");
    w.Run(8);
    Check(!b.desk.saved.count("1") && a.desk.saved["1"].value == "5" && a.desk.saved["3"].value == "7", "SYNC: a field their editor refused stays mine");
    b.desk.leftOut = {"Gun \xC2\xB7 2"};
    b.desk.saved.erase("2"); b.desk.number++;
    w.Run(8);
    Check(a.desk.saved["2"].value == "5", "and so does one they can no longer send");
}

/* All of them synced, each keeping their own value: it has to come to rest. */
static void TestSyncRests()
{
    World w(3);
    for (int i : {0, 1, 2}) for (int n : {0, 0}) { (void)n; w.Click(i, "SYNC: OFF"); }
    w[0].desk.Set("a", "1");
    w.Run(10);
    w[1].desk.Set("b", "1");
    w.Run(10);
    Check(w[0].desk.saved.size() == 2 && w[1].desk.saved.size() == 2 && w[2].desk.saved.size() == 2, "three in sync: all have both");
    for (int i : {0, 1, 2}) w[i].desk.Set("c", std::to_string(i + 5).c_str());
    w.Run(10);
    for (int round = 0; round < 6; round++)
        for (int i : {0, 1, 2})
        {
            if (w[i].lobby.Offers().empty()) continue;
            w.Click(i, "REVIEW");
            if (Saw("MINE")) w.Click(i, "MINE", 0);
            w.Click(i, "MERGE");
            w.Run(5);
        }
    w.Run(10);
    size_t lines = w[0].log.size() + w[1].log.size() + w[2].log.size();
    w.Run(60);
    Check(w[0].desk.saved["c"].value == "5" && w[1].desk.saved["c"].value == "6" && w[2].desk.saved["c"].value == "7", "each keeps their own");
    Check(w[0].log.size() + w[1].log.size() + w[2].log.size() == lines, "and nothing goes round for ever");
    w.Close(0);
    w.Point(0, "Jay-Steam");
    Check(Saw("MUTE"), "MUTE is there under the mouse");
    w.Look(0);
    Check(!Saw("MUTE"), "and only there");
    w[0].lobby.Mute(2, true);
    w[1].desk.Set("d", "1");
    w.Run(8);
    Check(!w[0].lobby.Offers().count(2) && w[2].desk.saved.count("d"), "a muted player's changes are dropped");
    w.Look(0);
    Check(Saw("UNMUTE"), "a muted player can be let back in");
}

/* A synced player who drops out and comes back gets the changes again; one who is not synced does not. */
static void TestLate()
{
    World w(3);
    Player &a = w[0], &b = w[1], &c = w[2];
    a.desk.Set("1", "1");
    w.Click(0, "SYNC: OFF"); /* the first row's: player 2 */
    w.Run(5);
    Check(b.lobby.Offers().size() == 1 && c.lobby.Offers().empty(), "sent to the synced player alone");
    std::unique_ptr<Player> away = std::move(w.players[1]);
    w.players[1] = std::make_unique<Player>();
    w.players[1]->lobby.send = [](uint64_t, const std::string&) { return true; };
    w.Run(20);
    Check(a.lobby.Peers().size() == 1, "they are gone");
    b.lobby.Tick(w.now, false);
    w.players[1] = std::move(away);
    int reads = a.desk.reads;
    w.Run(8);
    Check(b.lobby.Offers().size() == 1 && c.lobby.Offers().empty(), "back: they have it again");
    size_t lines = a.log.size();
    w.Run(30);
    Check(a.log.size() == lines && a.desk.reads <= reads + 2, "once, and then it is quiet");
}

/* The search as another keyboard types it. */
static void TestTyping()
{
    World w(2);
    for (int i = 0; i < 20; i++) w[0].desk.Set(("Field" + std::to_string(i)).c_str(), "1");
    w[0].desk.Set("\xC3\x89lan", "1");
    w.Click(0, "SEND");
    w.Click(0, "Search");
    w.Type(0, "FIELD7");
    Check(Saw("field7") && Saw("Field7") && !Saw("Field10"), "a long list has a search, in plain letters without a layout");
    w.Type(0, "\b\b\b\b\b\b");
    w[0].panel.TypeWith([](uint32_t key) { return key == 'A' ? std::string("\xC3\x89") : key == 'B' ? std::string("L") : key == 'C' ? std::string("\x03") : std::string(); });
    w.Type(0, "ACB");
    Check(Saw("\xC3\x89L") && Saw("\xC3\x89lan") && !Saw("Field10"), "with one: accents and capitals, no control characters");
    w.Type(0, "\b\b");
    w[0].panel.HoldWith([](uint32_t key) { return key == 0x11; }); /* AltGr holds Ctrl too */
    w.Type(0, "A");
    Check(Saw("\xC3\x89lan") && !Saw("Field10"), "and what AltGr types");
    w[0].panel.HoldWith(nullptr);
    w.Type(0, "\b");
    Check(Saw("Field10"), "Backspace takes whole characters");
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
    Check(Saw("Your export is out of date") && !Saw("SYNC: "), "without the API: the export, and nothing that needs it");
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
    w.Click(1, "SHOW");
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
    w.Click(1, "HIDE");
    Check(World::Find("Item 199") && !World::Find("Item 100"), "HIDE leaves the conflict alone");
    w.Click(1, "THEIRS", 1);
    Check(!Saw("Decide 1 conflict first"), "THEIRS decides it");
    w.Click(1, "MERGE");
    w.Run(1);
    Check(b.desk.saved.size() == 400, "all of it is merged, the hidden rows too");
}

/* The window works as F8's: its tabs, Tab, and the X. */
static void TestWindow()
{
    World w(3);
    Player &a = w[0], &b = w[1], &c = w[2];
    a.desk.Set("1", "90"); a.desk.Set("2", "5");
    c.desk.Set("1", "40");
    b.desk.Set("1", "75"); b.desk.Set("2", "7");
    auto tab = [&w] { HfInput in = w.Input(); in.keys[0] = 0x09; in.key_count = 1; w.Frame(1, in); w.Look(1); };
    w.Look(1);
    Check(Saw("LOBBY") && Saw("HISTORY") && !Saw("REVIEW"), "no REVIEW tab while nothing was sent");
    tab();
    Check(Saw("Tick what the others should get"), "Tab opens the next tab");
    tab(); tab();
    Check(Saw("PLAYERS WITH EDITOR SYNC"), "and after the last one the first");
    a.lobby.SendChanges(a.desk.saved);
    c.lobby.SendChanges(c.desk.saved);
    w.Run(3);
    w.Look(1);
    Check(Saw("REVIEW  2"), "the tab counts what was sent");
    w.Click(1, "REVIEW  2");
    Check(Saw("Kay-Steam's changes") && Saw("Decide 2 conflicts first"), "and opens the first");
    w.Click(1, "THEIRS", 1);
    Check(Saw("No conflicts") || !Saw("Decide 2 conflicts first"), "decided");
    w.Click(1, "HISTORY");
    w.Click(1, "REVIEW  2");
    Check(Saw("Kay-Steam's changes") && !Saw("Decide 2 conflicts first"), "a look at another tab keeps what was decided");
    w.Click(1, "NEXT PLAYER");
    Check(Saw("Zed-Steam's changes"), "the other player's are a press away");
    w.Click(1, "HISTORY");
    a.lobby.AskForce(a.desk.saved);
    w.Run(2);
    w.Look(1);
    Check(Saw("ANSWER NEEDED"), "a vote shows on every tab");
    w.Click(1, "ANSWER NEEDED");
    Check(Saw("wants everyone to use their settings") && !Saw("ANSWER NEEDED"), "and leads to it");
    Check(!b.panel.TakeClose(), "still open");
    w.Click(1, "\xC3\x97");
    Check(b.panel.TakeClose() && !b.panel.TakeClose(), "the X closes it, once");
}

/* F8's keys. */
static void TestKeys()
{
    World w(3);
    Player &a = w[0], &b = w[1], &c = w[2];
    std::set<uint32_t> held;
    b.panel.HoldWith([&held](uint32_t key) { return held.count(key) != 0; });
    auto press = [&w, &held](uint32_t key, bool control = false) {
        if (control) held.insert(0x11);
        HfInput in = w.Input(); in.keys[0] = key; in.key_count = 1; w.Frame(1, in);
        held.erase(0x11);
        w.Look(1);
    };
    const uint32_t enter = 0x0D, space = 0x20, end = 0x23, home = 0x24, left = 0x25, up = 0x26, right = 0x27, down = 0x28, del = 0x2E;
    a.desk.Set("1", "90"); a.desk.Set("2", "5"); a.desk.Set("3", "8");
    b.desk.Set("1", "75"); b.desk.Set("2", "7");
    c.desk.Set("2", "44");
    a.lobby.SendChanges(a.desk.saved);
    c.lobby.SendChanges(c.desk.saved);
    w.Run(3);
    w.Look(1);
    press(down); press(enter);
    Check(Saw("Zed-Steam's changes"), "LOBBY: the arrows select an offer, Enter opens it");
    w.Click(1, "LOBBY");
    press(up); press(enter);
    Check(Saw("Kay-Steam's changes") && Saw("Decide 2 conflicts first"), "and back up");
    press(enter, true);
    w.Run(1);
    Check(b.desk.over == 0, "Ctrl+Enter does not merge over open conflicts");
    press(right);
    Check(Saw("Decide 1 conflict first"), "REVIEW: the first field is selected, and Right is THEIRS");
    press(del);
    Check(Saw("Decide 2 conflicts first"), "Del takes the choice back");
    press(home); press(left);
    Check(!Saw("conflicts first") && !Saw("conflict first"), "on an item's line Left is MINE for all of it");
    press(down); press(right);
    press(enter);
    w.Run(1);
    Check(b.desk.over == 0, "Enter alone does not merge");
    press(enter, true);
    w.Run(1);
    Check(b.desk.over == 1 && b.desk.saved["1"].value == "90" && b.desk.saved["2"].value == "7" && b.desk.saved["3"].value == "8", "Ctrl+Enter does, as chosen");

    w.Click(1, "SEND");
    Check(Saw("SEND 3 CHOSEN"), "SEND: all ticked");
    press(space);
    Check(Saw("SEND 2 CHOSEN"), "Space unticks the selected one");
    press(enter);
    Check(Saw("SEND 3 CHOSEN"), "Enter ticks it");
    press(home); press(space);
    Check(Saw("SEND 0 CHOSEN"), "and an item's line all of its fields");
    press(end); press(space);
    press(enter, true);
    w.Run(3);
    Check(a.lobby.Offers().count(2) && a.lobby.Offers().at(2)->fields.size() == 1 && a.lobby.Offers().at(2)->fields.count("3"), "Ctrl+Enter sends what is ticked");

    for (int i = 0; i < 40; i++) b.desk.Set(("Field" + std::to_string(100 + i)).c_str(), "1");
    w.Click(1, "SEND");
    w.Look(1);
    held.insert(down);
    HfInput in = w.Input(); in.keys[0] = down; in.key_count = 1;
    w.Frame(1, in);
    for (int i = 0; i < 60; i++) w.Frame(1, w.Input());
    held.clear();
    Check(Saw("Field139") && !Saw("Field100"), "a held arrow goes on, and the list follows");
    w.Look(1);
    Check(Saw("SEND 42 CHOSEN"), "40 more to send");
    press(space);
    Check(Saw("SEND 41 CHOSEN"), "and the last one is selected");
    w.Type(1, "F138");
    Check(Saw("Field139") && Saw("Search   Ctrl+F"), "letters alone do nothing");
    press('F', true);
    Check(Saw("Type to filter") && !Saw("Search   Ctrl+F"), "Ctrl+F searches, and types no f");
    w.Type(1, "FIELD12");
    Check(Saw("field12") && Saw("Field125") && !Saw("Field139"), "and it filters");
    press(del);
    Check(!Saw("field12") && Saw("Field100"), "Del clears it");
    press(enter);
    press('F', true);
    press(0x09);
    Check(Saw("Tick what the others should get") && !Saw("Type to filter"), "Tab leaves the search, not the page");

    a.lobby.AskForce(a.desk.saved);
    w.Run(2);
    w.Click(1, "ANSWER NEEDED");
    w.Run(1);
    int instead = b.desk.instead;
    for (bool control : {false, true}) { press(enter, control); press(space, control); }
    w.Click(1, "SEE WHAT CHANGES");
    w.Run(1);
    for (bool control : {false, true}) { press(enter, control); press(space, control); }
    w.Run(5);
    Check(b.desk.instead == instead && b.lobby.Current().own == lobby::Vote::Waiting, "no key answers a vote");
    w.Click(1, "REFUSE");
    w.Run(1);
    b.lobby.StopForce(); a.lobby.StopForce();
    w.Click(1, "LOBBY");
    w.Click(1, "MAKE EVERYONE");
    press(enter); press(enter, true); press(space);
    Check(b.lobby.Current().phase == lobby::Phase::None, "nor sends the one to everyone");
}

static void TestHistoryUndo()
{
    World w(2);
    Player &a = w[0], &b = w[1];
    b.desk.Set("1", "70");
    auto merge = [&](const char* key, const char* value) {
        a.desk.Set(key, value);
        w.Look(0);
        w.Click(0, "SEND ");
        w.Run(2);
        w.Click(1, "REVIEW");
        if (Saw("Decide ")) w.Click(1, "THEIRS", 1); /* after the column's title */
        w.Click(1, "MERGE");
        w.Run(1);
    };
    merge("1", "80");
    merge("2", "5");
    merge("1", "90");
    Check(b.desk.over == 3 && b.desk.saved["1"].value == "90", "three merges");
    w.Click(1, "HISTORY");
    Check(World::Find("UNDO", 2) != nullptr && World::Find("UNDO", 3) == nullptr, "each has its UNDO, and the footer none here");
    w.Click(1, "UNDO", 1);
    w.Run(1);
    Check(!b.desk.saved.count("2") && b.desk.saved["1"].value == "90", "the one in the middle is undone, the others stay");
    b.desk.Set("1", "95");
    w.Look(1);
    w.Click(1, "UNDO", 1);
    w.Run(1);
    w.Look(1);
    Check(b.desk.saved["1"].value == "95" && Saw("you changed all of these settings since"), "a setting changed by hand since stays");
    b.desk.newer = false;
    w.Look(1);
    Check(World::Find("UNDO") != nullptr && World::Find("UNDO")->text == "UNDONE", "an editor that cannot reset: no UNDO");
    bool named = false;
    for (auto& line : b.log) named |= line.find("Steam") != std::string::npos;
    Check(!named && Logged(b, "Undone: player 1's changes (1 setting)"), "the log has it without a name");
}

/* The footer's arrows are pictures, made once for a size. */
static void TestArrows()
{
    World w(2);
    w.Click(0, "HISTORY");
    Check(Saw("F7 close") && Saw("scroll") && g_images == 0, "without the symbols the words are there");
    w[0].panel.DrawWith([](uint32_t c, int em, symbols::Glyph* g) { *g = {em, em, 0, em, em, std::vector<uint8_t>((size_t)(em * em * 4))}; return c >= 0x2190 && c <= 0x2193; });
    w.draw.pixels = 2; /* another size: made now */
    g_arrows = 0;
    w.Frame(0, w.Input());
    Check(g_images == 4 && g_arrows == 2, "with them two arrows");
    w.Look(0);
    Check(g_images == 4, "made once");
    w.draw.pixels = 1.5f;
    w.Look(0);
    Check(g_images == 4, "and again for another size, the old ones freed");
}

static void TestScreen()
{
    World w(2);
    for (float width : {1440.0f, 2580.0f})
    {
        w.draw.width = width;
        w.Click(0, "HISTORY");
        w.Click(0, "LOBBY");
        Check(Saw("PLAYERS WITH EDITOR SYNC"), "the pages open on a 4:3 and an ultrawide screen");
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
    TestNotice();
    TestLate();
    TestTyping();
    TestSync();
    TestSyncRests();
    TestSyncResets();
    TestSyncRefused();
    TestSyncDidNotTake();
    TestByHand();
    TestLists();
    TestWindow();
    TestKeys();
    TestHistoryUndo();
    TestArrows();
    TestScreen();
    printf("%d bad\n", g_failed);
    return g_failed;
}
