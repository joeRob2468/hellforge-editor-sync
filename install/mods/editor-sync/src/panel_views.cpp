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

/* Without the editor's API the last EXPORT stands for this player's changes, so it has to be a new one. */
void Panel::DrawExport(float y)
{
    std::string line = !mine.error.empty() ? "Your last export can't be used: " + mine.error : !mine.fresh ? "Your export is out of date. Press F8 > PRESETS > EXPORT, then come back." : "";
    if (!line.empty()) ui.Text(EDGE, y, line, LABEL, ui.theme.error);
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

/* What this player can do for the others, in one row; the line under it says what the button under the mouse does. */
void Panel::DrawActions(float y)
{
    const float send = 260, choose = 220, all = 260, second = EDGE + send + 12, third = second + choose + 12, h = 40;
    float going = lobby.Sending();
    bool can = CanSend(), news = lobby.Peers().empty() || lobby.Unsent(mine.fields) > 0;
    std::string label = going >= 0 ? "SENDING..." : !mine.any ? "NOTHING CHANGED IN F8" : !news ? "ALL SENT" : mine.fields.size() == 1 ? "SEND 1 CHANGE" : "SEND ALL " + Count(mine.fields.size(), "CHANGE");
    if (label.back() == 's') label.back() = 'S';
    if (ui.Button(EDGE, y, send, label, can && news ? Style::Primary : Style::Disabled, h)) { Send(false, false); return; }
    if (going >= 0) ui.Box(EDGE, y + h - 3, send * going, 3, ui.theme.gold);
    if (ui.Button(second, y, choose, "CHOOSE WHAT TO SEND", Ready() && mine.any ? Style::Normal : Style::Disabled, h)) { OpenChoose(); return; }
    forceArmed = forceArmed && can;
    if (ui.Button(third, y, all, forceArmed ? "ASK THEM NOW" : "MAKE EVERYONE USE MINE", can ? Style::Danger : Style::Disabled, h))
    {
        if (forceArmed) { forceArmed = false; Send(true, false); return; }
        forceArmed = true;
    }
    if (forceArmed && ui.Link(third + all + 18, y + h / 2, "CANCEL")) forceArmed = false;

    const float hint = y + h + 18;
    if (forceArmed) ui.Text(EDGE, hint, "All F8 changes of " + Names() + " are replaced with yours, but only if all of them agree.", SMALL, ui.theme.error);
    else if (ui.Over(EDGE, y, send + 12 + choose, h)) ui.Text(EDGE, hint, "They look at your changes and take what they want. Nothing of theirs changes until then.", SMALL, ui.theme.faint);
    else if (ui.Over(third, y, all, h)) ui.Text(EDGE, hint, "Replaces everyone's F8 settings with yours. You are asked once more, and then all of them have to agree.", SMALL, ui.theme.faint);

    if ((undo.fields.empty() && undo.resets.empty()) || !link.CanReset() || forceArmed) return;
    if (ui.Button(W - EDGE - 110, y, 110, "UNDO", working ? Style::Disabled : Style::Normal, h)) { PressUndo(); return; }
    if (ui.Over(W - EDGE - 110, y, 110, h)) ui.Text(W - EDGE, hint, "Undoes: " + undo.what, SMALL, ui.theme.faint, HF_ALIGN_RIGHT);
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
    else ui.Text(EDGE + 16, y + 74, mine.live ? "Nothing happens unless everyone agrees. Then it is applied at once. Backups of yours, staged ones too, are kept in PRESETS." :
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
    const float sync = W - EDGE - 146;
    bool muted = lobby.Muted(id), on = synced.count(id) != 0, over = ui.Over(EDGE, y, BODY - 16, 40);
    if (over) ui.Box(EDGE, y, BODY - 16, 40, ui.theme.hover);
    ui.Cell(EDGE + 12, y + 20, 400, lobby.NameOf(id), muted ? ui.theme.faint : ui.theme.text);
    std::string about = !peer.version.empty() && peer.version != VERSION ? "has version " + peer.version + ", you have " + VERSION : "";
    if (muted) about = "muted";
    else if (link.Found() && ui.Over(sync, y + 4, 120, 32)) about = "They get your changes and you get theirs. Conflicts wait for you.";
    ui.Text(sync - 100, y + 20, about, SMALL, ui.theme.faint, HF_ALIGN_RIGHT);
    if ((over || muted) && ui.Link(sync - 18, y + 20, muted ? "UNMUTE" : "MUTE", HF_ALIGN_RIGHT))
    {
        Log(muted ? "UNMUTE pressed" : "MUTE pressed");
        synced.erase(id);
        lobby.Mute(id, !muted);
        return;
    }
    if (!link.Found() || muted || !ui.Button(sync, y + 4, 120, on ? "SYNC: ON" : "SYNC: OFF", on ? Style::Primary : Style::Normal, 32)) return;
    if (on) synced.erase(id); else synced.insert(id);
    autoTried.clear();
    autoAt = now;
    Log("SYNC switched " + std::string(on ? "off for " : "on for ") + lobby::IdOf(id));
}

void Panel::DrawPlayers(float y)
{
    ui.Title(EDGE, y + 14, "PLAYERS WITH EDITOR SYNC", SMALL, ui.theme.faint);
    y += 30;
    if (lobby.Peers().empty()) ui.Text(EDGE + 12, y + 16, "Nobody else yet", LABEL, ui.theme.dim);
    for (auto& p : lobby.Peers()) { DrawPlayer(p.first, p.second, y); y += 42; }
}

void Panel::DrawOffers(float& y)
{
    lobby::OfferPtr review, dismiss;
    for (auto& [from, sent] : lobby.Offers())
    {
        ui.Box(EDGE, y, BODY - 16, 46, ui.theme.panelAlt, ui.theme.line);
        ui.Cell(EDGE + 14, y + 23, 800, sent->name + " sent " + Count(sent->fields.size(), "change") + (sent->part ? ", part of theirs" : ""), ui.theme.text);
        if (ui.Link(W - EDGE - 168, y + 23, "DISMISS", HF_ALIGN_RIGHT)) dismiss = sent;
        if (ui.Button(W - EDGE - 152, y + 6, 130, "REVIEW", Style::Primary)) review = sent;
        y += 52;
    }
    if (dismiss) { Log("DISMISS pressed"); lobby.Dismiss(dismiss); }
    if (review) StartReview(review);
}

void Panel::DrawLobby()
{
    float y = HEAD + 20;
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
    const float top = y, h = H - FOOT - 8 - top;
    const bool late = !Ready();
    size_t players = lobby.Peers().size(), offers = lobby.Offers().size();
    ui.Scrolls(scroll, 0, top, W, h, (float)offers * 52 + (offers ? 14 : 0) + (late ? 30 : 0) + 78 + 30 + (float)std::max<size_t>(players, 1) * 42);
    ui.Clip(0, top, W, h);
    y -= scroll.at;
    if (offers) { DrawOffers(y); y += 14; }
    if (late && view == View::Lobby) { DrawExport(y + 10); y += 30; }
    if (view == View::Lobby) DrawActions(y);
    if (view == View::Lobby) DrawPlayers(y + 78);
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
    const float foot = H - FOOT - 50;
    const auto& events = lobby.History();
    ui.Title(EDGE, HEAD + 28, "What happened, the newest first", 18, ui.theme.text);
    float y = HEAD + 52, h = foot - y - 8;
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
    if (ui.Button(EDGE, foot, 108, "BACK")) Go(View::Lobby);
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
    if (view == View::Lobby && ui.Link(W - EDGE, H - FOOT / 2, "HISTORY", HF_ALIGN_RIGHT)) Go(View::History);
    ui.Text(W - EDGE, HEAD / 2 + 1, "F7 or Esc closes this", TINY, ui.theme.faint, HF_ALIGN_RIGHT);
    ui::Tone tone;
    if (ui.TakeSound(&tone)) link.Sound(tone);
}
} // namespace panel
