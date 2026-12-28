#include "panel.h"
#include <algorithm>

namespace panel
{
using editor_link::Tone;
using lobby::IdOf;
using merge::State;

std::string Count(size_t n, const char* what) { return std::to_string(n) + " " + what + (n == 1 ? "" : "s"); }

void Panel::Say(const Line& line, bool good)
{
    message = line.shown;
    messageGood = good;
    messageAge = 0;
    lobby.Remember(line.shown);
    Log(line.logged);
    link.Sound(good ? Tone::Apply : Tone::Error);
}

void Panel::Go(View to)
{
    view = to;
    scroll = ui::Scroll();
    search = ui::Entry();
    show = Show::All;
    arranged = forceArmed = staleOk = false;
    cursor = -1;
}

/* ---- this player's changes ---- */

void Panel::ReadExport() { mine = files::ReadMine(); mineAge = 0; numbered = false; arranged = arranged && view != View::Send; }

/* This player's changes as the editor just gave them. */
void Panel::SetMine(const std::string& text)
{
    preset::Preset p;
    files::Mine read;
    read.live = read.fresh = true;
    if (preset::Read(text, &p, &read.error)) read.fields = std::move(p.fields);
    read.leftOut = std::move(p.leftOut);
    read.any = !read.fields.empty();
    std::vector<std::string> before = mine.leftOut;
    mine = std::move(read);
    LogLeftOut(before);
    mineAge = 0;
    if (view == View::Send) arranged = false;
}

void Panel::LogLeftOut(const std::vector<std::string>& before) const
{
    if (before == mine.leftOut) return;
    std::string line = std::to_string(mine.leftOut.size()) + " changes cannot be sent or backed up";
    for (auto& label : mine.leftOut) line += (&label == &mine.leftOut[0] ? ": " : ", ") + label;
    Log(preset::Clean(line, 900));
}

void Panel::Read(std::function<void(bool, const std::string&)> then)
{
    uint32_t number = 0;
    bool any = link.Changes(&number); /* before the read, so a change during it is read again */
    link.Ask(editor_link::CHANGES, "", [this, then, number, any](bool ok, const std::string& text) {
        if (ok) { SetMine(text); mineNumber = number; numbered = any; }
        then(ok, text);
    });
}

/* The plan against this player's changes as they are now; decisions stay where the field did not change. */
void Panel::Compare()
{
    merge::Plan next = merge::Compare(mine.fields, offer->fields, lobby.Base(offer->from), offer->part);
    merge::KeepChoices(plan, &next);
    plan = std::move(next);
    if (view == View::Review) arranged = false;
}

void Panel::Changed(const preset::Fields& before)
{
    if (preset::Pack(before) == preset::Pack(mine.fields)) return;
    if (view == View::Review && offer) Compare();
    if (view == View::Preview) ComparePreview();
}

/* Where the editor numbers its changes they are read only once they are others, else every 2 seconds. */
void Panel::Refresh()
{
    if (reading || working) return;
    uint32_t number = 0;
    if (mine.live && numbered && link.Changes(&number))
    {
        if (number == mineNumber) { mineAge = 0; return; }
    }
    else if (mineAge <= 2) return;
    preset::Fields before = mine.fields;
    if (!link.Found()) { ReadExport(); Changed(before); return; }
    reading = true;
    Read([this, before](bool ok, const std::string&) {
        reading = false;
        if (!ok) ReadExport();
        Changed(before);
    });
}

/* With the editor's API: what a press does, on the changes as they are now and not as last read. */
void Panel::WithChanges(std::function<void()> then)
{
    working = true;
    Read([this, then](bool ok, const std::string& why) {
        working = false;
        if (ok) then(); else Say(why);
    });
}

/* ---- applying ---- */

/* The fields the editor did not take, read back from it, with both values. One set to its default is no change any more,
 * so a field that is gone counts as taken. */
std::vector<std::string> Panel::NotTaken(const preset::Fields& wanted, const std::vector<std::string>& resets) const
{
    std::vector<std::string> out;
    for (auto& w : wanted)
    {
        auto is = mine.fields.find(w.first);
        if (is != mine.fields.end() && !preset::SameValue(is->second.value, w.second.value))
            out.push_back(w.first + " (is " + preset::Shown(is->second.value) + ", not " + preset::Shown(w.second.value) + ")");
    }
    for (auto& key : resets)
        if (auto is = mine.fields.find(key); is != mine.fields.end() && !wanted.count(key)) out.push_back(key + " (is " + preset::Shown(is->second.value) + ", not default)");
    return out;
}

/* As many to a line as fit: HellForge cuts a log line at 1024 bytes. */
void Panel::LogNotTaken(const std::vector<std::string>& fields) const
{
    std::string line;
    for (auto& f : fields)
    {
        if (!line.empty() && line.size() + f.size() > 900) { Log("did not take: " + line); line.clear(); }
        line += (line.empty() ? "" : ", ") + f;
    }
    if (!line.empty()) Log("did not take: " + line);
}

/* What puts back the fields an apply is about to touch, and only those: a later change to another one stays. */
Panel::Undo Panel::UndoOf(const std::string& what, bool instead, const preset::Fields& fields, const std::vector<std::string>& resets) const
{
    Undo out;
    out.what = what;
    std::set<std::string> touched(resets.begin(), resets.end());
    for (auto& f : fields) touched.insert(f.first);
    if (instead) for (auto& f : mine.fields) touched.insert(f.first);
    for (auto& key : touched)
    {
        auto was = mine.fields.find(key);
        auto becomes = fields.find(key);
        if (was == mine.fields.end()) { if (becomes != fields.end()) out.resets.push_back(key); }
        else if (becomes == fields.end() || !preset::SameValue(was->second.value, becomes->second.value)) out.fields[key] = was->second;
    }
    return out;
}

/* A preset through the editor: applied, saved, and read back to see that it took. mine is as the editor just gave it. */
void Panel::Apply(editor_link::What what, const char* backup, const preset::Fields& fields, const std::vector<std::string>& resets, const Line& done, std::function<void(bool)> then)
{
    working = true;
    Undo back = UndoOf(done.shown, what == editor_link::APPLY_INSTEAD, fields, resets);
    link.Ask(what, preset::Write("Editor Sync", fields, resets, backup), [this, fields, resets, done, then, back](bool ok, const std::string& text) {
        working = false;
        if (!ok) { Say(text); then(false); return; }
        undo = back;
        then(true);
        WithChanges([this, fields, resets, done] {
            std::vector<std::string> left = NotTaken(fields, resets);
            LogNotTaken(left);
            Say(left.empty() ? done : done + ", but " + Count(left.size(), "field") + " did not take: see F8 > PRESETS and the editor's log", left.empty());
            Flash(message);
        });
    });
}

void Panel::PressUndo()
{
    Log("UNDO pressed");
    WithChanges([this] {
        Undo back = undo;
        Apply(editor_link::APPLY_OVER, "Before UNDO", back.fields, back.resets, "Undone: your settings are as they were before", [](bool) {});
    });
}

/* ---- force-apply ---- */

/* Without the editor's API, or when it refused: the agreed settings as a preset, and the steps. */
void Panel::ForceByHand()
{
    const lobby::OfferPtr& agreed = lobby.Current().offer;
    std::string error, written = files::WriteForImport("ALL from " + agreed->name, agreed->fields, &error);
    if (written.empty()) { Say(error); return; }
    Log("force-apply " + std::to_string(agreed->id) + " from " + IdOf(agreed->from) + " is left to the player: its preset is written for IMPORT");
    import = written;
    importForce = true;
    Go(View::Next);
}

void Panel::ForceLinked()
{
    lobby::OfferPtr agreed = lobby.Current().offer;
    working = true;
    Read([this, agreed](bool ok, const std::string& why) {
        working = false;
        if (lobby.Current().offer != agreed) return;
        if (!ok) { Say(why); ForceByHand(); return; }
        Apply(editor_link::APPLY_INSTEAD, "Before using another player's", agreed->fields, {}, Line(agreed->name, IdOf(agreed->from)) + "'s settings are applied and saved", [this, agreed](bool applied) {
            if (lobby.Current().offer != agreed) return;
            if (applied) lobby.ForceApplied(); else ForceByHand();
        });
    });
}

/* What a yes loses for good, "" nothing: a replace resets these, and neither a backup nor UNDO has them. */
std::string Panel::Gap() const
{
    if (mine.leftOut.empty()) return "";
    std::string out = Count(mine.leftOut.size(), "change") + " of yours can't be backed up and would be gone for good: ";
    for (size_t i = 0; i < mine.leftOut.size() && i < 3; i++) out += (i ? ", " : "") + mine.leftOut[i];
    return out + (mine.leftOut.size() > 3 ? " and " + std::to_string(mine.leftOut.size() - 3) + " more" : "");
}

void Panel::Agree()
{
    const lobby::OfferPtr& asked = lobby.Current().offer;
    if (!mine.leftOut.empty() && gapOk != asked)
    {
        Log("AGREE pressed: told first what no backup holds");
        gapOk = asked;
        Say("Not agreed yet: some of your changes would be gone for good. Press the button again to go on.");
        return;
    }
    bool backedUp = mine.fresh || staleOk;
    Log(backedUp ? "AGREE pressed" : "AGREE, NO BACKUP pressed");
    if (backedUp) { lobby.Answer(true); return; }
    staleOk = true;
    Say("Your export is out of date. EXPORT in F8 first, or press AGREE to go on without a backup.");
}

/* ---- sending ---- */

bool Panel::Ticked(const std::string& key, const preset::Field& field) const
{
    auto own = ticks.find(key);
    return own != ticks.end() ? own->second : !lobby.Sent(key, field.value);
}

void Panel::Send(bool force, bool chosen)
{
    Log(force ? "REQUEST FORCE-APPLY pressed twice" : chosen ? "SEND CHOSEN pressed" : "SEND pressed");
    std::set<std::string> picked; /* as shown now: what is changed during the read was not seen */
    for (auto& f : mine.fields) if (Ticked(f.first, f.second)) picked.insert(f.first);
    auto send = [this, force, chosen, picked] {
        preset::Fields fields;
        for (auto& f : mine.fields) if (!chosen || picked.count(f.first)) fields.insert(f);
        std::string why = force ? lobby.AskForce(fields) : lobby.SendChanges(fields, fields.size() != mine.fields.size());
        if (!why.empty()) { Say(why); return; }
        if (!force) ticks.clear();
        Go(View::Lobby);
    };
    if (mine.live) WithChanges(send); else send();
}

/* ---- merging ---- */

void Panel::StartReview(const lobby::OfferPtr& which)
{
    Go(View::Review);
    if (offer != which) plan = merge::Plan(); /* the same one again keeps what was decided */
    offer = which;
    show = Show::Conflicts;
    Compare();
    mineAge = 1e9f; /* read again at once, which compares again */
    numbered = false;
}

/* The merge is in: its fields are the base with its sender from now on. */
void Panel::FinishMerge()
{
    if (offer) lobby.Merged(offer, plan.NotTaken());
    offer.reset();
    Go(View::Lobby);
}

/* What was compared is still so: mine as it was then, and every conflict decided. */
bool Panel::StillStands(const std::string& before)
{
    if (view != View::Review || !offer) return false;
    if (preset::Pack(mine.fields) == before && plan.Unresolved() == 0) return true;
    Compare();
    Say("Your own changes moved on: look again, then merge");
    return false;
}

void Panel::LogMerge(const lobby::Offer& from, const merge::Plan& of) const
{
    auto count = [&of](State state, const char* what) { return std::to_string(of.Count(state)) + what; };
    Log("merging send " + std::to_string(from.id) + " from " + IdOf(from.from) + ": " + count(State::Add, " new, ") + count(State::Update, " updated, ") +
        count(State::Conflict, " in conflict, ") + count(State::Kept, " kept, ") + count(State::Removed, " reset by them, ") + std::to_string(of.same) +
        " the same; " + std::to_string(of.Taken().size()) + " taken, " + std::to_string(of.Resets().size()) + " put back to default");
}

void Panel::MergeLinked()
{
    std::string before = preset::Pack(mine.fields);
    WithChanges([this, before] {
        if (!StillStands(before)) return;
        LogMerge(*offer, plan);
        preset::Fields taken = plan.Taken();
        std::vector<std::string> resets = plan.Resets();
        if (taken.empty() && resets.empty()) { FinishMerge(); Say("Merged: you kept your own values", true); return; }
        Apply(editor_link::APPLY_OVER, "Before a merge", taken, resets, Line(offer->name, IdOf(offer->from)) + "'s changes are merged and saved", [this](bool ok) { if (ok) FinishMerge(); });
    });
}

void Panel::MergeByHand()
{
    std::string before = preset::Pack(mine.fields);
    ReadExport();
    if (!StillStands(before)) return;
    if (!mine.fresh && !staleOk) { Log("not merged: the export is out of date"); return; }
    LogMerge(*offer, plan);
    preset::Fields taken = plan.Taken();
    if (taken.empty()) { FinishMerge(); Say("Nothing to import: you kept your own values", true); return; }
    std::string error, written = files::WriteForImport("from " + offer->name, taken, &error);
    if (written.empty()) { Say(error); return; }
    Log("the merge is left to the player: its preset is written for IMPORT");
    import = written;
    importForce = false;
    Go(View::Next);
}

void Panel::PressMerge()
{
    Log("MERGE pressed");
    if (mine.live) MergeLinked(); else MergeByHand();
}

/* ---- by themselves, for players who switched it on ---- */

/* A synced player's changes where this player has none of their own; what conflicts waits for a review. */
void Panel::AutoMerge()
{
    if (working || reading || view == View::Review || status.hostStats || !link.Found()) return;
    lobby::OfferPtr next;
    for (auto& o : lobby.Offers()) if (synced.count(o.first) && !autoTried.count(o.second)) next = o.second;
    if (!next) return;
    autoTried.insert(next);
    WithChanges([this, next] {
        auto still = lobby.Offers().find(next->from);
        if (still == lobby.Offers().end() || still->second != next || !synced.count(next->from) || view == View::Review) { autoTried.erase(next); return; }
        merge::Plan of = merge::Compare(mine.fields, next->fields, lobby.Base(next->from), next->part);
        int open = of.Unresolved();
        Log("SYNC is on");
        LogMerge(*next, of);
        preset::Fields taken = of.Taken();
        if (taken.empty()) { if (open == 0) lobby.Merged(next, of.NotTaken()); return; }
        Line done = Line(next->name, IdOf(next->from)) + "'s changes are merged and saved";
        if (open > 0) done = done + ", " + Count((size_t)open, "conflict") + " left for you";
        Apply(editor_link::APPLY_OFTEN, "Before SYNC", taken, {}, done, [this, next, open, kept = of.NotTaken()](bool ok) { if (ok && open == 0) lobby.Merged(next, kept); });
    });
}

/* A synced player who does not have this player's changes as last read, 0 none. */
uint64_t Panel::Behind() const
{
    if (mine.live && mine.any)
        for (uint64_t id : synced) if (lobby.Peers().count(id) && lobby.UnsentTo(id, mine.fields) > 0) return id;
    return 0;
}

void Panel::SendIfChanged()
{
    uint64_t to = Behind();
    if (to == 0) return;
    std::string why = lobby.SendChanges(mine.fields, false, to);
    if (why != autoWhy || why.empty()) Log(why.empty() ? "SYNC sends the changes to " + IdOf(to) : "SYNC waits: " + why);
    autoWhy = why;
    autoAt = now + (why.empty() ? 200 : 5000); /* the next player, or the same again */
}

/* A moment after the last APPLY, so a row of them goes out as one. */
void Panel::AutoSend()
{
    if (synced.empty() || working || reading || status.hostStats || !link.Found()) return;
    uint32_t number = 0;
    if (!link.Changes(&number)) { if (autoAt == 0) autoAt = now + 5000; }
    else if (number != autoNumber) { autoNumber = number; autoAt = now + 2000; }
    if (autoAt == 0 && now >= autoLook) /* a player who came back lacks them too */
    {
        autoLook = now + 1000;
        if (Behind() != 0) autoAt = now + 1000;
    }
    if (autoAt == 0 || now < autoAt || lobby.Sending() >= 0 || lobby.Current().phase != lobby::Phase::None) return;
    autoAt = 0;
    WithChanges([this] { SendIfChanged(); });
}

/* ---- from the outside ---- */

bool Panel::TakeClose()
{
    bool asked = closeAsked;
    closeAsked = false;
    return asked;
}

bool Panel::TakeOpen()
{
    bool asked = openAsked;
    openAsked = false;
    return asked;
}

void Panel::Opened(bool isOpen)
{
    open = isOpen;
    search.focus = scroll.held = false;
    if (!isOpen) { forceArmed = false; return; }
    mineAge = 1e9f; /* read again on the first frame */
    numbered = false;
    message.clear();
}

void Panel::Tick(const Status& of, uint64_t at)
{
    now = at;
    status = of;
    if (!status.inLobby) { synced.clear(); autoTried.clear(); }
    link.Poll(now);
    AskInEditor();
    const lobby::Force& f = lobby.Current();
    if (f.phase == lobby::Phase::Apply && !f.mine && f.offer != forceSeen && !working)
    {
        forceSeen = f.offer;
        if (link.Found()) ForceLinked(); else ForceByHand();
        return;
    }
    if (f.phase != lobby::Phase::None) return;
    AutoMerge();
    AutoSend();
}
} // namespace panel
