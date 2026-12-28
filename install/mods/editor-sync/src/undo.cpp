#include "undo.h"
#include <algorithm>
#include <set>

namespace undo
{
static bool Same(const std::string& a, const std::string& b) { return a == b || (!a.empty() && !b.empty() && preset::SameValue(a, b)); }

static std::string ValueOf(const preset::Fields& fields, const std::string& key)
{
    auto found = fields.find(key);
    return found != fields.end() ? found->second.value : "";
}

int Steps::Add(const lobby::Line& name, const preset::Fields& before, const preset::Fields& after)
{
    Step step;
    step.name = name;
    step.id = lines + 1;
    std::map<std::string, std::string> labels;
    for (auto* fields : {&before, &after}) for (auto& f : *fields) labels[f.first] = f.second.label;
    for (auto& l : labels)
    {
        const std::string was = ValueOf(before, l.first), is = ValueOf(after, l.first);
        if (Same(was, is)) continue;
        Stack& stack = stacks[l.first];
        stack.label = l.second;
        if (stack.layers.empty() || !Same(Top(stack), was)) stack.layers.push_back({0, was}); /* the player's own, since the last step */
        stack.layers.push_back({step.id, is});
        step.count++;
    }
    if (step.count == 0) return 0;
    lines++;
    steps.push_back(step);
    return step.id;
}

const Step* Steps::Of(int line) const
{
    if (line == 0) return nullptr;
    for (auto& s : steps) if (s.id == line || s.undone == line) return &s;
    return nullptr;
}

const Step* Steps::Last() const
{
    for (auto s = steps.rbegin(); s != steps.rend(); ++s) if (s->on) return &*s;
    return nullptr;
}

bool Steps::On(int step) const
{
    const Step* s = Of(step);
    return s == nullptr || s->on;
}

const std::string& Steps::Top(const Stack& stack, int flipped) const
{
    for (auto l = stack.layers.rbegin(); l != stack.layers.rend(); ++l)
        if (l->step == 0 || On(l->step) != (l->step == flipped)) return l->value;
    return stack.layers.front().value;
}

Change Steps::PlanOf(int id, const preset::Fields& mine) const
{
    Change out;
    for (auto& s : stacks)
    {
        const auto& layers = s.second.layers;
        auto own = std::find_if(layers.begin(), layers.end(), [id](const Layer& l) { return l.step == id; });
        if (own == layers.end()) continue;
        const std::string &now = Top(s.second), &then = Top(s.second, id);
        const bool players = !Same(ValueOf(mine, s.first), now) || std::any_of(own, layers.end(), [](const Layer& l) { return l.step == 0; });
        out.moves |= !players;
        if (players || Same(now, then)) { out.later++; continue; }
        out.labels.push_back(s.second.label);
        if (then.empty()) out.resets.push_back(s.first); else out.fields[s.first] = {then, s.second.label};
    }
    return out;
}

int Steps::Toggle(int id)
{
    for (auto& s : steps)
    {
        if (s.id != id) continue;
        s.on = !s.on;
        s.undone = s.on ? 0 : ++lines;
        return s.undone;
    }
    return 0;
}
} // namespace undo
