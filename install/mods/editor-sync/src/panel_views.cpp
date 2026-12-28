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

constexpr float BODY = W - 2 * EDGE;

void Panel::DrawFrame()
{
    ui.Box(-3, -3, W + 6, H + 6, 0x50000000);
    ui.Box(0, 0, W, H, ui.theme.panel, ui.theme.line);
    ui.Box(0, 0, W, HEAD, ui.theme.header);
    ui.Box(0, 0, W, 3, ui.theme.gold);
    ui.Title(EDGE, HEAD / 2 + 1, "EDITOR SYNC", ui::TITLE, ui.theme.text);
    ui.Box(0, H - FOOT, W, FOOT, ui.theme.header);
}

void Panel::DrawTabs()
{
    struct Tab { const char* label; View to; bool on; };
    const Tab tabs[] = {{"LOBBY", View::Lobby, true}, {"CHOOSE", View::Choose, true}, {"REVIEW", View::Review, offer != nullptr}, {"HISTORY", View::History, true}};
    float x = 220;
    for (const Tab& tab : tabs)
    {
        if (!tab.on) continue;
        bool here = view == tab.to, over = ui.Over(x, 0, 120, HEAD);
        if (here || over) ui.Box(x, 3, 120, HEAD - 3, here ? ui::Wash(ui.theme.gold, 16) : ui.theme.hover);
        if (here) ui.Box(x, HEAD - 3, 120, 3, ui.theme.gold);
        ui.Title(x + 60, HEAD / 2 + 1, tab.label, LABEL, here ? ui.theme.gold : ui.theme.dim, HF_ALIGN_CENTRE);
        if (ui.Clicked(x, 0, 120, HEAD) && !here) { if (tab.to == View::Choose) OpenChoose(); else Go(tab.to); }
        x += 124;
    }
}

/* This player's own changes: the editor's, or without its API the newest EXPORT. True when they are up to date. */
bool Panel::DrawMine(float y)
{
    ui.Box(EDGE, y, BODY, 50, ui.theme.panelAlt, mine.fresh ? ui.theme.line : ui.theme.error);
    ui.Title(EDGE + 16, y + 25, "YOUR CHANGES", SMALL, ui.theme.faint);
    std::string line = !mine.error.empty() ? "Your last export can't be used: " + mine.error :
        mine.live ? (mine.any ? Count(mine.fields.size(), "change") + " in F8" : "None: nothing is changed in F8") :
        mine.any ? Count(mine.fields.size(), "change") + " in your export \"" + mine.name + "\"" :
        mine.fresh ? "None: nothing is changed in F8" : "Not exported yet";
    float x = EDGE + 136;
    x += ui.Text(x, y + 25, line, LABEL, ui.theme.text) + 16;
    size_t unsent = lobby.Peers().empty() ? 0 : lobby.Unsent(mine.fields);
    if (!mine.fresh) ui.Text(x, y + 25, "Out of date. Press F8 > PRESETS > EXPORT, then come back.", LABEL, ui.theme.error);
    else if (unsent > 0) ui.Text(x, y + 25, Count(unsent, "change") + " not sent yet", LABEL, ui.theme.pending);
    else if (mine.any) ui.Text(x, y + 25, "up to date", LABEL, ui.theme.ok);
    if (!mine.leftOut.empty()) ui.Text(EDGE + 560, y + 25, Count(mine.leftOut.size(), "more change") + " can't be sent or backed up", SMALL, ui.theme.pending);
    bool back = !undo.fields.empty() || !undo.resets.empty();
    if (back && link.CanReset() && view == View::Lobby)
    {
        ui.Text(W - EDGE - 126, y + 25, undo.what, TINY, ui.theme.faint, HF_ALIGN_RIGHT);
        if (ui.Button(W - EDGE - 116, y + 8, 108, "UNDO", working ? Style::Disabled : Style::Normal)) PressUndo();
    }
    return mine.fresh && mine.error.empty();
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

void Panel::DrawSend(bool ready, float y)
{
    bool can = ready && mine.any && !working && status.inLobby && !lobby.Peers().empty() && lobby.Sending() < 0 && lobby.Current().phase == Phase::None;
    if (ui.Button(EDGE, y, 200, "SEND ALL", can ? Style::Primary : Style::Disabled)) { Send(false, false); return; }
    if (ui.Button(EDGE + 212, y, 200, "CHOOSE WHAT TO SEND", ready && mine.any ? Style::Normal : Style::Disabled)) { OpenChoose(); return; }
    ui.Type(note, EDGE + 424, y, 520, "Add a note, if you like", wire::MAX_NOTE);
    if (link.Found() && ui.Button(W - EDGE - 252, y, 252, autoSend ? "AUTO-SEND: ON" : "AUTO-SEND: OFF", autoSend ? Style::Primary : Style::Normal))
    {
        autoSend = !autoSend;
        autoAt = autoSend ? now : 0;
        Log(autoSend ? "AUTO-SEND switched on" : "AUTO-SEND switched off");
    }
    ui.Text(EDGE, y + 49, autoSend ? "Every change you APPLY goes to everyone. Nothing of theirs changes until they merge it." :
        "Everyone gets them to review and merge. Nothing of theirs changes until they do.", SMALL, ui.theme.faint);
    float going = lobby.Sending();
    ui.Box(EDGE, y + 62, BODY, 3, going >= 0 ? ui.theme.header : ui::NONE);
    if (going >= 0) ui.Box(EDGE, y + 62, BODY * going, 3, ui.theme.gold);
    if (ui.Button(EDGE, y + 74, 200, forceArmed ? "ASK EVERYONE NOW?" : "REQUEST FORCE-APPLY", can ? Style::Danger : Style::Disabled))
    {
        if (forceArmed) { forceArmed = false; Send(true, false); return; }
        forceArmed = true;
    }
    if (forceArmed) ui.Text(EDGE + 212, y + 91, "Asks " + Names() + ". Anyone else here has no Editor Sync and is left out.", SMALL, ui.theme.error);
    else ui.Text(EDGE + 212, y + 91, "Your settings replace everyone's, all of them. Only if every player with Editor Sync agrees.", SMALL, ui.theme.faint);
}

/* It says what is lost for good, and has to be pressed again after that. */
bool Panel::AgreeButton(float x, float y)
{
    bool backedUp = mine.fresh || staleOk, told = !mine.leftOut.empty() && gapOk == lobby.Current().offer;
    std::string label = told ? "AGREE AND LOSE " + std::to_string(mine.leftOut.size()) : backedUp ? "AGREE" : "AGREE, NO BACKUP";
    return ui.Button(x, y, 200, label, backedUp && !told ? Style::Primary : Style::Danger);
}

/* The player asked: their settings against this player's, one line of counts. */
void Panel::DrawForceAsked(float y)
{
    const lobby::Force& f = lobby.Current();
    merge::Plan of = merge::Compare(mine.fields, f.offer->fields, {});
    size_t lost = 0;
    for (auto& own : mine.fields) if (!f.offer->fields.count(own.first)) lost++;
    ui.Title(EDGE + 16, y + 24, f.offer->name + " asks to force-apply their settings to everyone", 18, ui.theme.gold);
    ui.Text(EDGE + 16, y + 52, "All your F8 changes would be replaced: " + std::to_string(of.Count(merge::State::Conflict)) + " get their value, " + std::to_string(lost) +
        " go back to default, " + std::to_string(of.Count(merge::State::Add)) + " are new.", LABEL, ui.theme.text);
    std::string gap = Gap();
    if (!gap.empty()) ui.Cell(EDGE + 16, y + 74, BODY - 32, gap, ui.theme.error, SMALL);
    else ui.Text(EDGE + 16, y + 74, mine.live ? "Nothing happens unless everyone agrees. Then it is applied at once. Backups of yours, staged ones too, are kept in PRESETS." :
        "Nothing happens unless everyone agrees. Your last export stays in PRESETS as your backup. Changes F8 can't export are lost.", SMALL, ui.theme.faint);
    if (ui.Button(W - EDGE - 216, y + 96, 200, "SEE WHAT CHANGES")) { ComparePreview(); Go(View::Preview); return; }
    if (f.own == Vote::Yes) { ui.Text(EDGE + 16, y + 113, "You agreed. Waiting for the others.", LABEL, ui.theme.ok); return; }
    if (AgreeButton(EDGE + 16, y + 96)) { Agree(); return; }
    if (ui.Button(EDGE + 228, y + 96, 140, "REFUSE", Style::Danger)) { Log("REFUSE pressed"); lobby.Answer(false); return; }
    if (ui.Button(EDGE + 380, y + 96, 180, "REFUSE AND MUTE", Style::Danger)) { Log("REFUSE AND MUTE pressed"); trusted.erase(f.offer->from); lobby.Mute(f.offer->from, true); }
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

void Panel::DrawPlayers(float& y)
{
    ui.Title(EDGE, y + 14, "IN THIS LOBBY WITH EDITOR SYNC", SMALL, ui.theme.faint);
    y += 30;
    if (lobby.Peers().empty()) { ui.Text(EDGE + 16, y + 16, "Nobody else yet", LABEL, ui.theme.dim); y += 36; }
    uint64_t mute = 0;
    for (auto& p : lobby.Peers())
    {
        bool muted = lobby.Muted(p.first), trust = trusted.count(p.first) != 0;
        if (ui.Over(EDGE, y, BODY - 16, 38)) ui.Box(EDGE, y, BODY - 16, 38, ui.theme.hover);
        ui.Cell(EDGE + 16, y + 19, 320, lobby.NameOf(p.first), muted ? ui.theme.faint : ui.theme.text);
        bool other = !p.second.version.empty() && p.second.version != VERSION;
        std::string about = muted ? "muted" : trust ? "their changes merge by themselves" : other ? "has version " + p.second.version + ", you have " + VERSION : "";
        ui.Cell(EDGE + 350, y + 19, 400, about, ui.theme.faint, SMALL);
        if (link.Found() && !muted && ui.Button(W - EDGE - 336, y + 4, 200, trust ? "AUTO-MERGE: ON" : "AUTO-MERGE: OFF", trust ? Style::Primary : Style::Normal, 30))
        {
            if (trust) trusted.erase(p.first); else trusted.insert(p.first);
            autoTried.clear();
            Log("AUTO-MERGE switched " + std::string(trust ? "off for " : "on for ") + lobby::IdOf(p.first));
        }
        if (ui.Button(W - EDGE - 126, y + 4, 100, muted ? "UNMUTE" : "MUTE", muted ? Style::Normal : Style::Danger, 30)) mute = p.first;
        y += 40;
    }
    if (mute == 0) return;
    Log("MUTE or UNMUTE pressed");
    trusted.erase(mute);
    lobby.Mute(mute, !lobby.Muted(mute));
}

void Panel::DrawOffers(float& y)
{
    ui.Title(EDGE, y + 14, "SENT TO YOU", SMALL, ui.theme.faint);
    y += 30;
    if (lobby.Offers().empty()) { ui.Text(EDGE + 16, y + 16, "Nothing waiting", LABEL, ui.theme.dim); y += 36; }
    lobby::OfferPtr review, dismiss;
    for (auto& [from, sent] : lobby.Offers())
    {
        ui.Box(EDGE, y, BODY - 16, 44, ui.theme.panelAlt, ui.theme.line);
        float x = EDGE + 16;
        x += ui.Text(x, y + 22, sent->name + " sent " + Count(sent->fields.size(), "change") + (sent->part ? ", part of theirs" : ""), LABEL, ui.theme.text) + 16;
        if (!sent->note.empty()) ui.Cell(x, y + 22, W - EDGE - 340 - x, "\"" + sent->note + "\"", ui.theme.dim, SMALL);
        if (ui.Button(W - EDGE - 296, y + 5, 130, "REVIEW", Style::Primary)) review = sent;
        if (ui.Button(W - EDGE - 156, y + 5, 130, "DISMISS")) dismiss = sent;
        y += 50;
    }
    if (dismiss) { Log("DISMISS pressed"); lobby.Dismiss(dismiss); }
    if (review) StartReview(review);
}

void Panel::DrawLobby()
{
    bool ready = DrawMine(HEAD + 14);
    DrawSend(ready, HEAD + 78);
    float y = HEAD + 204;
    if (lobby.Current().phase != Phase::None)
    {
        ui.Box(EDGE, y, BODY, 142, ui.theme.panelAlt, ui.theme.gold);
        if (lobby.Current().mine) DrawForceMine(y);
        else if (lobby.Current().phase == Phase::Voting) DrawForceAsked(y);
        else DrawForceApply(y);
        y += 156;
    }
    if (view != View::Lobby) return; /* a press above opened another page */
    size_t players = lobby.Peers().size(), offers = lobby.Offers().size();
    float h = H - FOOT - y - 8, total = 76 + (players ? (float)players * 40 : 36) + (offers ? (float)offers * 50 : 36);
    ui.Scrolls(scroll, 0, y, W, h, total);
    ui.Clip(0, y, W, h);
    float at = y - scroll.at;
    DrawPlayers(at);
    at += 16;
    DrawOffers(at);
    ui.Unclip();
}

/* What is left to do in the editor, which alone can apply and save its changes. */
void Panel::DrawNext()
{
    bool force = importForce;
    if (force && lobby.Current().phase != Phase::Apply) { Go(View::Lobby); return; }
    ui.Title(EDGE, HEAD + 34, "Last step, in the F8 editor", ui::TITLE, ui.theme.text);
    float y = HEAD + 80;
    int n = 1;
    auto step = [&](const std::string& text) { ui.Title(EDGE + 16, y, std::to_string(n++) + ".", 17, ui.theme.gold); ui.Text(EDGE + 48, y, text, 17, ui.theme.text); y += 40; };
    step("Close this panel (F7) and open the editor (F8)");
    if (force) step("On the BROWSE tab press RESET TO DEFAULTS, so nothing of yours is left over");
    step("Open the PRESETS tab and press REFRESH");
    step("Press IMPORT on \"" + import + "\"");
    step("Press APPLY: it takes effect and is saved");
    step("Come back here (F7) and press the button below");
    ui.Text(EDGE + 16, y + 6, force ? "Your last export is still in PRESETS, if you want your own settings back later." :
        "Until you press APPLY nothing of yours has changed.", SMALL, ui.theme.faint);
    y += 36;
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

void Panel::DrawHistory()
{
    const auto& events = lobby.History();
    ui.Title(EDGE, HEAD + 28, "What happened, the newest first", 18, ui.theme.text);
    float y = HEAD + 52, h = H - FOOT - y - 8;
    if (events.empty()) ui.Text(EDGE + 16, y + 18, "Nothing yet", LABEL, ui.theme.dim);
    ui.Scrolls(scroll, 0, y, W, h, (float)events.size() * ui::ROW);
    ui.Clip(0, y, W, h);
    float at = y - scroll.at;
    for (auto& e : events)
    {
        if (at > y - ui::ROW && at < y + h)
        {
            ui.Text(EDGE + 90, at + ui::ROW / 2, Ago(now > e.at ? now - e.at : 0), SMALL, ui.theme.faint, HF_ALIGN_RIGHT);
            ui.Cell(EDGE + 106, at + ui::ROW / 2, BODY - 130, e.text, ui.theme.text);
        }
        at += ui::ROW;
    }
    ui.Unclip();
}

void Panel::DrawFooter(float dt)
{
    noteAge += dt;
    messageAge += dt;
    if (noteSeen != lobby.NoteCount()) { noteSeen = lobby.NoteCount(); noteAge = 0; }
    const float y = H - FOOT / 2;
    if (!message.empty() && messageAge < 9) ui.Text(EDGE, y, message, LABEL, messageGood ? ui.theme.ok : ui.theme.error);
    else if (status.hostStats) ui.Text(EDGE, y, "The host has \"Everyone plays with my editor changes\" on, so joined players can't import. Turn it off to merge.", LABEL, ui.theme.error);
    else if (!lobby.Note().empty() && noteAge < 12) ui.Text(EDGE, y, lobby.Note(), LABEL, ui.theme.gold);
    else if (!status.inLobby) ui.Text(EDGE, y, "You are playing alone: join or host a lobby to share changes", LABEL, ui.theme.faint);
}

void Panel::Draw(const Status& of, const HfDraw& d, const HfInput& in, float dt)
{
    status = of;
    ui.Begin(d, in, link.Look(), W, H);
    mineAge += dt;
    Refresh();
    if (view == View::Review && !offer) Go(View::Lobby);
    if (view == View::Preview && (lobby.Current().phase != Phase::Voting || lobby.Current().mine)) Go(View::Lobby);
    d.rect(0, 0, d.width, d.height, HF_RGBA(0, 0, 0, 130), ui::NONE, 0);
    DrawFrame();
    DrawTabs();
    switch (view)
    {
    case View::Lobby: DrawLobby(); break;
    case View::Choose: DrawChoose(); break;
    case View::Review: DrawReview(); break;
    case View::Preview: DrawPreview(); break;
    case View::Next: DrawNext(); break;
    case View::History: DrawHistory(); break;
    }
    DrawFooter(dt);
    ui.Text(W - EDGE, HEAD / 2 + 1, "F7 or Esc closes this", TINY, ui.theme.faint, HF_ALIGN_RIGHT);
    ui::Tone tone;
    if (ui.TakeSound(&tone)) link.Sound(tone);
}
} // namespace panel
