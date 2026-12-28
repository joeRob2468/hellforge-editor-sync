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
constexpr float C_MARK = EDGE + 12, C_LABEL = EDGE + 130, C_MINE = 510, C_THEIRS = 690, C_PICK = W - 230, PICK = 94, VALUE_W = 170;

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

/* The selection on the line with this label; when that is gone, near where it was, and at first on the first field. */
void Panel::Place(const std::string& label, bool heading)
{
    const int last = (int)items.size() - 1;
    for (int i = 0; cursor >= 0 && i <= last; i++) if (items[(size_t)i].label == label && (items[(size_t)i].row < 0) == heading) { cursor = i; return; }
    cursor = std::min(cursor < 0 ? 1 : cursor, last);
}

/* The rows under their items: items with something to decide first, then by name. */
void Panel::Arrange(const std::vector<Named>& rows)
{
    struct Group { bool first = false; std::vector<int> all, seen; };
    std::map<std::string, Group> groups;
    for (size_t i = 0; i < rows.size(); i++)
    {
        Group& g = groups[merge::GroupOf(rows[i].label)];
        if (!rows[i].shown) continue;
        g.first |= rows[i].first;
        g.all.push_back((int)i);
        if (Matches(rows[i].label)) g.seen.push_back((int)i);
    }
    const bool placed = cursor >= 0 && cursor < (int)items.size(), heading = placed && items[(size_t)cursor].row < 0;
    const std::string label = placed ? items[(size_t)cursor].label : "";
    items.clear();
    for (bool first : {true, false})
        for (auto& [name, g] : groups)
        {
            if (g.first != first || g.seen.empty()) continue;
            items.push_back({-1, name, g.all, name});
            for (int row : g.seen) items.push_back({row, name, {row}, rows[(size_t)row].label});
        }
    Place(label, heading);
    arranged = true;
}

/* Over a list too long to take in at once, or once a letter or Ctrl+F asks for it, as in F8. x is its right end. */
void Panel::DrawSearch(float x, size_t rows)
{
    std::string before = search.text;
    const bool letter = !typing && !ui.Letter().empty(), find = !typing && ui.Control() && ui.KeyPressed('F');
    if (letter) search.text.clear();
    if (letter || find) search.focus = true;
    if (rows <= 15 && search.text.empty() && !search.focus) return;
    ui.Type(search, x - 240, HEAD + 16, 240, "Search", 40);
    if (search.text == before) return;
    scroll = ui::Scroll();
    cursor = -1;
    arranged = false;
}

/* The keys that move the selection, as in F8; true when one did. While a search is typed only those that type nothing. */
bool Panel::MoveCursor(float h)
{
    const int last = (int)items.size() - 1, page = std::max(1, (int)(h / ROW) - 1), before = cursor;
    if (last < 0) return false;
    if (ui.KeyPressed(ui::KEY_UP)) cursor--;
    if (ui.KeyPressed(ui::KEY_DOWN)) cursor++;
    if (ui.KeyPressed(ui::KEY_PAGE_UP)) cursor -= page;
    if (ui.KeyPressed(ui::KEY_PAGE_DOWN)) cursor += page;
    if (ui.KeyPressed(ui::KEY_HOME)) cursor = 0;
    if (ui.KeyPressed(ui::KEY_END)) cursor = last;
    cursor = std::clamp(cursor, 0, last);
    return cursor != before;
}

/* A key for the selected line, which the search does not take. */
bool Panel::RowKey(uint32_t key)
{
    if (typing || search.focus || ui.Control() || cursor < 0 || cursor >= (int)items.size() || !ui.KeyPressed(key)) return false;
    ui.Sounds(editor_link::Tone::Click);
    return true;
}

void Panel::DrawItems(float y, float h, const std::function<void(const Item&, float)>& heading, const std::function<void(int, float)>& row)
{
    if (MoveCursor(h)) scroll.at = std::clamp(scroll.at, (float)(cursor + 1) * ROW - h, (float)cursor * ROW);
    ui.Scrolls(scroll, 0, y, W, h, (float)items.size() * ROW, false);
    ui.Clip(0, y, W, h);
    for (size_t i = (size_t)(scroll.at / ROW); i < items.size(); i++)
    {
        float at = y + (float)i * ROW - scroll.at;
        if (at >= y + h) break;
        const Item& item = items[i];
        const bool over = ui.Over(EDGE, at, W - 2 * EDGE, ROW);
        if (over && (ui.in->pressed & HF_MOUSE_LEFT)) cursor = (int)i;
        if (item.row < 0) ui.Box(EDGE, at, W - 2 * EDGE, ROW, ui.theme.panelAlt);
        if ((int)i == cursor) { ui.Box(EDGE, at, W - 2 * EDGE, ROW, ui::Wash(ui.theme.gold, 34)); ui.Box(EDGE, at, 3, ROW, ui.theme.gold); }
        else if (over && item.row >= 0) ui.Box(EDGE, at, W - 2 * EDGE, ROW, ui.theme.hover);
        if (item.row < 0) { ui.Title(EDGE + 12, at + ROW / 2, item.group, LABEL, ui.theme.text); heading(item, at); continue; }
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
        bool shows = view != View::Review || show == Show::All || r.state == State::Conflict;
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
    if (!choose || show == Show::All) ui.Title(C_MARK, cy, word, TINY, choose ? colour : r.theirs.empty() ? ui.theme.pending : ui.theme.dim);
    float label = !choose || show == Show::All ? C_LABEL : C_MARK + 16;
    ui.Cell(label, cy, C_MINE - label - 12, merge::RestOf(r.label), ui.theme.text);
    ui.Cell(C_MINE, cy, VALUE_W, r.mine.empty() ? "default" : preset::Shown(r.mine), r.choice == Choice::Mine ? ui.theme.text : ui.theme.faint);
    ui.Cell(C_THEIRS, cy, VALUE_W, r.theirs.empty() ? "default" : preset::Shown(r.theirs), r.choice == Choice::Theirs ? ui.theme.text : ui.theme.faint);
    if (!choose) return;
    if (r.state == State::Removed && !link.CanReset()) { ui.Text(C_PICK, cy, "reset it in F8 to match", SMALL, ui.theme.faint); return; }
    if (ui.Pick(C_PICK, y + 4, PICK, "MINE", r.choice == Choice::Mine)) r.choice = Choice::Mine;
    if (ui.Pick(C_PICK + PICK + 6, y + 4, PICK, "THEIRS", r.choice == Choice::Theirs)) r.choice = Choice::Theirs;
}

/* None: back to what the merge would do by itself. */
void Panel::Choose(const Item& item, Choice to)
{
    for (int i : item.all)
    {
        merge::Row& r = plan.rows[(size_t)i];
        if (to == Choice::None) r.choice = r.state == State::Conflict ? Choice::None : r.state == State::Add || r.state == State::Update ? Choice::Theirs : Choice::Mine;
        else if (r.state != State::Removed || to == Choice::Mine || link.CanReset()) r.choice = to;
    }
}

void Panel::ReviewKeys()
{
    if (RowKey(ui::KEY_LEFT)) Choose(items[(size_t)cursor], Choice::Mine);
    if (RowKey(ui::KEY_RIGHT)) Choose(items[(size_t)cursor], Choice::Theirs);
    if (RowKey(ui::KEY_DELETE)) Choose(items[(size_t)cursor], Choice::None);
}

/* MINE and THEIRS for a whole item, its rows that the search hides too, or a hidden conflict would stay open unseen. */
void Panel::DrawPlanHeading(const Item& item, float y, bool choose)
{
    if (!choose || item.all.size() < 2) return;
    auto all = [&](Choice c) { return std::all_of(item.all.begin(), item.all.end(), [&](int i) { return plan.rows[(size_t)i].choice == c; }); };
    Choice to = Choice::None;
    if (ui.Pick(C_PICK, y + 4, PICK, "MINE", all(Choice::Mine))) to = Choice::Mine;
    if (ui.Pick(C_PICK + PICK + 6, y + 4, PICK, "THEIRS", all(Choice::Theirs))) to = Choice::Theirs;
    if (to != Choice::None) Choose(item, to);
}

/* MERGE, once every conflict is decided and this player's own changes are known. */
void Panel::DrawMergeButton(bool ready, float x, float w)
{
    if (working || plan.Unresolved() > 0) { ui.Button(x, ACTIONS, w, working ? "MERGING..." : "MERGE", Style::Disabled); return; }
    if (ready || staleOk) { if (ui.Button(x, ACTIONS, w, "MERGE", Style::Primary) || GoldKey()) PressMerge(); return; }
    if (!ui.Button(x, ACTIONS, w, "MERGE WITHOUT EXPORT", Style::Danger)) return;
    staleOk = true;
    Say("Changes you made since your last export are not shown here and could be overwritten. EXPORT first, or press MERGE.");
}

void Panel::DrawReviewActions()
{
    const float all = 120, w = 210;
    const bool several = plan.Count(State::Conflict) > 1;
    float x = W - EDGE;
    Choice to = Choice::None;
    if (several)
    {
        if (ui.Button(x - all, ACTIONS, all, "ALL THEIRS")) to = Choice::Theirs;
        if (ui.Button(x - 2 * all - 10, ACTIONS, all, "ALL MINE")) to = Choice::Mine;
        x -= 2 * all + 20;
    }
    if (to != Choice::None) for (auto& r : plan.rows) if (r.state == State::Conflict) r.choice = to;
    float at = EDGE;
    if (int left = plan.Unresolved()) at += ui.Text(EDGE, H - FOOT / 2, "Decide " + Count((size_t)left, "conflict") + " first", LABEL, ui.theme.error) + 20;
    Hints(at, "\xE2\x86\x91\xE2\x86\x93 select   \xE2\x86\x90\xE2\x86\x92 mine, theirs   Del clear   Ctrl+Enter merge");
    DrawMergeButton(Ready(), x - w, w);
}

/* What needs no decision, in one line, and its rows on demand. */
void Panel::DrawRest(float x, float y)
{
    size_t theirs = 0, own = 0;
    for (auto& r : plan.rows) if (r.state != State::Conflict) { theirs += r.choice == Choice::Theirs; own += r.choice != Choice::Theirs; }
    if (theirs + own == 0) return;
    std::string line = theirs ? std::to_string(theirs) + (plan.Count(State::Conflict) ? " more" : "") + (theirs == 1 ? " merges by itself" : " merge by themselves") : "";
    if (own) line += (theirs ? ", " : "") + std::to_string(own) + (own == 1 ? " stays yours" : " stay yours");
    x += ui.Text(x, y, line, SMALL, ui.theme.faint) + 14;
    if (!ui.Link(x, y, show == Show::All ? "HIDE" : "SHOW")) return;
    show = show == Show::All ? Show::Conflicts : Show::All;
    scroll = ui::Scroll();
    search = ui::Entry();
    arranged = false;
}

void Panel::DrawReview()
{
    int conflicts = plan.Count(State::Conflict);
    DrawHeading(offer->name + "'s changes", conflicts ? "Pick MINE or THEIRS for each conflict, then MERGE" : "Nothing here conflicts with yours", W - 2 * EDGE - 260);
    float x = EDGE + ui.Width(offer->name + "'s changes", ui::HEADING, HF_FACE_TITLE) + 18;
    if (lobby.Offers().size() > 1 && ui.Link(x, HEAD + 25, "NEXT PLAYER"))
    {
        auto next = lobby.Offers().upper_bound(offer->from);
        StartReview(next == lobby.Offers().end() ? lobby.Offers().begin()->second : next->second);
        return;
    }
    if (lobby.Offers().size() > 1) x += ui.Width("NEXT PLAYER", TINY, HF_FACE_TITLE) + 24;
    DrawRest(x, HEAD + 25);
    DrawSearch(W - EDGE, show == Show::All ? plan.rows.size() : (size_t)conflicts);
    if (!arranged) ArrangePlan(plan);
    DrawStrip(TABLE, items.empty() ? std::vector<std::pair<float, const char*>>() :
        std::vector<std::pair<float, const char*>>{{show == Show::All ? C_LABEL : C_MARK, "SETTING"}, {C_MINE, "YOURS"}, {C_THEIRS, "THEIRS"}});
    ReviewKeys();
    DrawItems(TABLE + STRIP + 2, BODY_END - TABLE - STRIP - 6, [this](const Item& item, float y) { DrawPlanHeading(item, y, true); },
        [this](int row, float y) { DrawPlanRow(plan.rows[(size_t)row], y, true); });
    const char* none = plan.rows.empty() ? "You already have all of these changes" : !search.text.empty() ? "Nothing here fits the search" : "No conflicts: press MERGE";
    if (items.empty()) ui.Text(EDGE, TABLE + 44, none, SMALL, ui.theme.faint);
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
    std::string gap = Gap();
    DrawHeading("What " + lobby.Current().offer->name + "'s settings would change for you", gap.empty() ? "Nothing has changed yet" : gap, W - 2 * EDGE - 260);
    DrawSearch(W - EDGE, preview.rows.size());
    if (!arranged) ArrangePlan(preview);
    DrawStrip(TABLE, {{C_LABEL, "SETTING"}, {C_MINE, "YOURS NOW"}, {C_THEIRS, "WOULD BE"}});
    DrawItems(TABLE + STRIP + 2, BODY_END - TABLE - STRIP - 6, [this](const Item& item, float y) { DrawPlanHeading(item, y, false); },
        [this](int row, float y) { DrawPlanRow(preview.rows[(size_t)row], y, false); });
}

void Panel::DrawPreviewActions()
{
    const bool agreed = lobby.Current().own == lobby::Vote::Yes;
    Hints(EDGE, "F7 close   Tab next tab   \xE2\x86\x91\xE2\x86\x93 select   type to search");
    if (ui.Button(W - EDGE - 110, ACTIONS, 110, "BACK")) { Go(View::Lobby); return; }
    if (agreed) { ui.Text(W - EDGE - 130, H - FOOT / 2, "You agreed. Waiting for the others.", LABEL, ui.theme.ok, HF_ALIGN_RIGHT); return; }
    if (ui.Button(W - EDGE - 240, ACTIONS, 120, "REFUSE", Style::Danger)) { Log("REFUSE pressed"); lobby.Answer(false); return; }
    if (AgreeButton(W - EDGE - 450, ACTIONS)) Agree();
}

/* ---- choosing what to send ---- */

void Panel::DrawChooseRow(const std::string& key, const preset::Field& field, float y)
{
    bool on = Ticked(key, field), sent = lobby.Sent(key, field.value);
    float cy = y + ROW / 2;
    if (ui.Check(EDGE + 14, y + 7, on)) ticks[key] = !on;
    ui.Cell(EDGE + 46, cy, C_MINE - EDGE - 60, field.label.empty() ? key : merge::RestOf(field.label), on ? ui.theme.text : ui.theme.dim);
    ui.Cell(C_MINE, cy, VALUE_W * 2, preset::Shown(field.value), on ? ui.theme.text : ui.theme.faint);
    ui.Text(W - EDGE - 20, cy, sent ? "" : "not sent yet", SMALL, ui.theme.pending, HF_ALIGN_RIGHT);
}

void Panel::DrawChooseHeading(const Item& item, const std::vector<const std::string*>& keys, float y)
{
    size_t on = 0;
    for (int i : item.all) on += Ticked(*keys[(size_t)i], mine.fields.at(*keys[(size_t)i]));
    ui.Text(C_MINE, y + ROW / 2, std::to_string(on) + " of " + std::to_string(item.all.size()), SMALL, ui.theme.faint);
    bool all = on == item.all.size();
    if (!ui.Pick(C_PICK + PICK + 6, y + 4, PICK, all ? "NONE" : "ALL", all)) return;
    Tick(item, keys, !all);
}

void Panel::Tick(const Item& item, const std::vector<const std::string*>& keys, bool on)
{
    for (int i : item.all) ticks[*keys[(size_t)i]] = on;
}

size_t Panel::Chosen() const
{
    size_t n = 0;
    for (auto& f : mine.fields) n += Ticked(f.first, f.second);
    return n;
}

void Panel::DrawChoose()
{
    std::vector<const std::string*> keys;
    std::vector<const preset::Field*> fields;
    for (auto& f : mine.fields) { keys.push_back(&f.first); fields.push_back(&f.second); }

    const float tick = 120;
    DrawHeading("SEND", "Tick what the others should get. They look at it and take what they want.", W - 2 * EDGE - tick - 260);
    if (!keys.empty())
    {
        const bool all = Chosen() == keys.size();
        if (ui.Button(W - EDGE - tick, HEAD + 16, tick, all ? "TICK NONE" : "TICK ALL")) for (auto* key : keys) ticks[*key] = !all;
    }
    DrawSearch(W - EDGE - tick - 10, keys.size());
    if (!arranged)
    {
        std::vector<Named> rows;
        for (size_t i = 0; i < keys.size(); i++) rows.push_back({fields[i]->label.empty() ? *keys[i] : fields[i]->label, false, true});
        Arrange(rows);
    }
    if (RowKey(ui::KEY_SPACE) || RowKey(ui::KEY_RETURN))
    {
        const Item& at = items[(size_t)cursor];
        Tick(at, keys, !std::all_of(at.all.begin(), at.all.end(), [&](int i) { return Ticked(*keys[(size_t)i], *fields[(size_t)i]); }));
    }
    DrawStrip(TABLE, {{EDGE + 46, "SETTING"}, {C_MINE, "YOURS"}});
    DrawItems(TABLE + STRIP + 2, BODY_END - TABLE - STRIP - 6, [&](const Item& item, float y) { DrawChooseHeading(item, keys, y); },
        [&](int row, float y) { DrawChooseRow(*keys[(size_t)row], *fields[(size_t)row], y); });
    if (items.empty()) ui.Text(EDGE, TABLE + 44, keys.empty() ? "Nothing is changed in F8. Edit a field there, then press APPLY." : "Nothing here fits the search", SMALL, ui.theme.faint);
}

void Panel::DrawChooseActions()
{
    size_t chosen = Chosen();
    const bool can = CanSend() && chosen > 0;
    Hints(EDGE, "F7 close   Tab next tab   \xE2\x86\x91\xE2\x86\x93 select   Space tick   type to search   Ctrl+Enter send");
    if (ui.Button(W - EDGE - 210, ACTIONS, 210, "SEND " + std::to_string(chosen) + " CHOSEN", can ? Style::Primary : Style::Disabled) || (can && GoldKey())) Send(false, true);
}
} // namespace panel
