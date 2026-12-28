/* What merges and force-applies did to this player's settings, so that each can be undone on its own, in any order. */
#pragma once
#include <map>
#include <string>
#include <vector>
#include "lobby.h"
#include "preset.h"

namespace undo
{
/* id: its line in the history. undone: the line that says it was undone, 0 while it is on. */
struct Step { int id = 0, undone = 0; bool on = true; size_t count = 0; lobby::Line name = ""; };

/* What undoing a step, or taking that back, would do now. later: settings that something changed since, which stay. */
struct Change { preset::Fields fields; std::vector<std::string> resets, labels; size_t later = 0; bool moves = false; /* false: all of it is overtaken */ };

class Steps
{
public:
    /* The settings before and after one apply; its id, 0 when it changed none. */
    int Add(const lobby::Line& name, const preset::Fields& before, const preset::Fields& after);
    /* The step this history line did or undid, nullptr none. */
    const Step* Of(int line) const;
    /* The newest one that is on. */
    const Step* Last() const;
    Change PlanOf(int id, const preset::Fields& mine) const;
    /* Undone, or on again. Returns the id for the history line that says so, 0 for one that needs none. */
    int Toggle(int id);

private:
    /* Who set a field, oldest first; "" is its default. step 0 is the player, whose layers always count. */
    struct Layer { int step; std::string value; };
    struct Stack { std::string label; std::vector<Layer> layers; };

    std::map<std::string, Stack> stacks;
    std::vector<Step> steps;
    int lines = 0;

    /* The top layer that counts, with `flipped` as if it were toggled. */
    const std::string& Top(const Stack& stack, int flipped = 0) const;
    bool On(int step) const;
};
} // namespace undo
