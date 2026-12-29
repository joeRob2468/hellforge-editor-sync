/* The F7 panel, and the notice over the game. The caller holds the mod's lock.
 *   panel.cpp        what the presses do          panel_notice.cpp the notice over the game
 *   panel_views.cpp  the pages                    panel_lists.cpp  the lists of fields: merge, choose, preview */
#pragma once
#include <deque>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "editor_link.h"
#include "files.h"
#include "hellforge_mod.h"
#include "lobby.h"
#include "merge.h"
#include "ui.h"
#include "undo.h"

namespace panel
{
/* The F8 editor's header, status line, footer and buttons, in a smaller window. */
constexpr float W = 1100, H = 660, HEAD = 58, STATUS = 40, FOOT = 56, EDGE = 20;
constexpr float BODY_END = H - FOOT - STATUS, TABLE = HEAD + 66, STRIP = 22, ACTIONS = H - FOOT + (FOOT - ui::BUTTON) / 2;

constexpr uint64_t SHOWN_FOR = 8000; /* a notice that goes by itself */

struct Status { bool inLobby = false; bool hostStats = false; /* the lobby plays with its host's stats: F8 is read-only when joined */ };

class Panel
{
public:
    std::function<void(const std::string&)> log;
    /* What a virtual key types with the keys held now, as UTF-8; left out, plain letters and digits. */
    void TypeWith(std::function<std::string(uint32_t key)> text) { ui.textOf = std::move(text); }
    /* The arrows' pictures; left out, there are none. */
    void DrawWith(std::function<bool(uint32_t character, int emPixels, symbols::Glyph* out)> symbol) { ui.symbolOf = std::move(symbol); }
    /* Whether a virtual key is down now; left out, no key repeats and none goes with Ctrl. */
    void HoldWith(std::function<bool(uint32_t key)> held) { ui.held = std::move(held); }

    Panel(lobby::Lobby& lobby, editor_link::Link& link) : lobby(lobby), link(link) {}
    void Opened(bool open);
    void Draw(const Status& status, const HfDraw& d, const HfInput& in, float dt);
    /* Every game frame, the panel open or not: an agreed force-apply is applied, where the editor lets the mod. */
    void Tick(const Status& status, uint64_t now);
    /* Once, when the X was pressed: the panel is to close. */
    bool TakeClose();
    bool WantsNotice() const;
    void DrawNotice(const HfDraw& d);

private:
    using Line = lobby::Line;
    /* The tabs; Preview and Next are pages of LOBBY. */
    enum class View { Lobby, Send, Review, History, Preview, Next };
    enum class Show { All, Conflicts };
    /* What the player is told or asked outside the panel, the most pressing first. */
    enum class About { Nothing, Vote, Steps, Flash, Offer };
    struct Request { About about = About::Nothing; lobby::OfferPtr offer; };
    /* A list's line: a heading (row -1) or one of its fields. */
    struct Item { int row; std::string group; std::vector<int> all; /* a heading's rows, those the search hides too */ std::string label; };
    struct Named { std::string label; bool first; bool shown; }; /* first: its item goes to the top of the list */

    lobby::Lobby& lobby;
    editor_link::Link& link;
    ui::Ui ui;
    Status status;
    View view = View::Lobby;
    uint64_t now = 0;

    /* this player's changes */
    files::Mine mine;
    std::set<std::string> gone; /* the fields this player put back to default, as seen between two reads */
    float mineAge = 0;
    bool working = false, reading = false; /* the editor is applying or answering a press; is asked for a refresh */
    uint32_t mineNumber = 0;               /* the editor's number for the changes last read */
    bool numbered = false;

    /* what the last press came to, and what is shown over the game for a moment */
    std::string message, flash;
    bool messageGood = false;
    float messageAge = 0, noteAge = 0;
    int noteSeen = -1;
    uint64_t flashUntil = 0;

    /* sending */
    bool forceArmed = false;
    std::map<std::string, bool> ticks; /* what the player ticked or unticked themselves; else what is not sent yet is ticked */
    uint32_t autoNumber = 0;
    uint64_t autoAt = 0, autoLook = 0;
    std::string autoWhy; /* why the last one did not go out, as logged */

    /* merging */
    lobby::OfferPtr offer; /* under review */
    merge::Plan plan, preview;
    lobby::OfferPtr gapOk; /* the vote whose losses UNDO cannot put back this player has been told of */
    bool staleOk = false, importForce = false;
    std::string import; /* the preset to import next, as F8 lists it */
    std::set<uint64_t> synced; /* players who get this one's changes, and whose changes merge, by themselves */
    std::set<lobby::OfferPtr> autoTried;
    std::map<std::string, std::string> refused; /* the values SYNC tried that did not take: not tried, nor told of, again */
    lobby::OfferPtr voteSeen; /* the vote on the page, and since when */
    uint64_t voteSince = 0;
    lobby::OfferPtr forceSeen; /* the force-apply that is being applied */
    undo::Steps steps; /* what merges and force-applies did, until the game closes */

    /* the list on the page */
    std::vector<Item> items;
    bool arranged = false;
    int cursor = -1;         /* the selected one of items, -1 not placed yet */
    uint64_t cursorFrom = 0; /* on LOBBY: whose offer is selected, 0 the first */
    bool typing = false;     /* the search had the keys as the frame began */
    Show show = Show::All;
    ui::Entry search;
    ui::Scroll scroll;
    std::string hint; /* what the button under the mouse does, this frame */

    /* the notice */
    std::set<lobby::OfferPtr> told; /* what it has told of */
    bool open = false, closeAsked = false;
    Request shown;
    uint64_t shownSince = 0;

    void Log(const std::string& line) const { if (log) log("panel: " + line); }
    void Say(const Line& line, bool good = false, int step = 0);
    void Flash(const std::string& text) { flash = text; flashUntil = now + SHOWN_FOR; }
    void Go(View to);

    /* panel.cpp */
    void ReadExport();
    void SetMine(const std::string& text);
    void NoteResets(const files::Mine& next);
    std::vector<std::string> Gone() const { return {gone.begin(), gone.end()}; }
    void LogLeftOut(const std::vector<std::string>& before) const;
    void Read(std::function<void(bool ok, const std::string& why)> then);
    void Refresh();
    void Changed(const preset::Fields& before);
    void WithChanges(std::function<void()> then);
    void Compare();
    void StartReview(const lobby::OfferPtr& which);
    /* What an apply came to: whether it was done, and the keys that have another value all the same. */
    using Applied = std::function<void(bool done, const std::set<std::string>& left)>;
    std::map<std::string, std::string> NotTaken(const preset::Fields& wanted, const std::vector<std::string>& resets) const;
    void LogNotTaken(const std::map<std::string, std::string>& fields) const;
    void Apply(editor_link::What what, const preset::Fields& fields, const std::vector<std::string>& resets, const Line& name, const Line& done, Applied then);
    void Put(editor_link::What what, const preset::Fields& fields, const std::vector<std::string>& resets, const Line& done, std::function<int()> took, Applied then);
    void PressUndo(int id);
    std::string UndoHint(const undo::Step& step) const;
    void ForceByHand();
    void ForceLinked();
    void Send(bool force, bool chosen);
    bool Ticked(const std::string& key, const preset::Field& field) const;
    void FinishMerge(const std::set<std::string>& left = {});
    bool StillStands(const std::string& before);
    void LogMerge(const lobby::Offer& from, const merge::Plan& of) const;
    void MergeLinked();
    void MergeByHand();
    void PressMerge();
    void Agree();
    std::string Gap() const;
    bool AgreeButton(float x, float y);
    void AutoMerge();
    void AutoSend();
    void SendIfChanged();
    uint64_t Behind() const;
    bool Ready() const { return mine.fresh && mine.error.empty(); }
    bool CanSend() const;

    /* panel_views.cpp */
    void OpenTab(View to);
    void DrawHeader();
    void DrawHeading(const std::string& title, const std::string& about, float w = W - 2 * EDGE);
    void DrawStrip(float y, const std::vector<std::pair<float, const char*>>& columns);
    float DrawRow(float y);
    void DrawActions();
    bool GoldKey();
    void Hints(float x, float end, std::string keys);
    uint64_t OfferKeys(float h);
    bool DrawArmed(float x);
    void DrawForceAsked(float y);
    void DrawForceMine(float y);
    void DrawForceApply(float y);
    void DrawPlayer(uint64_t id, const lobby::Peer& peer, float y);
    void DrawPlayers(float y);
    void DrawOffers(float& y);
    void DrawLobby();
    void DrawNext();
    void DrawHistory();
    void DrawStep(int line, float y);
    void DrawFooter();
    void DrawStatus(float dt);
    std::string Names() const;

    /* panel_lists.cpp */
    void Arrange(const std::vector<Named>& rows);
    bool Matches(const std::string& label) const;
    void DrawSearch(float x);
    void DrawRest(float x, float y);
    void Place(const std::string& label, bool heading);
    bool MoveCursor(float h);
    bool RowKey(uint32_t key);
    void DrawItems(float y, float h, const std::function<void(const Item&, float)>& heading, const std::function<void(int, float)>& row);
    void ArrangePlan(const merge::Plan& of);
    void Choose(const Item& item, merge::Choice to);
    void ReviewKeys();
    void DrawPlanRow(merge::Row& r, float y, bool choose);
    void DrawPlanHeading(const Item& item, float y, bool choose);
    void DrawReview();
    void DrawReviewActions();
    void DrawMergeButton(bool ready, float x, float w);
    void DrawPreview();
    void DrawPreviewActions();
    void ComparePreview();
    void DrawChoose();
    void DrawChooseActions();
    void Tick(const Item& item, const std::vector<const std::string*>& keys, bool on);
    size_t Chosen() const;
    void DrawChooseRow(const std::string& key, const preset::Field& field, float y);
    void DrawChooseHeading(const Item& item, const std::vector<const std::string*>& keys, float y);

    /* panel_notice.cpp */
    lobby::OfferPtr NewOffer() const;
    Request Wanted() const;
    void PickNotice();
    float NoticeLeft() const;
};

/* "1 change", "2 changes" */
std::string Count(size_t n, const char* what);

} // namespace panel
