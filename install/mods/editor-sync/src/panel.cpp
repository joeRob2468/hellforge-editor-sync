#include "panel.h"
#include <algorithm>
#include <functional>
#include <set>
#include <vector>
#include "editor_link.h"
#include "files.h"
#include "merge.h"

namespace panel
{
namespace
{
using lobby::IdOf;
using lobby::Line;
using lobby::Lobby;
using merge::Choice;
using merge::State;

const HfColour BACK = HF_RGBA(18, 19, 22, 245), BOX = HF_RGBA(32, 34, 39, 255), HOVER = HF_RGBA(52, 55, 63, 255), LINE = HF_RGBA(70, 74, 84, 255),
    TEXT = HF_RGBA(236, 236, 232, 255), DIM = HF_RGBA(158, 162, 170, 255), GOLD = HF_RGBA(255, 225, 60, 255), RED = HF_RGBA(235, 92, 80, 255),
    GREEN = HF_RGBA(112, 205, 130, 255), DARK = HF_RGBA(20, 20, 18, 255), NONE = 0;
constexpr float W = 1240, H = 800, ROW = 34;

enum class View { Home, Review, Next };

struct Ui
{
    const HfDraw* d = nullptr;
    const HfInput* in = nullptr;
    float x = 0, y = 0; /* the panel's top left */
};

Ui g_ui;
View g_view;
files::Mine g_mine;
float g_mineAge = 0, g_scroll = 0, g_noteAge = 0;
int g_noteSeen = -1;
std::string g_message; /* what the last press came to */
bool g_messageGood = false;
float g_messageAge = 0;
bool g_working = false, g_reading = false; /* the editor is applying a merge or answering a press; is asked for a refresh */
uint64_t g_now = 0, g_flashUntil = 0;
std::string g_flash; /* shown over the game for a moment, the panel closed */
bool g_forceArmed = false, g_staleOk = false;
lobby::OfferPtr g_offer; /* under review */
merge::Plan g_plan;
std::string g_import; /* the preset to import next, as F8 lists it */
bool g_importForce = false;
lobby::OfferPtr g_forceSeen; /* the force-apply whose preset is written */

std::function<void(const std::string&)> g_log;

void Log(const std::string& line) { if (g_log) g_log("panel: " + line); }
void Say(const Line& line, bool good = false) { g_message = line.shown; g_messageGood = good; g_messageAge = 0; Log(line.logged); }
/* Not logged: it repeats what Say just said. */
void Flash(const std::string& text) { g_flash = text; g_flashUntil = g_now + 8000; }

float Text(float x, float y, const std::string& s, float size, HfColour colour, uint32_t align = HF_ALIGN_LEFT, uint32_t face = HF_FACE_BODY)
{
    return g_ui.d->text(g_ui.x + x, g_ui.y + y, s.c_str(), size, face, align, colour);
}

/* Text cut off at a column's edge. */
void Cell(float x, float y, float w, const std::string& s, HfColour colour)
{
    g_ui.d->clip_push(g_ui.x + x, g_ui.y + y - 14, g_ui.x + x + w, g_ui.y + y + 14);
    Text(x, y, s, 17, colour);
    g_ui.d->clip_pop();
}

void Box(float x, float y, float w, float h, HfColour fill, HfColour outline = NONE)
{
    g_ui.d->rect(g_ui.x + x, g_ui.y + y, g_ui.x + x + w, g_ui.y + y + h, fill, outline, outline ? 1.0f : 0.0f);
}

bool Over(float x, float y, float w, float h)
{
    float mx = g_ui.in->x - g_ui.x, my = g_ui.in->y - g_ui.y;
    return mx >= x && mx < x + w && my >= y && my < y + h;
}

bool Button(float x, float y, float w, const char* label, bool on = true, HfColour colour = GOLD, bool filled = false)
{
    const float h = 38;
    bool over = on && Over(x, y, w, h);
    Box(x, y, w, h, filled && on ? colour : over ? HOVER : BOX, on ? colour : LINE);
    Text(x + w / 2, y + h / 2, label, 17, !on ? LINE : filled ? DARK : colour, HF_ALIGN_CENTRE, HF_FACE_TITLE);
    return over && (g_ui.in->pressed & HF_MOUSE_LEFT) != 0;
}

/* A small choice in a row: filled when it is the one chosen. */
bool Pick(float x, float y, float w, const char* label, bool chosen, HfColour colour)
{
    bool over = Over(x, y, w, ROW - 8);
    Box(x, y, w, ROW - 8, chosen ? colour : over ? HOVER : BOX, chosen ? colour : LINE);
    Text(x + w / 2, y + (ROW - 8) / 2, label, 14, chosen ? DARK : DIM, HF_ALIGN_CENTRE, HF_FACE_TITLE);
    return over && (g_ui.in->pressed & HF_MOUSE_LEFT) != 0;
}

std::string Count(size_t n, const char* what) { return std::to_string(n) + " " + what + (n == 1 ? "" : "s"); }

void ReadExport() { g_mine = files::ReadMine(); g_mineAge = 0; }

/* This player's changes as the editor just gave them. */
void SetMine(const std::string& text)
{
    preset::Preset p;
    files::Mine mine;
    mine.live = mine.fresh = true;
    if (preset::Read(text, &p, &mine.error)) mine.fields = std::move(p.fields);
    mine.any = !mine.fields.empty();
    g_mine = std::move(mine);
    g_mineAge = 0;
}

void Go(View view) { g_view = view; g_scroll = 0; g_forceArmed = false; g_staleOk = false; }

/* The plan against this player's newest export; decisions stay where the field did not change. */
void Compare(const Lobby& lobby)
{
    merge::Plan now = merge::Compare(g_mine.fields, g_offer->fields, lobby.Base(g_offer->from));
    merge::KeepChoices(g_plan, &now);
    g_plan = now;
}

void Changed(const Lobby& lobby, const preset::Fields& before)
{
    if (g_view == View::Review && g_offer && preset::Pack(before) != preset::Pack(g_mine.fields)) Compare(lobby);
}

void Refresh(const Lobby& lobby)
{
    if (g_reading || g_working) return;
    preset::Fields before = g_mine.fields;
    if (!editor_link::Found()) { ReadExport(); Changed(lobby, before); return; }
    g_reading = true;
    editor_link::Ask(editor_link::CHANGES, "", [&lobby](bool ok, const std::string& text) {
        g_reading = false;
        preset::Fields had = g_mine.fields;
        if (ok) SetMine(text); else ReadExport();
        Changed(lobby, had);
    });
}

/* With the editor's link: what a press does, on the changes as they are now and not as last read. */
void WithChanges(std::function<void()> then)
{
    g_working = true;
    editor_link::Ask(editor_link::CHANGES, "", [then](bool ok, const std::string& text) {
        g_working = false;
        if (!ok) { Say(text); return; }
        SetMine(text);
        then();
    });
}

/* This player's own changes: the editor's, or without its link the newest EXPORT. True when they are up to date. */
bool DrawMine(const Lobby& lobby, float y)
{
    Box(24, y, W - 48, 64, BOX, g_mine.fresh ? LINE : RED);
    Text(44, y + 22, "YOUR CHANGES", 15, DIM, HF_ALIGN_LEFT, HF_FACE_TITLE);
    std::string line = !g_mine.error.empty() ? "Your last export can't be used: " + g_mine.error :
        g_mine.live ? (g_mine.any ? Count(g_mine.fields.size(), "change") + " in F8" : "None: nothing is changed in F8") :
        g_mine.any ? Count(g_mine.fields.size(), "change") + " in your export \"" + g_mine.name + "\"" :
        g_mine.fresh ? "None: nothing is changed in F8" : "Not exported yet";
    float w = Text(44, y + 45, line, 18, TEXT);
    if (!g_mine.fresh) Text(44 + w + 18, y + 45, "Out of date. Press F8 > PRESETS > EXPORT, then come back.", 17, RED);
    else if (size_t unsent = lobby.Peers().empty() ? 0 : lobby.Unsent(g_mine.fields)) Text(44 + w + 18, y + 45, Count(unsent, "change") + " not sent yet", 17, GOLD);
    else if (g_mine.any) Text(44 + w + 18, y + 45, "up to date", 17, GREEN);
    return g_mine.fresh && g_mine.error.empty();
}

void DrawPlayers(Lobby& lobby, float y)
{
    Text(24, y, "IN THIS LOBBY WITH EDITOR SYNC", 15, DIM, HF_ALIGN_LEFT, HF_FACE_TITLE);
    float x = 24;
    uint64_t unmute = 0;
    for (auto& p : lobby.Peers())
    {
        bool muted = lobby.Muted(p.first);
        x += Text(x, y + 28, lobby.NameOf(p.first), 19, muted ? DIM : TEXT) + (muted ? 12 : 28);
        if (!muted) continue;
        if (Button(x, y + 9, 100, "UNMUTE", true, DIM)) unmute = p.first;
        x += 128;
    }
    if (unmute != 0) lobby.Mute(unmute, false);
    if (lobby.Peers().empty()) Text(24, y + 28, "Nobody else yet", 19, DIM);
}

void StartReview(const Lobby& lobby, const lobby::OfferPtr& offer)
{
    g_offer = offer;
    g_plan = merge::Plan();
    Compare(lobby);
    g_mineAge = 1e9f; /* read again at once, which compares again */
    Go(View::Review);
}

void DrawOffers(Lobby& lobby, float y)
{
    Text(24, y, "SENT TO YOU", 15, DIM, HF_ALIGN_LEFT, HF_FACE_TITLE);
    y += 20;
    if (lobby.Offers().empty()) Text(24, y + 16, "Nothing waiting", 19, DIM);
    lobby::OfferPtr review, dismiss, mute;
    for (auto& [from, offer] : lobby.Offers())
    {
        Box(24, y, W - 48, 50, BOX, LINE);
        Text(44, y + 25, offer->name + " sent " + Count(offer->fields.size(), "change"), 19, TEXT);
        if (Button(W - 356, y + 6, 150, "REVIEW", true, GOLD, true)) review = offer;
        if (Button(W - 194, y + 6, 150, "DISMISS", true, DIM)) dismiss = offer;
        if (Button(W - 478, y + 6, 110, "MUTE", true, RED)) mute = offer;
        y += 58;
    }
    if (dismiss) { Log("DISMISS pressed"); lobby.Dismiss(dismiss); }
    if (mute) { Log("MUTE pressed"); lobby.Mute(mute->from, true); return; }
    if (review) StartReview(lobby, review);
}

const char* VoteText(lobby::Vote vote) { return vote == lobby::Vote::Yes ? "agreed" : vote == lobby::Vote::No ? "refused" : "waiting"; }

/* The player asked: their settings against this player's, one line of counts. */
void DrawForceAsked(Lobby& lobby, float y)
{
    const lobby::Force& f = lobby.Current();
    merge::Plan plan = merge::Compare(g_mine.fields, f.offer->fields, {});
    size_t lost = 0;
    for (auto& own : g_mine.fields) if (!f.offer->fields.count(own.first)) lost++;
    Text(44, y + 28, f.offer->name + " asks to force-apply their settings to everyone", 21, GOLD, HF_ALIGN_LEFT, HF_FACE_TITLE);
    Text(44, y + 60, "All your F8 changes would be replaced: " + std::to_string(plan.Count(State::Conflict)) + " get their value, " + std::to_string(lost) +
        " go back to default, " + std::to_string(plan.Count(State::Add)) + " are new.", 18, TEXT);
    Text(44, y + 88, g_mine.live ? "Nothing happens unless everyone agrees. Then it is applied at once. Backups of yours, staged ones too, are kept in PRESETS." :
        "Nothing happens unless everyone agrees. Your last export stays in PRESETS as your backup.", 17, DIM);
    if (f.own == lobby::Vote::Yes) { Text(44, y + 130, "You agreed. Waiting for the others.", 19, GREEN); return; }
    bool backedUp = g_mine.fresh || g_staleOk;
    if (Button(44, y + 112, 240, backedUp ? "AGREE" : "AGREE, NO BACKUP", true, backedUp ? GREEN : RED, backedUp))
    {
        Log(backedUp ? "AGREE pressed" : "AGREE, NO BACKUP pressed");
        if (backedUp) { lobby.Answer(true); return; }
        g_staleOk = true;
        Say("Your export is out of date. EXPORT in F8 first, or press AGREE to go on without a backup.");
    }
    if (Button(300, y + 112, 180, "REFUSE", true, RED)) { Log("REFUSE pressed"); lobby.Answer(false); return; }
    if (Button(496, y + 112, 220, "REFUSE AND MUTE", true, RED)) { Log("REFUSE AND MUTE pressed"); lobby.Mute(f.offer->from, true); }
}

void DrawForceMine(Lobby& lobby, float y)
{
    const lobby::Force& f = lobby.Current();
    bool voting = f.phase == lobby::Phase::Voting;
    Text(44, y + 28, voting ? "Waiting for everyone to agree to your settings" : "Everyone agreed to your settings", 21, GOLD, HF_ALIGN_LEFT, HF_FACE_TITLE);
    float x = 44;
    for (auto& v : f.votes)
    {
        bool done = !voting && f.done.count(v.first) && f.done.at(v.first);
        std::string state = voting ? VoteText(v.second) : done ? "applied" : "applying";
        x += Text(x, y + 66, lobby.NameOf(v.first) + ": " + state, 19, done || (voting && v.second == lobby::Vote::Yes) ? GREEN : TEXT) + 30;
    }
    if (!voting) Text(44, y + 92, "You have nothing to do: they are your settings already.", 17, DIM);
    if (Button(44, y + 112, 180, voting ? "CALL IT OFF" : "CLOSE", true, voting ? RED : DIM)) { Log(voting ? "CALL IT OFF pressed" : "CLOSE pressed"); lobby.StopForce(); }
}

void DrawForceApply(Lobby& lobby, float y)
{
    const lobby::Force& f = lobby.Current();
    Text(44, y + 28, "Everyone agreed to " + f.offer->name + "'s settings", 21, GOLD, HF_ALIGN_LEFT, HF_FACE_TITLE);
    if (Button(44, y + 60, 260, "SHOW ME THE STEPS", true, GOLD, true)) { g_importForce = true; Go(View::Next); }
}

/* Without the editor's link, or when it refused: the agreed settings as a preset, and the steps. */
void ForceByHand(const Lobby& lobby)
{
    const lobby::OfferPtr& offer = lobby.Current().offer;
    std::string error, written = files::WriteForImport("ALL from " + offer->name, offer->fields, &error);
    if (written.empty()) { Say(error); return; }
    Log("force-apply " + std::to_string(offer->id) + " from " + IdOf(offer->from) + " is left to the player: its preset is written for IMPORT");
    g_import = written;
    g_importForce = true;
    Go(View::Next);
}

/* The fields the editor did not take, read back from it, with both values. One set to its default is no change any more,
 * so a field that is gone counts as taken. */
std::vector<std::string> NotTaken(const preset::Fields& wanted)
{
    std::vector<std::string> out;
    for (auto& w : wanted)
    {
        auto now = g_mine.fields.find(w.first);
        if (now != g_mine.fields.end() && !preset::SameValue(now->second.value, w.second.value))
            out.push_back(w.first + " (is " + preset::Shown(now->second.value) + ", not " + preset::Shown(w.second.value) + ")");
    }
    return out;
}

/* As many to a line as fit: HellForge cuts a log line at 1024 bytes. */
void LogNotTaken(const std::vector<std::string>& fields)
{
    std::string line;
    for (auto& f : fields)
    {
        if (!line.empty() && line.size() + f.size() > 900) { Log("did not take: " + line); line.clear(); }
        line += (line.empty() ? "" : ", ") + f;
    }
    if (!line.empty()) Log("did not take: " + line);
}

/* A preset through the editor: applied, saved, and read back to see that it took. */
void ApplyLinked(editor_link::What what, const preset::Fields& fields, const Line& done, std::function<void(bool)> then)
{
    g_working = true;
    editor_link::Ask(what, preset::Write("Editor Sync", fields), [fields, done, then](bool ok, const std::string& text) {
        g_working = false;
        if (!ok) { Say(text); then(false); return; }
        then(true);
        WithChanges([fields, done] {
            std::vector<std::string> left = NotTaken(fields);
            size_t lost = left.size();
            LogNotTaken(left);
            Say(lost == 0 ? done : done + ", but " + Count(lost, "field") + " did not take: see F8 > PRESETS and the editor's log", lost == 0);
            Flash(g_message);
        });
    });
}

void ForceLinked(Lobby& lobby)
{
    lobby::OfferPtr offer = lobby.Current().offer;
    ApplyLinked(editor_link::APPLY_INSTEAD, offer->fields, Line(offer->name, IdOf(offer->from)) + "'s settings are applied and saved", [&lobby, offer](bool ok) {
        if (lobby.Current().offer != offer) return;
        if (ok) lobby.ForceApplied(); else ForceByHand(lobby);
    });
}

/* The players a force-apply asks, the first few by name. */
std::string Names(const Lobby& lobby)
{
    std::string out;
    size_t n = 0, all = lobby.Peers().size();
    for (auto& p : lobby.Peers())
    {
        if (n == 3 && all > 4) return out + " and " + std::to_string(all - n) + " more";
        out += (n == 0 ? "" : n + 1 == all ? " and " : ", ") + lobby.NameOf(p.first);
        n++;
    }
    return out;
}

void DrawActions(Lobby& lobby, const Status& status, bool ready, float y)
{
    bool can = ready && g_mine.any && !g_working && status.inLobby && !lobby.Peers().empty() && lobby.Sending() < 0 && lobby.Current().phase == lobby::Phase::None;
    auto send = [&lobby](bool force) {
        auto now = [&lobby, force] { std::string why = force ? lobby.AskForce(g_mine.fields) : lobby.SendChanges(g_mine.fields); if (!why.empty()) Say(why); };
        if (g_mine.live) WithChanges(now); else now();
    };
    if (Button(24, y, 300, "SEND MY CHANGES", can, GOLD, true)) { Log("SEND MY CHANGES pressed"); send(false); }
    Text(344, y + 19, "Everyone gets them to review and merge. Nothing of theirs changes until they do.", 17, DIM);
    if (Button(24, y + 50, 300, g_forceArmed ? "ASK EVERYONE NOW?" : "REQUEST FORCE-APPLY", can, RED, g_forceArmed))
    {
        if (!g_forceArmed) g_forceArmed = true;
        else { g_forceArmed = false; Log("REQUEST FORCE-APPLY pressed twice"); send(true); }
    }
    if (g_forceArmed) Text(344, y + 69, "Asks " + Names(lobby) + ". Anyone else here has no Editor Sync and is left out.", 17, RED);
    else Text(344, y + 69, "Your settings replace everyone's, all of them. Only if every player with Editor Sync agrees.", 17, DIM);
    if (lobby.Sending() < 0) return;
    Box(24, y + 100, W - 48, 6, BOX);
    Box(24, y + 100, (W - 48) * lobby.Sending(), 6, GOLD);
}

void DrawHome(Lobby& lobby, const Status& status)
{
    bool ready = DrawMine(lobby, 76);
    DrawActions(lobby, status, ready, 160);
    float y = 290;
    if (lobby.Current().phase != lobby::Phase::None)
    {
        Box(24, y, W - 48, 166, BOX, GOLD);
        if (lobby.Current().mine) DrawForceMine(lobby, y);
        else if (lobby.Current().phase == lobby::Phase::Voting) DrawForceAsked(lobby, y);
        else DrawForceApply(lobby, y);
        y += 190;
    }
    DrawPlayers(lobby, y);
    DrawOffers(lobby, y + 72);
}

struct Look { const char* word; HfColour colour; };
Look LookOf(State state)
{
    switch (state)
    {
    case State::Conflict: return {"CONFLICT", RED};
    case State::Add: return {"NEW", GREEN};
    case State::Update: return {"THEY CHANGED", GREEN};
    case State::Kept: return {"YOU CHANGED", DIM};
    default: return {"THEY RESET", DIM};
    }
}

void DrawRow(merge::Row& r, float y)
{
    Look look = LookOf(r.state);
    if (Over(24, y, W - 48, ROW)) Box(24, y, W - 48, ROW, HF_RGBA(38, 40, 46, 255));
    float cy = y + ROW / 2;
    Cell(36, cy, 130, look.word, look.colour);
    Cell(172, cy, 420, r.label, TEXT);
    Cell(604, cy, 190, r.mine.empty() ? "default" : preset::Shown(r.mine), r.choice == Choice::Mine ? TEXT : DIM);
    Cell(806, cy, 190, r.theirs.empty() ? "default" : preset::Shown(r.theirs), r.choice == Choice::Theirs ? TEXT : DIM);
    if (r.state == State::Removed) { Cell(1010, cy, 200, "reset it in F8 to match", DIM); return; }
    if (Pick(1008, y + 4, 94, "MINE", r.choice == Choice::Mine, GOLD)) r.choice = Choice::Mine;
    if (Pick(1108, y + 4, 94, "THEIRS", r.choice == Choice::Theirs, GOLD)) r.choice = Choice::Theirs;
}

void DrawRows(float y, float h)
{
    float total = (float)g_plan.rows.size() * ROW, most = std::max(0.0f, total - h);
    g_scroll = std::clamp(g_scroll - g_ui.in->wheel * ROW * 3, 0.0f, most);
    g_ui.d->clip_push(g_ui.x + 24, g_ui.y + y, g_ui.x + W - 24, g_ui.y + y + h);
    bool inside = Over(24, y, W - 48, h);
    HfInput none = *g_ui.in;
    const HfInput* real = g_ui.in;
    if (!inside) { none.x = none.y = -1; g_ui.in = &none; } /* rows under the buttons below take no press */
    for (size_t i = 0; i < g_plan.rows.size(); i++)
    {
        float ry = y + (float)i * ROW - g_scroll;
        if (ry > y - ROW && ry < y + h) DrawRow(g_plan.rows[i], ry);
    }
    g_ui.in = real;
    g_ui.d->clip_pop();
    if (most > 0) Box(W - 20, y + h * g_scroll / total, 5, h * h / total, LINE);
}

/* The merge is in: its fields are the base with its sender from now on. */
void FinishMerge(Lobby& lobby)
{
    if (g_offer) lobby.Merged(g_offer);
    g_offer.reset();
    Go(View::Home);
}

/* What was compared is still so: mine as it was then, and every conflict decided. */
bool StillStands(const Lobby& lobby, const std::string& mine)
{
    if (g_view != View::Review || !g_offer) return false;
    if (preset::Pack(g_mine.fields) == mine && g_plan.Unresolved() == 0) return true;
    Compare(lobby);
    Say("Your own changes moved on: look again, then merge");
    return false;
}

void LogMerge(const preset::Fields& taken)
{
    auto count = [](State state, const char* what) { return std::to_string(g_plan.Count(state)) + what; };
    Log("merging send " + std::to_string(g_offer->id) + " from " + IdOf(g_offer->from) + ": " + count(State::Add, " new, ") + count(State::Update, " updated, ") +
        count(State::Conflict, " in conflict, ") + count(State::Kept, " kept, ") + count(State::Removed, " reset by them, ") + std::to_string(g_plan.same) +
        " the same; " + std::to_string(taken.size()) + " taken");
}

void MergeLinked(Lobby& lobby)
{
    std::string mine = preset::Pack(g_mine.fields);
    WithChanges([&lobby, mine] {
        if (!StillStands(lobby, mine)) return;
        preset::Fields taken = g_plan.Taken();
        LogMerge(taken);
        if (taken.empty()) { FinishMerge(lobby); Say("Merged: you kept your own values", true); return; }
        ApplyLinked(editor_link::APPLY_OVER, taken, Line(g_offer->name, IdOf(g_offer->from)) + "'s changes are merged and saved", [&lobby](bool ok) { if (ok) FinishMerge(lobby); });
    });
}

void MergeByHand(Lobby& lobby)
{
    std::string mine = preset::Pack(g_mine.fields);
    ReadExport();
    if (!StillStands(lobby, mine)) return;
    if (!g_mine.fresh && !g_staleOk) { Log("not merged: the export is out of date"); return; }
    preset::Fields taken = g_plan.Taken();
    LogMerge(taken);
    if (taken.empty()) { FinishMerge(lobby); Say("Nothing to import: you kept your own values", true); return; }
    std::string error, written = files::WriteForImport("from " + g_offer->name, taken, &error);
    if (written.empty()) { Say(error); return; }
    Log("the merge is left to the player: its preset is written for IMPORT");
    g_import = written;
    g_importForce = false;
    Go(View::Next);
}

void DrawConflictButtons(bool any, float y)
{
    Choice all = Choice::None;
    if (Button(160, y, 250, "CONFLICTS: ALL MINE", any)) all = Choice::Mine;
    if (Button(422, y, 250, "CONFLICTS: ALL THEIRS", any)) all = Choice::Theirs;
    if (all == Choice::None) return;
    for (auto& r : g_plan.rows) if (r.state == State::Conflict) r.choice = all;
}

/* MERGE, once every conflict is decided and this player's own changes are known. */
void DrawMerge(Lobby& lobby, bool ready, float y)
{
    const float x = W - 314, w = 290;
    int open = g_plan.Unresolved();
    if (open > 0)
    {
        Text(x - 16, y + 19, "Decide " + Count((size_t)open, "conflict") + " first", 18, RED, HF_ALIGN_RIGHT);
        Button(x, y, w, "MERGE", false);
        return;
    }
    if (g_working) { Button(x, y, w, "MERGING...", false); return; }
    if (ready || g_staleOk)
    {
        if (!Button(x, y, w, "MERGE", true, GREEN, true)) return;
        Log("MERGE pressed");
        if (g_mine.live) MergeLinked(lobby); else MergeByHand(lobby);
        return;
    }
    if (!Button(x, y, w, "MERGE WITHOUT EXPORT", true, RED)) return;
    g_staleOk = true;
    Say("Changes you made since your last export are not shown here and could be overwritten. EXPORT first, or press MERGE.");
}

void DrawReview(Lobby& lobby)
{
    bool ready = DrawMine(lobby, 76);
    Text(24, 166, g_offer->name + "'s changes", 23, TEXT, HF_ALIGN_LEFT, HF_FACE_TITLE);
    int conflicts = g_plan.Count(State::Conflict);
    int automatic = g_plan.Count(State::Add) + g_plan.Count(State::Update);
    Text(24, 194, std::to_string(automatic) + " merge by themselves, " + Count((size_t)conflicts, "conflict") + ", " + std::to_string(g_plan.same) +
        " already the same. Your other changes stay as they are.", 17, DIM);
    Text(172, 226, "SETTING", 14, DIM, HF_ALIGN_LEFT, HF_FACE_TITLE);
    Text(604, 226, "YOURS", 14, DIM, HF_ALIGN_LEFT, HF_FACE_TITLE);
    Text(806, 226, "THEIRS", 14, DIM, HF_ALIGN_LEFT, HF_FACE_TITLE);
    Box(24, 240, W - 48, 1, LINE);
    DrawRows(244, 420);
    if (g_plan.rows.empty()) Text(W / 2, 420, "You already have all of these changes", 20, DIM, HF_ALIGN_CENTRE);

    if (Button(24, 690, 120, "BACK", true, DIM)) { Go(View::Home); return; }
    DrawConflictButtons(conflicts > 0, 690);
    DrawMerge(lobby, ready, 690);
}

/* What is left to do in the editor, which alone can apply and save its changes. */
void DrawNext(Lobby& lobby)
{
    bool force = g_importForce;
    if (force && lobby.Current().phase != lobby::Phase::Apply) { Go(View::Home); return; }
    Text(24, 110, "Last step, in the F8 editor", 26, TEXT, HF_ALIGN_LEFT, HF_FACE_TITLE);
    float y = 160;
    int n = 1;
    auto step = [&](const std::string& text) { Text(40, y, std::to_string(n++) + ".", 21, GOLD); Text(76, y, text, 21, TEXT); y += 46; };
    step("Close this panel (F7) and open the editor (F8)");
    if (force) step("On the BROWSE tab press RESET TO DEFAULTS, so nothing of yours is left over");
    step("Open the PRESETS tab and press REFRESH");
    step("Press IMPORT on \"" + g_import + "\"");
    step("Press APPLY: it takes effect and is saved");
    step("Come back here (F7) and press the button below");
    Text(40, y + 10, force ? "Your last export is still in PRESETS, if you want your own settings back later." :
        "Until you press APPLY nothing of yours has changed.", 18, DIM);
    y += 60;
    if (Button(40, y, 320, "I PRESSED APPLY", true, GREEN, true))
    {
        Log("I PRESSED APPLY pressed");
        if (!force) { FinishMerge(lobby); return; }
        lobby.ForceApplied();
        Go(View::Home);
        return;
    }
    if (!Button(380, y, 200, force ? "NOT NOW" : "BACK", true, DIM)) return;
    Go(force ? View::Home : View::Review);
}

void DrawFooter(const Lobby& lobby, const Status& status, float dt)
{
    g_noteAge += dt;
    g_messageAge += dt;
    if (g_noteSeen != lobby.NoteCount()) { g_noteSeen = lobby.NoteCount(); g_noteAge = 0; }
    if (!g_message.empty() && g_messageAge < 9) Text(24, H - 26, g_message, 18, g_messageGood ? GREEN : RED);
    else if (status.hostStats) Text(24, H - 26, "The host has \"Everyone plays with my editor changes\" on, so joined players can't import. Turn it off to merge.", 17, RED);
    else if (!lobby.Note().empty() && g_noteAge < 12) Text(24, H - 26, lobby.Note(), 18, GOLD);
    else Text(24, H - 26, status.inLobby ? "F7 or Esc closes this" : "You are playing alone: join or host a lobby to share changes", 17, DIM);
}
/* What the player is told or asked outside the panel, the most pressing first. */
enum class About { Nothing, Vote, Steps, Flash, Offer };
struct Request { About about = About::Nothing; lobby::OfferPtr offer; };
std::set<lobby::OfferPtr> g_later; /* offers put off in F8: they wait in the panel's list */
bool g_open = false, g_openAsked = false, g_inEditor = false;
Request g_shown;
uint32_t g_shownId = 0;
std::string g_loss; /* what a yes to the vote shown costs this player; "" not known yet */
uint64_t g_lossAt = 0;

/* Counted again every few seconds: the player may go on editing while the others answer. */
void CountLoss()
{
    if (g_now < g_lossAt || g_working || g_reading) return;
    g_lossAt = g_now + 3000;
    lobby::OfferPtr offer = g_shown.offer;
    g_reading = true;
    editor_link::Ask(editor_link::CHANGES, "", [offer](bool ok, const std::string& text) {
        g_reading = false;
        if (!ok || g_shown.offer != offer) return;
        SetMine(text);
        size_t lost = 0;
        for (auto& own : g_mine.fields)
        {
            auto theirs = offer->fields.find(own.first);
            lost += theirs == offer->fields.end() || !preset::SameValue(theirs->second.value, own.second.value);
        }
        g_loss = lost == 0 ? ". You lose nothing" : ". You would lose " + Count(lost, "change");
    });
}

lobby::OfferPtr NewOffer(const Lobby& lobby)
{
    for (auto& o : lobby.Offers()) if (!g_later.count(o.second)) return o.second;
    return nullptr;
}

Request Wanted(const Lobby& lobby)
{
    const lobby::Force& f = lobby.Current();
    if (f.phase == lobby::Phase::Voting && !f.mine && f.own == lobby::Vote::Waiting) return {About::Vote, f.offer};
    if (g_now < g_flashUntil) return {About::Flash, nullptr};
    if (g_working) return {};
    if (f.phase == lobby::Phase::Apply && !f.mine) return {About::Steps, f.offer};
    if (lobby::OfferPtr offer = NewOffer(lobby)) return {About::Offer, offer};
    return {};
}

editor_link::Bar BarOf(const Request& r)
{
    switch (r.about)
    {
    case About::Vote: return {g_shownId, r.offer->name + " asks to replace everyone's F8 changes with theirs" + g_loss, "AGREE", "REFUSE", false};
    case About::Steps: return {g_shownId, r.offer->name + "'s settings could not be applied for you", "STEPS", "", true};
    case About::Flash: return {g_shownId, g_flash, "", "", false};
    case About::Offer: return {g_shownId, r.offer->name + " sent " + Count(r.offer->fields.size(), "change") + ". REVIEW closes F8 and keeps what you staged", "REVIEW", "LATER", true};
    default: return {g_shownId, "", "", "", false};
    }
}

void Pressed(Lobby& lobby, const Request& r, bool yes)
{
    editor_link::Bar bar = BarOf(r);
    Log((yes ? bar.yes : bar.no) + " pressed in F8");
    if (r.about == About::Vote) { lobby.Answer(yes); return; }
    if (r.about == About::Offer && !yes) { g_later.insert(r.offer); return; }
    if (!yes) return;
    if (r.about == About::Offer) StartReview(lobby, r.offer);
    if (r.about == About::Steps) { g_importForce = true; Go(View::Next); }
    g_openAsked = true;
}

/* The request, in F8 while that is open. */
void AskInEditor(Lobby& lobby)
{
    for (auto it = g_later.begin(); it != g_later.end();)
    {
        auto still = lobby.Offers().find((*it)->from);
        if (still != lobby.Offers().end() && still->second == *it) ++it; else it = g_later.erase(it);
    }
    Request now = g_open ? Request() : Wanted(lobby);
    if (now.about != g_shown.about || now.offer != g_shown.offer) { g_shown = now; g_shownId++; g_loss.clear(); g_lossAt = 0; }
    if (now.about == About::Vote && g_inEditor) CountLoss();
    int pressed;
    g_inEditor = editor_link::ShowBar(BarOf(now), &pressed);
    if (pressed != 0) Pressed(lobby, now, pressed == 1);
}
} // namespace

void LogTo(std::function<void(const std::string&)> log) { g_log = std::move(log); }

bool TakeOpen()
{
    bool asked = g_openAsked;
    g_openAsked = false;
    return asked;
}

void Opened(bool open)
{
    g_open = open;
    if (!open) { g_forceArmed = false; return; }
    g_mineAge = 1e9f; /* read again on the first frame */
    g_message.clear();
}

void Draw(Lobby& lobby, const Status& status, const HfDraw& d, const HfInput& in, float dt)
{
    g_ui = {&d, &in, (d.width - W) / 2, (d.height - H) / 2};
    g_mineAge += dt;
    if (g_mineAge > 2) Refresh(lobby);
    if (g_view == View::Review && !g_offer) Go(View::Home);
    d.rect(0, 0, d.width, d.height, HF_RGBA(0, 0, 0, 130), NONE, 0);
    Box(0, 0, W, H, BACK, LINE);
    Box(0, 0, W, 4, GOLD);
    Text(24, 40, "EDITOR SYNC", 28, GOLD, HF_ALIGN_LEFT, HF_FACE_TITLE);
    if (g_view == View::Home) DrawHome(lobby, status);
    else if (g_view == View::Review) DrawReview(lobby);
    else DrawNext(lobby);
    DrawFooter(lobby, status, dt);
}

void Tick(Lobby& lobby, uint64_t now)
{
    g_now = now;
    editor_link::Poll(now);
    AskInEditor(lobby);
    const lobby::Force& f = lobby.Current();
    if (f.phase != lobby::Phase::Apply || f.mine || f.offer == g_forceSeen) return;
    g_forceSeen = f.offer;
    if (editor_link::Found()) ForceLinked(lobby); else ForceByHand(lobby);
}

bool WantsNotice(const Lobby& lobby) { return !g_inEditor && Wanted(lobby).about != About::Nothing; }

void DrawNotice(const Lobby& lobby, const HfDraw& d)
{
    /* F8 may keep F7 for itself while it is open, and an editor without a bar cannot ask there */
    std::string key = editor_link::Found() ? ". F7 " : ". Close F8, then F7 ", text;
    Request r = Wanted(lobby);
    if (r.about == About::Vote) text = r.offer->name + " asks to force-apply their settings" + key + "to answer";
    else if (r.about == About::Steps) text = "Everyone agreed to " + r.offer->name + "'s settings" + key + "for the steps";
    else if (r.about == About::Flash) text = g_flash;
    else if (r.about == About::Offer) text = r.offer->name + " sent editor changes" + key + "to review";
    if (text.empty()) return;
    float w = d.text_width(text.c_str(), 19, HF_FACE_BODY) + 48, x = (d.width - w) / 2;
    d.rect(x, 24, x + w, 66, BACK, GOLD, 1);
    d.text(d.width / 2, 45, text.c_str(), 19, HF_FACE_BODY, HF_ALIGN_CENTRE, TEXT);
}
} // namespace panel
