#include "panel.h"
#include <algorithm>
#include "version.h"

namespace panel
{
using lobby::Phase;
using lobby::Vote;
using ui::LABEL;
using ui::SMALL;
using ui::Style;
using ui::TINY;

constexpr float BODY = W - 2 * EDGE, ROWS = 40;

void Panel::OpenTab(View to)
{
    if (to != View::Review) { Go(to); return; }
    const auto& offers = lobby.Offers();
    if (offers.empty()) return;
    auto same = offer ? offers.find(offer->from) : offers.end();
    StartReview(same != offers.end() && same->second == offer ? offer : offers.begin()->second);
}

/* As the F8 editor's: the title, the tabs, and the X at the right end. */
void Panel::DrawHeader()
{
    ui.Box(-4, -4, W + 8, H + 8, 0x50000000);
    ui.Box(0, 0, W, H, ui.theme.panel);
    ui.Box(0, 0, W, HEAD, ui.theme.header);
    ui.Box(0, HEAD - 1, W, 1, ui.theme.line);
    float x = EDGE + ui.Title(EDGE, HEAD / 2, "EDITOR", ui::TITLE, ui.theme.text) + 8;
    x += ui.Title(x, HEAD / 2, "SYNC", ui::TITLE, ui::BRAND) + 24;

    std::vector<std::pair<View, std::string>> tabs = {{View::Lobby, "LOBBY"}, {View::Send, "SEND"}};
    const size_t offers = lobby.Offers().size();
    if (offers > 0 || view == View::Review) tabs.push_back({View::Review, offers > 0 ? "REVIEW  " + std::to_string(offers) : "REVIEW"});
    tabs.push_back({View::History, "HISTORY"});
    const View at = view == View::Preview || view == View::Next ? View::Lobby : view;
    View to = view;
    for (size_t i = 0; i < tabs.size(); i++)
    {
        if (ui.Tab(x, HEAD, tabs[i].second, tabs[i].first == at)) to = tabs[i].first;
        if (ui.KeyPressed(ui::KEY_TAB) && !typing && tabs[i].first == at) to = tabs[(i + 1) % tabs.size()].first;
    }
    if (ui.KeyPressed(ui::KEY_TAB)) search.focus = false;
    if (ui.Close(W - 50, 12)) { Log("closed with the X"); closeAsked = true; }
    if (lobby.Current().phase != Phase::None && at != View::Lobby && ui.Chip(W - 62, HEAD / 2, lobby.Current().mine ? "YOUR REQUEST" : "ANSWER NEEDED")) to = View::Lobby;
    if (to != view) OpenTab(to);
}

/* A page's title and the line under it. Without the editor's API the last EXPORT stands for this player's changes, so
 * that line says when it has to be a new one. */
void Panel::DrawHeading(const std::string& title, const std::string& about, float w)
{
    ui.Title(EDGE, HEAD + 25, title, ui::HEADING, ui.theme.text);
    const bool export_ = view == View::Lobby || view == View::Send || view == View::Review, loss = view == View::Preview && !mine.leftOut.empty();
    std::string wrong = !export_ ? "" : !mine.error.empty() ? "Your last export can't be used: " + mine.error : !mine.fresh ? "Your export is out of date. Press F8 > PRESETS > EXPORT, then come back." : "";
    ui.Cell(EDGE, HEAD + 48, w, wrong.empty() ? about : wrong, wrong.empty() && !loss ? ui.theme.faint : ui.theme.error, SMALL);
}

/* A table's column titles. */
void Panel::DrawStrip(float y, const std::vector<std::pair<float, const char*>>& columns)
{
    ui.Box(0, y, W, STRIP, ui.theme.header);
    for (auto& c : columns) ui.Title(c.first, y + STRIP / 2, c.second, TINY, ui.theme.faint);
}

/* A table row's wash under the mouse; the middle of its text. */
float Panel::DrawRow(float y)
{
    if (ui.Over(8, y, W - 16, ROWS)) ui.Box(8, y + 2, W - 16, ROWS - 4, ui.theme.hover);
    return y + ROWS / 2;
}

/* The players a force-apply asks, the first few by name. */
std::string Panel::Names() const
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

bool Panel::CanSend() const
{
    return Ready() && mine.any && !working && status.inLobby && !lobby.Peers().empty() && lobby.Sending() < 0 && lobby.Current().phase == Phase::None;
}

/* The second press of MAKE EVERYONE USE MINE, or CANCEL. True while it waits for one. */
bool Panel::DrawArmed(float x)
{
    if (!forceArmed) return false;
    if (ui.Button(x - 110, ACTIONS, 100, "CANCEL")) { forceArmed = false; return true; }
    if (ui.Button(x, ACTIONS, W - EDGE - x, "ASK THEM NOW", Style::Danger)) { forceArmed = false; Send(true, false); }
    return true;
}

/* Ctrl+Enter presses the gold button of a page. AGREE and the red ones change everyone's settings and take the mouse alone. */
bool Panel::GoldKey()
{
    if (typing || !ui.Control() || !ui.KeyPressed(ui::KEY_RETURN)) return false;
    ui.Sounds(ui::Tone::Click);
    return true;
}

/* The page's keys at the left of the footer, up to its buttons at end: the last ones go where they do not fit. */
void Panel::Hints(float x, float end, std::string keys)
{
    if (typing) keys = "Type to filter   Enter done   Del clear   Backspace erase";
    while (!keys.empty() && x + ui.Keys(x, 0, keys, SMALL, 0, false) > end - 12)
    {
        const size_t cut = keys.rfind("   ");
        keys.resize(cut == std::string::npos ? 0 : cut);
    }
    ui.Keys(x, H - FOOT / 2, keys, SMALL, ui.theme.faint);
}

/* In the F8 editor's order: the gold one first, then the way back, and the red one at the end. */
void Panel::DrawActions()
{
    const float all = 240, undoW = 100, send = 210, third = W - EDGE - all, second = third - 10 - undoW, first = (view == View::History ? third : second) - 10 - send;
    const bool can = CanSend(), news = lobby.Peers().empty() || lobby.Unsent(mine.fields) > 0;
    forceArmed = forceArmed && can;
    if (DrawArmed(third)) return;

    const float going = lobby.Sending();
    std::string label = going >= 0 ? "SENDING..." : !mine.any ? "NOTHING TO SEND" : !news ? "ALL SENT" : mine.fields.size() == 1 ? "SEND 1 CHANGE" : "SEND ALL " + std::to_string(mine.fields.size()) + " CHANGES";
    if (ui.Button(first, ACTIONS, send, label, can && news ? Style::Primary : Style::Disabled) || (can && news && GoldKey())) { Send(false, false); return; }
    if (going >= 0) ui.Box(first, ACTIONS + ui::BUTTON - 3, send * going, 3, ui.theme.gold);
    const undo::Step* last = link.CanReset() ? steps.Last() : nullptr;
    /* HISTORY has one on each line */
    if (view != View::History && ui.Button(second, ACTIONS, undoW, "UNDO", last && !working ? Style::Normal : Style::Disabled)) { PressUndo(last->id); return; }
    if (ui.Button(third, ACTIONS, all, "MAKE EVERYONE USE MINE", can ? Style::Danger : Style::Disabled)) forceArmed = true;

    if (ui.Over(first, ACTIONS, send, ui::BUTTON)) hint = !mine.any ? "Nothing is changed in F8. Edit a field there, then press APPLY." : "They look at your changes and take what they want. Nothing of theirs changes until then.";
    if (view != View::History && ui.Over(second, ACTIONS, undoW, ui::BUTTON)) hint = last ? UndoHint(*last) : "Undoes the last merge. There is nothing to undo.";
    if (ui.Over(third, ACTIONS, all, ui::BUTTON)) hint = "Replaces everyone's F8 settings with yours. You are asked once more, and then all of them have to agree.";
}

/* It says what is lost for good, and has to be pressed again after that. */
bool Panel::AgreeButton(float x, float y)
{
    bool backedUp = mine.fresh || staleOk, told = !mine.leftOut.empty() && gapOk == lobby.Current().offer;
    std::string label = told ? "AGREE AND LOSE " + std::to_string(mine.leftOut.size()) : backedUp ? "AGREE" : "AGREE, NO BACKUP";
    if (voteSeen != lobby.Current().offer) { voteSeen = lobby.Current().offer; voteSince = now; }
    /* the box can come up under a mouse that was about to press something else */
    return ui.Button(x, y, 200, label, backedUp && !told ? Style::Primary : Style::Danger) && now - voteSince >= 600;
}

/* The player asked: their settings against this player's, one line of counts. */
void Panel::DrawForceAsked(float y)
{
    const lobby::Force& f = lobby.Current();
    merge::Plan of = merge::Compare(mine.fields, f.offer->fields, {});
    size_t lost = 0;
    for (auto& own : mine.fields) if (!f.offer->fields.count(own.first)) lost++;
    ui.Title(EDGE + 16, y + 24, f.offer->name + " wants everyone to use their settings", 18, ui.theme.gold);
    std::string what;
    auto part = [&](size_t n, const char* does) { if (n > 0) what += (what.empty() ? "" : ", ") + std::to_string(n) + does; };
    part((size_t)of.Count(merge::State::Conflict), " get their value");
    part(lost, " go back to default");
    part((size_t)of.Count(merge::State::Add), " are new");
    ui.Text(EDGE + 16, y + 52, what.empty() ? "Your F8 changes are the same as theirs already." : "All your F8 changes would be replaced: " + what + ".", LABEL, ui.theme.text);
    std::string gap = Gap();
    if (!gap.empty()) ui.Cell(EDGE + 16, y + 74, BODY - 32, gap, ui.theme.error, SMALL);
    else ui.Text(EDGE + 16, y + 74, mine.live ? "Nothing happens unless everyone agrees. UNDO puts yours back until the game closes. To keep them longer, EXPORT in F8 first." :
        "Nothing happens unless everyone agrees. Your last export stays in PRESETS as your backup. Changes F8 can't export are lost.", SMALL, ui.theme.faint);
    if (ui.Button(W - EDGE - 216, y + 96, 200, "SEE WHAT CHANGES")) { ComparePreview(); Go(View::Preview); return; }
    if (f.own == Vote::Yes) { ui.Text(EDGE + 16, y + 113, "You agreed. Waiting for the others.", LABEL, ui.theme.ok); return; }
    if (AgreeButton(EDGE + 16, y + 96)) { Agree(); return; }
    if (ui.Button(EDGE + 228, y + 96, 140, "REFUSE", Style::Danger)) { Log("REFUSE pressed"); lobby.Answer(false); return; }
    if (ui.Button(EDGE + 380, y + 96, 180, "REFUSE AND MUTE", Style::Danger)) { Log("REFUSE AND MUTE pressed"); synced.erase(f.offer->from); lobby.Mute(f.offer->from, true); }
}

static const char* VoteText(Vote vote) { return vote == Vote::Yes ? "agreed" : vote == Vote::No ? "refused" : "waiting"; }

void Panel::DrawForceMine(float y)
{
    const lobby::Force& f = lobby.Current();
    bool voting = f.phase == Phase::Voting;
    ui.Title(EDGE + 16, y + 24, voting ? "Waiting for everyone to agree to your settings" : "Everyone agreed to your settings", 18, ui.theme.gold);
    float x = EDGE + 16;
    for (auto& v : f.votes)
    {
        bool done = !voting && f.done.count(v.first) && f.done.at(v.first);
        std::string state = voting ? VoteText(v.second) : done ? "applied" : "applying";
        x += ui.Text(x, y + 54, lobby.NameOf(v.first) + ": " + state, LABEL, done || (voting && v.second == Vote::Yes) ? ui.theme.ok : ui.theme.text) + 28;
    }
    if (!voting) ui.Text(EDGE + 16, y + 76, "You have nothing to do: they are your settings already.", SMALL, ui.theme.faint);
    if (ui.Button(EDGE + 16, y + 96, 160, voting ? "CALL IT OFF" : "CLOSE", voting ? Style::Danger : Style::Normal)) { Log(voting ? "CALL IT OFF pressed" : "CLOSE pressed"); lobby.StopForce(); }
}

void Panel::DrawForceApply(float y)
{
    ui.Title(EDGE + 16, y + 24, "Everyone agreed to " + lobby.Current().offer->name + "'s settings", 18, ui.theme.gold);
    if (working) { ui.Text(EDGE + 16, y + 60, "Applying them...", LABEL, ui.theme.text); return; }
    if (ui.Button(EDGE + 16, y + 48, 220, "SHOW ME THE STEPS", Style::Primary)) { importForce = true; Go(View::Next); }
}

void Panel::DrawPlayer(uint64_t id, const lobby::Peer& peer, float y)
{
    const float w = 120, sync = W - EDGE - w, cy = DrawRow(y);
    const bool muted = lobby.Muted(id), on = synced.count(id) != 0, over = ui.Over(8, y, W - 16, ROWS);
    ui.Cell(EDGE, cy, 400, lobby.NameOf(id), muted ? ui.theme.faint : ui.theme.text);
    std::string about = muted ? "muted" : !peer.version.empty() && peer.version != VERSION ? "has version " + peer.version + ", you have " + VERSION : "";
    ui.Text(sync - 100, cy, about, SMALL, ui.theme.faint, HF_ALIGN_RIGHT);
    if (link.Found() && !muted && ui.Over(sync, y + 4, w, ROWS - 8)) hint = "They get your changes and you get theirs, by themselves. Conflicts wait for you.";
    if ((over || muted) && ui.Link(sync - 18, cy, muted ? "UNMUTE" : "MUTE", HF_ALIGN_RIGHT))
    {
        Log(muted ? "UNMUTE pressed" : "MUTE pressed");
        synced.erase(id);
        lobby.Mute(id, !muted);
        return;
    }
    if (!link.Found() || muted || !ui.Button(sync, y + 4, w, on ? "SYNC: ON" : "SYNC: OFF", on ? Style::Primary : Style::Normal, ROWS - 8)) return;
    if (on) synced.erase(id); else synced.insert(id);
    autoTried.clear();
    autoAt = now;
    Log("SYNC switched " + std::string(on ? "off for " : "on for ") + lobby::IdOf(id));
}

void Panel::DrawPlayers(float y)
{
    DrawStrip(y, {{EDGE, "PLAYERS WITH EDITOR SYNC"}});
    y += STRIP + 4;
    if (lobby.Peers().empty()) ui.Text(EDGE, y + 18, "Nobody else yet", SMALL, ui.theme.faint);
    for (auto& p : lobby.Peers()) { DrawPlayer(p.first, p.second, y); y += ROWS; }
}

/* The selected offer: the arrows move it, and the list scrolls to it. */
uint64_t Panel::OfferKeys(float h)
{
    const auto& offers = lobby.Offers();
    if (offers.empty()) return 0;
    auto at = offers.find(cursorFrom);
    if (at == offers.end()) at = offers.begin();
    const uint64_t before = at->first;
    if (ui.KeyPressed(ui::KEY_DOWN) && std::next(at) != offers.end()) ++at;
    if (ui.KeyPressed(ui::KEY_UP) && at != offers.begin()) --at;
    if (ui.KeyPressed(ui::KEY_HOME)) at = offers.begin();
    if (ui.KeyPressed(ui::KEY_END)) at = std::prev(offers.end());
    const float top = STRIP + 4 + (float)std::distance(offers.begin(), at) * ROWS;
    if (at->first != before) scroll.at = std::clamp(scroll.at, top + ROWS - h, top);
    return cursorFrom = at->first;
}

void Panel::DrawOffers(float& y)
{
    lobby::OfferPtr review, dismiss;
    DrawStrip(y, {{EDGE, "SENT TO YOU"}});
    y += STRIP + 4;
    for (auto& [from, sent] : lobby.Offers())
    {
        if (from == cursorFrom) { ui.Box(8, y + 2, W - 16, ROWS - 4, ui::Wash(ui.theme.gold, 34)); ui.Box(8, y + 2, 3, ROWS - 4, ui.theme.gold); }
        if (from == cursorFrom && !ui.Control() && ui.KeyPressed(ui::KEY_RETURN)) { ui.Sounds(ui::Tone::Click); review = sent; }
        const float cy = DrawRow(y);
        ui.Cell(EDGE, cy, 700, sent->name + " sent " + Count(sent->fields.size(), "change") + (sent->part ? ", part of theirs" : ""), ui.theme.text);
        if (ui.Button(W - EDGE - 120, y + 4, 120, "REVIEW", Style::Primary, ROWS - 8)) review = sent;
        if (ui.Button(W - EDGE - 230, y + 4, 100, "DISMISS", Style::Normal, ROWS - 8)) dismiss = sent;
        y += ROWS;
    }
    if (dismiss) { Log("DISMISS pressed"); lobby.Dismiss(dismiss); }
    if (review) StartReview(review);
}

void Panel::DrawLobby()
{
    const size_t players = lobby.Peers().size(), offers = lobby.Offers().size();
    DrawHeading("LOBBY", status.inLobby ? "Send your F8 changes to the others, and merge what they send you" : "You are playing alone: join or host a lobby to share changes");
    float y = TABLE;
    const Phase phase = lobby.Current().phase;
    if (phase != Phase::None)
    {
        ui.Box(EDGE, y, BODY, 142, ui.theme.panelAlt, ui.theme.gold);
        if (lobby.Current().mine) DrawForceMine(y);
        else if (phase == Phase::Voting) DrawForceAsked(y);
        else DrawForceApply(y);
        y += 158;
    }
    if (view != View::Lobby) return; /* a press above opened another page */
    const float top = y, h = BODY_END - 4 - top, head = STRIP + 4;
    OfferKeys(h);
    ui.Scrolls(scroll, 0, top, W, h, (offers ? head + (float)offers * ROWS + 14 : 0) + head + (float)std::max<size_t>(players, 1) * ROWS, offers == 0);
    ui.Clip(0, top, W, h);
    y -= scroll.at;
    if (offers) { DrawOffers(y); y += 14; }
    if (view == View::Lobby) DrawPlayers(y);
    ui.Unclip();
}

/* What is left to do in the editor, which alone can apply and save its changes. */
void Panel::DrawNext()
{
    bool force = importForce;
    if (force && lobby.Current().phase != Phase::Apply) { Go(View::Lobby); return; }
    DrawHeading("Last step, in the F8 editor", force ? "Your last export is still in PRESETS, if you want your own settings back later" : "Until you press APPLY nothing of yours has changed");
    float y = TABLE + 24;
    int n = 1;
    auto step = [&](const std::string& text) { ui.Title(EDGE + 16, y, std::to_string(n++) + ".", 17, ui.theme.gold); ui.Text(EDGE + 48, y, text, 17, ui.theme.text); y += 40; };
    step("Close this panel (F7) and open the editor (F8)");
    if (force) step("On the BROWSE tab press RESET TO DEFAULTS, so nothing of yours is left over");
    step("Open the PRESETS tab and press REFRESH");
    step("Press IMPORT on \"" + import + "\"");
    step("Press APPLY: it takes effect and is saved");
    step("Come back here (F7) and press the button below");
    y += 6;
    if (ui.Button(EDGE + 16, y, 240, "I PRESSED APPLY", Style::Primary))
    {
        Log("I PRESSED APPLY pressed");
        if (!force) { FinishMerge(); return; }
        lobby.ForceApplied();
        Go(View::Lobby);
        return;
    }
    if (ui.Button(EDGE + 268, y, 140, force ? "NOT NOW" : "BACK")) Go(force ? View::Lobby : View::Review);
}

static std::string Ago(uint64_t ms)
{
    uint64_t s = ms / 1000;
    return s < 60 ? std::to_string(s) + " s ago" : s < 3600 ? std::to_string(s / 60) + " min ago" : std::to_string(s / 3600) + " h ago";
}

/* A merge's settings and its UNDO; the line that says it was undone has one too, which takes that back. */
void Panel::DrawStep(int line, float y)
{
    const undo::Step* step = steps.Of(line);
    if (step == nullptr) return;
    const float w = 80, x = W - EDGE - 14 - w;
    if (step->id == line) ui.Text(x - 14, y + ui::ROW / 2, Count(step->count, "setting"), SMALL, ui.theme.faint, HF_ALIGN_RIGHT);
    if (step->id == line && !step->on) { ui.Text(x + w / 2, y + ui::ROW / 2, "UNDONE", TINY, ui.theme.faint, HF_ALIGN_CENTRE, HF_FACE_TITLE); return; }
    if (!link.CanReset()) return;
    const bool pressed = ui.Button(x, y + 3, w, "UNDO", working ? Style::Disabled : Style::Normal, ui::ROW - 6);
    if (ui.Over(x, y + 3, w, ui::ROW - 6)) hint = UndoHint(*step);
    if (pressed) PressUndo(step->id);
}

void Panel::DrawHistory()
{
    const auto& events = lobby.History();
    DrawHeading("HISTORY", "What happened, the newest first. Each merge can be undone on its own, until the game closes");
    DrawStrip(TABLE, {{EDGE, "WHEN"}, {EDGE + 110, "WHAT"}});
    const float y = TABLE + STRIP + 2, h = BODY_END - y - 4;
    if (events.empty()) ui.Text(EDGE, y + 20, "Nothing yet", SMALL, ui.theme.faint);
    ui.Scrolls(scroll, 0, y, W, h, (float)events.size() * ui::ROW);
    ui.Clip(0, y, W, h);
    float at = y - scroll.at;
    for (auto& e : events)
    {
        if (at > y - ui::ROW && at < y + h)
        {
            ui.Text(EDGE, at + ui::ROW / 2, Ago(now > e.at ? now - e.at : 0), SMALL, ui.theme.faint);
            ui.Cell(EDGE + 110, at + ui::ROW / 2, BODY - (e.step ? 330 : 130), e.text, ui.theme.text);
            DrawStep(e.step, at);
        }
        at += ui::ROW;
    }
    ui.Unclip();
}

/* The page's buttons, where F8 has APPLY, and the keys. */
void Panel::DrawFooter()
{
    ui.Box(0, H - FOOT, W, FOOT, ui.theme.header);
    ui.Box(0, H - FOOT, W, 1, ui.theme.line);
    switch (view)
    {
    case View::Lobby: case View::History:
        Hints(EDGE, W - EDGE - 570, std::string("F7 close   Tab next tab   ") + (view == View::History ? "\xE2\x86\x91\xE2\x86\x93 scroll   " : lobby.Offers().empty() ? "" : "\xE2\x86\x91\xE2\x86\x93 select   Enter review   ") + "Ctrl+Enter send all");
        DrawActions();
        break;
    case View::Send: DrawChooseActions(); break;
    case View::Review: DrawReviewActions(); break;
    case View::Preview: DrawPreviewActions(); break;
    case View::Next: Hints(EDGE, W - EDGE, "F7 close   Tab next tab"); break; /* its buttons are under the steps: here one would come up under a second press of MERGE */
    }
}

/* The line over the footer: what the last press came to on the right, and on the left what a button does, if both fit. */
void Panel::DrawStatus(float dt)
{
    noteAge += dt;
    messageAge += dt;
    if (noteSeen != lobby.NoteCount()) { noteSeen = lobby.NoteCount(); noteAge = 0; }
    const float y = BODY_END + STATUS / 2, room = W - 2 * EDGE;
    ui.Box(0, BODY_END, W, STATUS, ui.theme.header);
    ui.Box(0, BODY_END, W, 1, ui.theme.line);
    std::string left = hint;
    uint32_t colour = ui.theme.faint;
    if (forceArmed) { left = "All F8 changes of " + Names() + " are replaced with yours, but only if all of them agree."; colour = ui.theme.error; }
    else if (left.empty() && status.hostStats) { left = "The host has \"Everyone plays with my editor changes\" on, so joined players can't import. Turn it off to merge."; colour = ui.theme.error; }
    else if (left.empty() && !lobby.Note().empty() && noteAge < 12) { left = lobby.Note(); colour = ui.theme.gold; }
    float said = !forceArmed && !message.empty() && messageAge < 9 ? ui.Width(message, SMALL) : 0;
    if (said > 0) ui.Cell(std::max(EDGE, W - EDGE - said), y, room, message, messageGood ? ui.theme.ok : ui.theme.error, SMALL);
    if (said == 0 || ui.Width(left, SMALL) + said + 24 < room) ui.Cell(EDGE, y, room, left, colour, SMALL);
}

void Panel::Draw(const Status& of, const HfDraw& d, const HfInput& in, float dt)
{
    status = of;
    ui.Begin(d, in, link.Look(), W, H, dt);
    typing = search.focus;
    mineAge += dt;
    hint.clear();
    Refresh();
    if (view == View::Review && !offer) Go(View::Lobby);
    if (view == View::Preview && (lobby.Current().phase != Phase::Voting || lobby.Current().mine)) Go(View::Lobby);
    d.rect(0, 0, d.width, d.height, HF_RGBA(0, 0, 0, 130), ui::NONE, 0);
    DrawHeader();
    switch (view)
    {
    case View::Lobby: DrawLobby(); break;
    case View::Send: DrawChoose(); break;
    case View::Review: DrawReview(); break;
    case View::Preview: DrawPreview(); break;
    case View::Next: DrawNext(); break;
    case View::History: DrawHistory(); break;
    }
    DrawFooter();
    DrawStatus(dt);
    ui::Tone tone;
    if (ui.TakeSound(&tone)) link.Sound(tone);
}
} // namespace panel
