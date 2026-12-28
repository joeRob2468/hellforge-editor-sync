#include "panel.h"
#include <algorithm>

namespace panel
{
using merge::Choice;
using merge::State;
using ui::LABEL;
using ui::ROW;
using ui::SMALL;
using ui::Style;
using ui::TINY;

/* The lists' columns. */
constexpr float C_MARK = EDGE + 12, C_LABEL = EDGE + 130, C_MINE = 590, C_THEIRS = 790, C_PICK = W - 230, PICK = 94, VALUE_W = 190;

static std::string Lower(std::string s)
{
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    return s;
}

/* What was typed, in the label as it reads: "ar-23 damage" finds "AR-23 Liberator · Damage", every word on its own. */
bool Panel::Matches(const std::string& label) const
{
    std::string in = Lower(label), words = Lower(search.text);
    for (size_t at = 0; at < words.size();)
    {
        size_t end = std::min(words.find(' ', at), words.size());
        if (in.find(words.substr(at, end - at)) == std::string::npos) return false;
        at = end + 1;
    }
    return true;
}

/* The rows under their items: items with something to decide first, then by name. */
void Panel::Arrange(const std::vector<Named>& rows)
{
    struct Group { bool first = false; std::vector<int> all, seen; };
    std::map<std::string, Group> groups;
    for (size_t i = 0; i < rows.size(); i++)
    {
        Group& g = groups[merge::GroupOf(rows[i].label)];
        g.first |= rows[i].first;
        g.all.push_back((int)i);
        if (rows[i].shown && Matches(rows[i].label)) g.seen.push_back((int)i);
    }
    items.clear();
    for (bool first : {true, false})
        for (auto& [name, g] : groups)
        {
            if (g.first != first || g.seen.empty()) continue;
            items.push_back({-1, name, g.all});
            for (int row : g.seen) items.push_back({row, name, {}});
        }
    arranged = true;
}

bool Panel::ShowPick(float& x, float y, Show which, const std::string& label)
{
    float w = ui.Width(label, TINY, HF_FACE_TITLE) + 28;
    bool pressed = ui.Pick(x, y + 4, w, label, show == which, 26);
    x += w + 8;
    if (!pressed) return false;
    show = which;
    scroll = ui::Scroll();
    arranged = false;
    return true;
}

void Panel::DrawSearch(float y)
{
    std::string before = search.text;
    ui.Type(search, W - EDGE - 320, y, 320, "Search", 40);
    if (search.text == before) return;
    scroll = ui::Scroll();
    arranged = false;
}

void Panel::DrawItems(float y, float h, const std::function<void(const Item&, float)>& heading, const std::function<void(int, float)>& row)
{
    ui.Scrolls(scroll, 0, y, W, h, (float)items.size() * ROW);
    ui.Clip(0, y, W, h);
    for (size_t i = (size_t)(scroll.at / ROW); i < items.size(); i++)
    {
        float at = y + (float)i * ROW - scroll.at;
        if (at >= y + h) break;
        const Item& item = items[i];
        if (item.row < 0) { ui.Box(EDGE, at, W - 2 * EDGE, ROW, ui.theme.panelAlt); ui.Title(EDGE + 12, at + ROW / 2, item.group, LABEL, ui.theme.text); heading(item, at); continue; }
        if (ui.Over(EDGE, at, W - 2 * EDGE, ROW)) ui.Box(EDGE, at, W - 2 * EDGE, ROW, ui.theme.hover);
        row(item.row, at);
    }
    ui.Unclip();
}

/* ---- the merge, and what a force-apply would do ---- */

void Panel::ArrangePlan(const merge::Plan& of)
{
    std::vector<Named> rows;
    for (auto& r : of.rows)
    {
        bool shows = show == Show::All || (show == Show::Conflicts && r.state == State::Conflict) || (show == Show::Theirs && r.choice == Choice::Theirs) ||
            (show == Show::Mine && r.choice == Choice::Mine);
        rows.push_back({r.label, view == View::Review && r.state == State::Conflict, shows});
    }
    Arrange(rows);
}

static const char* WordOf(State state)
{
    switch (state)
    {
    case State::Conflict: return "CONFLICT";
    case State::Add: return "NEW";
    case State::Update: return "THEY CHANGED";
    case State::Kept: return "YOU CHANGED";
    default: return "THEY RESET";
    }
}

void Panel::DrawPlanRow(merge::Row& r, float y, bool choose)
{
    float cy = y + ROW / 2;
    uint32_t colour = r.state == State::Conflict ? ui.theme.error : r.state == State::Add || r.state == State::Update ? ui.theme.ok : ui.theme.faint;
    const char* word = choose ? WordOf(r.state) : r.theirs.empty() ? "TO DEFAULT" : r.mine.empty() ? "NEW" : "REPLACED";
    ui.Title(C_MARK, cy, word, TINY, choose ? colour : r.theirs.empty() ? ui.theme.pending : ui.theme.dim);
    ui.Cell(C_LABEL, cy, C_MINE - C_LABEL - 12, merge::RestOf(r.label), ui.theme.text);
    ui.Cell(C_MINE, cy, VALUE_W, r.mine.empty() ? "default" : preset::Shown(r.mine), r.choice == Choice::Mine ? ui.theme.text : ui.theme.faint);
    ui.Cell(C_THEIRS, cy, VALUE_W, r.theirs.empty() ? "default" : preset::Shown(r.theirs), r.choice == Choice::Theirs ? ui.theme.text : ui.theme.faint);
    if (!choose) return;
    if (r.state == State::Removed && !link.CanReset()) { ui.Text(C_PICK, cy, "reset it in F8 to match", SMALL, ui.theme.faint); return; }
    if (ui.Pick(C_PICK, y + 4, PICK, "MINE", r.choice == Choice::Mine)) r.choice = Choice::Mine;
    if (ui.Pick(C_PICK + PICK + 6, y + 4, PICK, "THEIRS", r.choice == Choice::Theirs)) r.choice = Choice::Theirs;
}

/* MINE and THEIRS for a whole item, its rows that the filter hides too, or a hidden conflict would stay open unseen. */
void Panel::DrawPlanHeading(const Item& item, float y, bool choose)
{
    ui.Text(C_PICK - 14, y + ROW / 2, Count(item.all.size(), "field"), TINY, ui.theme.faint, HF_ALIGN_RIGHT);
    if (!choose) return;
    auto all = [&](Choice c) { return std::all_of(item.all.begin(), item.all.end(), [&](int i) { return plan.rows[(size_t)i].choice == c; }); };
    Choice to = Choice::None;
    if (ui.Pick(C_PICK, y + 4, PICK, "MINE", all(Choice::Mine))) to = Choice::Mine;
    if (ui.Pick(C_PICK + PICK + 6, y + 4, PICK, "THEIRS", all(Choice::Theirs))) to = Choice::Theirs;
    if (to == Choice::None) return;
    for (int i : item.all)
        if (merge::Row& r = plan.rows[(size_t)i]; r.state != State::Removed || to == Choice::Mine || link.CanReset()) r.choice = to;
}

void Panel::DrawConflictButtons(bool any, float y)
{
    Choice all = Choice::None;
    if (ui.Button(EDGE + 120, y, 210, "CONFLICTS: ALL MINE", any ? Style::Normal : Style::Disabled)) all = Choice::Mine;
    if (ui.Button(EDGE + 340, y, 210, "CONFLICTS: ALL THEIRS", any ? Style::Normal : Style::Disabled)) all = Choice::Theirs;
    if (all == Choice::None) return;
    for (auto& r : plan.rows) if (r.state == State::Conflict) r.choice = all;
}

/* MERGE, once every conflict is decided and this player's own changes are known. */
void Panel::DrawMergeButton(bool ready, float y)
{
    const float w = 240, x = W - EDGE - w;
    int left = plan.Unresolved();
    if (left > 0) ui.Text(x - 16, y + ui::BUTTON / 2, "Decide " + Count((size_t)left, "conflict") + " first", LABEL, ui.theme.error, HF_ALIGN_RIGHT);
    if (left > 0 || working) { ui.Button(x, y, w, working ? "MERGING..." : "MERGE", Style::Disabled); return; }
    if (ready || staleOk) { if (ui.Button(x, y, w, "MERGE", Style::Primary)) PressMerge(); return; }
    if (!ui.Button(x, y, w, "MERGE WITHOUT EXPORT", Style::Danger)) return;
    staleOk = true;
    Say("Changes you made since your last export are not shown here and could be overwritten. EXPORT first, or press MERGE.");
}

void Panel::DrawReview()
{
    bool ready = DrawMine(HEAD + 14);
    int conflicts = plan.Count(State::Conflict);
    float x = EDGE + ui.Title(EDGE, HEAD + 88, offer->name + "'s changes", 18, ui.theme.text) + 16;
    x += ui.Text(x, HEAD + 88, std::to_string(plan.Count(State::Add) + plan.Count(State::Update)) + " merge by themselves, " + Count((size_t)conflicts, "conflict") + ", " +
        std::to_string(plan.same) + " already the same. Your other changes stay as they are.", SMALL, ui.theme.faint) + 16;
    if (!offer->note.empty()) ui.Cell(x, HEAD + 88, W - EDGE - x, "\"" + offer->note + "\"", ui.theme.dim, SMALL);

    float at = EDGE;
    ShowPick(at, HEAD + 106, Show::All, "ALL " + std::to_string(plan.rows.size()));
    ShowPick(at, HEAD + 106, Show::Conflicts, "CONFLICTS " + std::to_string(conflicts));
    ShowPick(at, HEAD + 106, Show::Theirs, "TAKING THEIRS");
    ShowPick(at, HEAD + 106, Show::Mine, "KEEPING MINE");
    DrawSearch(HEAD + 106);
    if (!arranged) ArrangePlan(plan);

    const float top = HEAD + 150, foot = H - FOOT - 50;
    ui.Box(0, top, W, 22, ui.theme.header);
    ui.Title(C_LABEL, top + 11, "SETTING", TINY, ui.theme.faint);
    ui.Title(C_MINE, top + 11, "YOURS", TINY, ui.theme.faint);
    ui.Title(C_THEIRS, top + 11, "THEIRS", TINY, ui.theme.faint);
    DrawItems(top + 24, foot - top - 32, [this](const Item& item, float y) { DrawPlanHeading(item, y, true); },
        [this](int row, float y) { DrawPlanRow(plan.rows[(size_t)row], y, true); });
    if (items.empty()) ui.Text(W / 2, top + 120, plan.rows.empty() ? "You already have all of these changes" : "Nothing here fits the search", LABEL, ui.theme.dim, HF_ALIGN_CENTRE);

    if (ui.Button(EDGE, foot, 108, "BACK")) { Go(View::Lobby); return; }
    DrawConflictButtons(conflicts > 0, foot);
    DrawMergeButton(ready, foot);
}

/* All of theirs in place of all of mine. */
void Panel::ComparePreview()
{
    const lobby::OfferPtr& asked = lobby.Current().offer;
    preview = merge::Plan();
    if (!asked) return;
    preview = merge::Compare(mine.fields, asked->fields, {});
    for (auto& own : mine.fields)
        if (!asked->fields.count(own.first)) preview.rows.push_back({own.first, own.second.label.empty() ? own.first : own.second.label, own.second.value, "", State::Removed, Choice::Theirs});
    for (auto& r : preview.rows) r.choice = Choice::Theirs;
    arranged = false;
}

void Panel::DrawPreview()
{
    const lobby::Force& f = lobby.Current();
    ui.Title(EDGE, HEAD + 30, "What " + f.offer->name + "'s settings would change for you", 18, ui.theme.text);
    std::string gap = Gap();
    if (!gap.empty()) ui.Cell(EDGE, HEAD + 54, W - 2 * EDGE - 340, gap, ui.theme.error, SMALL);
    else ui.Text(EDGE, HEAD + 54, std::to_string(preview.same) + " are the same already. Nothing has changed yet.", SMALL, ui.theme.faint);
    DrawSearch(HEAD + 24);
    if (!arranged) ArrangePlan(preview);
    const float top = HEAD + 76, foot = H - FOOT - 50;
    ui.Box(0, top, W, 22, ui.theme.header);
    ui.Title(C_LABEL, top + 11, "SETTING", TINY, ui.theme.faint);
    ui.Title(C_MINE, top + 11, "YOURS NOW", TINY, ui.theme.faint);
    ui.Title(C_THEIRS, top + 11, "WOULD BE", TINY, ui.theme.faint);
    DrawItems(top + 24, foot - top - 32, [this](const Item& item, float y) { DrawPlanHeading(item, y, false); },
        [this](int row, float y) { DrawPlanRow(preview.rows[(size_t)row], y, false); });
    if (ui.Button(EDGE, foot, 108, "BACK")) { Go(View::Lobby); return; }
    if (f.own == lobby::Vote::Yes) { ui.Text(W - EDGE, foot + 17, "You agreed. Waiting for the others.", LABEL, ui.theme.ok, HF_ALIGN_RIGHT); return; }
    if (ui.Button(W - EDGE - 352, foot, 140, "REFUSE", Style::Danger)) { Log("REFUSE pressed"); lobby.Answer(false); return; }
    if (AgreeButton(W - EDGE - 200, foot)) Agree();
}

/* ---- choosing what to send ---- */

/* Opens with what was not sent yet. */
void Panel::OpenChoose()
{
    Go(View::Choose);
    picked.clear();
    for (auto& f : mine.fields) if (!lobby.Sent(f.first, f.second.value)) picked.insert(f.first);
}

void Panel::DrawChooseRow(const std::string& key, const preset::Field& field, float y)
{
    bool on = picked.count(key) != 0, sent = lobby.Sent(key, field.value);
    float cy = y + ROW / 2;
    if (ui.Check(EDGE + 14, y + 7, on)) { if (on) picked.erase(key); else picked.insert(key); }
    ui.Cell(EDGE + 46, cy, C_MINE - EDGE - 60, field.label.empty() ? key : merge::RestOf(field.label), on ? ui.theme.text : ui.theme.dim);
    ui.Cell(C_MINE, cy, VALUE_W * 2, preset::Shown(field.value), on ? ui.theme.text : ui.theme.faint);
    ui.Text(W - EDGE - 20, cy, sent ? "sent" : "not sent yet", SMALL, sent ? ui.theme.faint : ui.theme.pending, HF_ALIGN_RIGHT);
}

void Panel::DrawChooseHeading(const Item& item, const std::vector<const std::string*>& keys, float y)
{
    size_t on = 0;
    for (int i : item.all) on += picked.count(*keys[(size_t)i]);
    ui.Text(C_MINE, y + ROW / 2, std::to_string(on) + " of " + std::to_string(item.all.size()), SMALL, ui.theme.faint);
    bool all = on == item.all.size();
    if (!ui.Pick(C_PICK + PICK + 6, y + 4, PICK, all ? "NONE" : "ALL", all)) return;
    for (int i : item.all) { if (all) picked.erase(*keys[(size_t)i]); else picked.insert(*keys[(size_t)i]); }
}

void Panel::DrawChoose()
{
    bool ready = DrawMine(HEAD + 14);
    std::vector<const std::string*> keys;
    std::vector<const preset::Field*> fields;
    size_t chosen = 0;
    for (auto& f : mine.fields) { keys.push_back(&f.first); fields.push_back(&f.second); chosen += picked.count(f.first); }

    float at = EDGE;
    ShowPick(at, HEAD + 78, Show::All, "ALL " + std::to_string(keys.size()));
    ShowPick(at, HEAD + 78, Show::Unsent, "NOT SENT YET");
    if (ui.Pick(at + 20, HEAD + 82, 110, "CHOOSE ALL", false, 26)) for (auto* key : keys) picked.insert(*key);
    if (ui.Pick(at + 138, HEAD + 82, 110, "CHOOSE NONE", false, 26)) picked.clear();
    DrawSearch(HEAD + 78);
    if (!arranged)
    {
        std::vector<Named> rows;
        for (size_t i = 0; i < keys.size(); i++) rows.push_back({fields[i]->label.empty() ? *keys[i] : fields[i]->label, false, show != Show::Unsent || !lobby.Sent(*keys[i], fields[i]->value)});
        Arrange(rows);
    }

    const float top = HEAD + 124, foot = H - FOOT - 50;
    DrawItems(top, foot - top - 8, [&](const Item& item, float y) { DrawChooseHeading(item, keys, y); }, [&](int row, float y) { DrawChooseRow(*keys[(size_t)row], *fields[(size_t)row], y); });
    if (items.empty()) ui.Text(W / 2, top + 100, keys.empty() ? "Nothing is changed in F8" : "Nothing here fits", LABEL, ui.theme.dim, HF_ALIGN_CENTRE);
    if (ui.Button(EDGE, foot, 108, "BACK")) { Go(View::Lobby); return; }
    ui.Type(note, EDGE + 120, foot, 620, "Add a note, if you like", wire::MAX_NOTE);
    bool can = ready && chosen > 0 && !working && status.inLobby && !lobby.Peers().empty() && lobby.Sending() < 0 && lobby.Current().phase == lobby::Phase::None;
    if (ui.Button(W - EDGE - 240, foot, 240, "SEND " + std::to_string(chosen) + " CHOSEN", can ? Style::Primary : Style::Disabled)) Send(false, true);
}
} // namespace panel
