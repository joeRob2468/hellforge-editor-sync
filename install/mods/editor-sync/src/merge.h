/* The three-way merge: this player's changes, another player's, and what the two last had in common (the base). */
#pragma once
#include <set>
#include <string>
#include <vector>
#include "preset.h"

namespace merge
{
enum class State
{
    Add,      /* only they changed it: taken */
    Update,   /* they changed it since the base, this player did not: taken */
    Kept,     /* this player changed it since the base, they did not: kept */
    Removed,  /* they no longer change it: kept unless the player says otherwise, for they may never have applied it */
    Conflict, /* both changed it: the player chooses */
};
enum class Choice { None, Mine, Theirs };

struct Row
{
    std::string key, label;
    std::string mine, theirs; /* JSON text, "" when that side does not change the field */
    State state;
    Choice choice;
};

struct Plan
{
    std::vector<Row> rows; /* conflicts first; fields that are the same on both sides are only counted */
    int same = 0;
    int Count(State state) const;
    int Unresolved() const;
    /* The fields to import over this player's own. */
    preset::Fields Taken() const;
    /* The fields to put back to default, as they did. */
    std::vector<std::string> Resets() const;
    /* The keys where mine stays other than theirs. */
    std::set<std::string> NotTaken() const;
};

/* part: theirs is only some of their changes, so one that is missing from it is not one they reset. */
Plan Compare(const preset::Fields& mine, const preset::Fields& theirs, const preset::Fields& base, bool part = false);
/* Resets taken as any other change, for a merge nobody looks at: one of theirs where this player still has the last common
 * value, and one of this player's own, which stays, where they do. */
void TakeResets(const std::vector<std::string>& theirs, const std::set<std::string>& own, const preset::Fields& base, Plan* plan);
/* The item a field belongs to, as the editor's labels begin ("AR-23 Liberator"), and the rest of the label. */
std::string GroupOf(const std::string& label);
std::string RestOf(const std::string& label);
/* The choices of an earlier plan, kept where nothing about the field changed since. */
void KeepChoices(const Plan& before, Plan* now);
} // namespace merge
