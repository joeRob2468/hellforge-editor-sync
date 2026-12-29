#include "merge.h"
#include <algorithm>
#include <map>
#include <set>

namespace merge
{
using preset::Fields;

static const preset::Field* Of(const Fields& fields, const std::string& key)
{
    auto found = fields.find(key);
    return found != fields.end() ? &found->second : nullptr;
}

/* A field the two sides differ on. */
static State StateOf(const preset::Field* mine, const preset::Field* theirs, const preset::Field* base)
{
    /* Gone here after a merge may mean the player never pressed APPLY, so it is asked, not taken for a reset. */
    if (mine == nullptr) return base != nullptr ? State::Conflict : State::Add;
    if (base != nullptr && preset::SameValue(theirs->value, base->value)) return State::Kept;
    if (base != nullptr && preset::SameValue(mine->value, base->value)) return State::Update;
    return State::Conflict;
}

static Choice Default(State state)
{
    if (state == State::Conflict) return Choice::None;
    return state == State::Add || state == State::Update ? Choice::Theirs : Choice::Mine;
}

/* The name the player's own editor gave the field, before the one another player sent. */
static std::string LabelOf(const std::string& key, const preset::Field* own, const preset::Field* other)
{
    if (own != nullptr && !own->label.empty()) return own->label;
    return other != nullptr && !other->label.empty() ? other->label : key;
}

static bool Before(const Row& a, const Row& b)
{
    bool first = a.state == State::Conflict, second = b.state == State::Conflict;
    if (first != second) return first;
    return a.state != b.state ? a.state < b.state : a.label < b.label;
}

static constexpr const char* SEPARATOR = " \xC2\xB7 "; /* between an item and its field, in the editor's labels */

std::string GroupOf(const std::string& label)
{
    size_t at = label.find(SEPARATOR);
    return at == std::string::npos ? "Other" : label.substr(0, at);
}

std::string RestOf(const std::string& label)
{
    size_t at = label.find(SEPARATOR);
    return at == std::string::npos ? label : label.substr(at + 4);
}

Plan Compare(const Fields& mine, const Fields& theirs, const Fields& base, bool part)
{
    Plan plan;
    for (auto& [key, field] : theirs)
    {
        const preset::Field* own = Of(mine, key);
        if (own != nullptr && preset::SameValue(own->value, field.value)) { plan.same++; continue; }
        State state = StateOf(own, &field, Of(base, key));
        plan.rows.push_back({key, LabelOf(key, own, &field), own != nullptr ? own->value : "", field.value, state, Default(state)});
    }
    if (!part) for (auto& entry : base)
    {
        const preset::Field* own = Of(mine, entry.first);
        if (own == nullptr || Of(theirs, entry.first) != nullptr) continue;
        plan.rows.push_back({entry.first, LabelOf(entry.first, own, nullptr), own->value, "", State::Removed, Choice::Mine});
    }
    std::stable_sort(plan.rows.begin(), plan.rows.end(), Before);
    return plan;
}

void TakeResets(const std::vector<std::string>& theirs, const std::set<std::string>& own, const Fields& base, Plan* plan)
{
    const std::set<std::string> gone(theirs.begin(), theirs.end());
    for (auto& r : plan->rows)
    {
        const preset::Field* was = Of(base, r.key);
        if (was == nullptr) continue;
        if (r.state == State::Removed && gone.count(r.key) && preset::SameValue(r.mine, was->value)) r.choice = Choice::Theirs;
        if (r.mine.empty() && own.count(r.key) && preset::SameValue(r.theirs, was->value)) r.choice = Choice::Mine;
    }
}

void KeepChoices(const Plan& before, Plan* now)
{
    std::map<std::string, const Row*> old;
    for (auto& r : before.rows) old[r.key] = &r;
    for (auto& r : now->rows)
    {
        auto found = old.find(r.key);
        if (found == old.end()) continue;
        const Row& o = *found->second;
        if (o.state == r.state && o.mine == r.mine && o.theirs == r.theirs) r.choice = o.choice;
    }
}

int Plan::Count(State state) const
{
    return (int)std::count_if(rows.begin(), rows.end(), [&](const Row& r) { return r.state == state; });
}

int Plan::Unresolved() const
{
    return (int)std::count_if(rows.begin(), rows.end(), [](const Row& r) { return r.choice == Choice::None; });
}

Fields Plan::Taken() const
{
    Fields out;
    for (auto& r : rows) if (r.choice == Choice::Theirs && !r.theirs.empty()) out[r.key] = {r.theirs, r.label};
    return out;
}

std::set<std::string> Plan::NotTaken() const
{
    std::set<std::string> out;
    for (auto& r : rows) if (r.choice != Choice::Theirs) out.insert(r.key);
    return out;
}

std::vector<std::string> Plan::Resets() const
{
    std::vector<std::string> out;
    for (auto& r : rows) if (r.state == State::Removed && r.choice == Choice::Theirs) out.push_back(r.key);
    return out;
}
} // namespace merge
