/* The three-way merge: this player's changes, another player's, and what the two last had in common (the base). */
#pragma once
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
    Removed,  /* they no longer change it; a preset cannot say "default", so it is only shown */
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
};

Plan Compare(const preset::Fields& mine, const preset::Fields& theirs, const preset::Fields& base);
/* The choices of an earlier plan, kept where nothing about the field changed since. */
void KeepChoices(const Plan& before, Plan* now);
} // namespace merge
