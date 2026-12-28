/* The editor's preset files: this player's newest EXPORT, and the file a merge leaves for IMPORT. */
#pragma once
#include <string>
#include "preset.h"

namespace files
{
struct Mine
{
    bool live = false;   /* read from the editor itself (editor_link.h), not from an export */
    bool any = false;    /* there is an export */
    bool fresh = false;  /* and nothing was saved since (or there is nothing saved at all) */
    std::string name, error;
    preset::Fields fields;
    std::vector<std::string> leftOut; /* live only: changes that can be neither sent nor put back by UNDO */
};

/* editorFolder: the editor's own folder in mods/ (UTF-8). */
void Start(const std::string& editorFolder);
Mine ReadMine();
/* Writes "Editor Sync - <title>" where the editor lists presets; the name it shows there, or "" with *error. */
std::string WriteForImport(const std::string& title, const preset::Fields& fields, std::string* error);
} // namespace files
