#include "files.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <algorithm>
#include <vector>

namespace files
{
namespace
{
const std::wstring EXPORTS = L"HellForge "; /* how the editor names what EXPORT writes */
constexpr uint64_t SECOND = 10000000; /* in FILETIME's units */
std::wstring g_editor, g_sandbox;

std::wstring Wide(const std::string& s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring out((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &out[0], n);
    return out;
}

/* A file's first bytes, at most `most`; false when it cannot be read or holds more than 16 MB. */
bool ReadStart(const std::wstring& path, size_t most, std::string* out)
{
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size;
    DWORD got = 0;
    bool ok = GetFileSizeEx(file, &size) && size.QuadPart <= (16 << 20);
    if (ok)
    {
        out->resize(std::min(most, (size_t)size.QuadPart));
        ok = out->empty() || (ReadFile(file, &(*out)[0], (DWORD)out->size(), &got, nullptr) && got == out->size());
    }
    CloseHandle(file);
    return ok;
}

uint64_t Number(const FILETIME& t) { return (uint64_t)t.dwHighDateTime << 32 | t.dwLowDateTime; }

uint64_t Written(const std::wstring& path)
{
    WIN32_FILE_ATTRIBUTE_DATA data;
    return GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data) ? Number(data.ftLastWriteTime) : 0;
}

/* When the export was made, as the editor wrote into it: a sandboxed session's files are copied when it ends, so their
 * file times say nothing. */
uint64_t Created(const std::string& text)
{
    size_t at = text.find("\"created\"");
    if (at == std::string::npos) return 0;
    at = text.find('"', text.find(':', at));
    unsigned y, mo, d, h, mi, s;
    if (at == std::string::npos || sscanf(text.c_str() + at, "\"%4u-%2u-%2uT%2u:%2u:%2uZ", &y, &mo, &d, &h, &mi, &s) != 6) return 0;
    SYSTEMTIME time = {(WORD)y, (WORD)mo, 0, (WORD)d, (WORD)h, (WORD)mi, (WORD)s, 0};
    FILETIME file;
    return SystemTimeToFileTime(&time, &file) ? Number(file) : 0;
}

std::wstring WriteFolder() { return (g_sandbox.empty() ? g_editor : g_sandbox) + L"\\presets"; }

/* The newest export: its time stands before its fields, so only the start of each is read. */
void NewestIn(const std::wstring& folder, uint64_t* newest, std::wstring* path)
{
    WIN32_FIND_DATAW found;
    HANDLE find = FindFirstFileW((folder + L"\\" + EXPORTS + L"*.json").c_str(), &found);
    if (find == INVALID_HANDLE_VALUE) return;
    do
    {
        std::string one;
        std::wstring file = folder + L"\\" + found.cFileName;
        if (!ReadStart(file, 2048, &one)) continue;
        uint64_t created = Created(one);
        if (created > *newest) { *newest = created; *path = file; }
    } while (FindNextFileW(find, &found));
    FindClose(find);
}
} // namespace

void Start(const std::string& editorFolder)
{
    g_editor = Wide(editorFolder);
    wchar_t sandbox[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"HELLFORGE_SANDBOX_STATS", sandbox, MAX_PATH);
    if (n > 0 && n < MAX_PATH) g_sandbox = sandbox;
}

Mine ReadMine()
{
    Mine mine;
    uint64_t created = 0;
    std::wstring path;
    std::string text;
    NewestIn(g_editor + L"\\presets", &created, &path);
    if (!g_sandbox.empty()) NewestIn(g_sandbox + L"\\presets", &created, &path);
    uint64_t saved = std::max(Written(g_editor + L"\\..\\zz.local.stats\\hellforge-stats.json"), Written(g_editor + L"\\mod-stats.json"));
    if (!g_sandbox.empty()) saved = std::max(saved, Written(g_sandbox + L"\\changes.json"));
    if (created == 0) { mine.fresh = saved == 0; return mine; }
    preset::Preset p;
    if (!ReadStart(path, SIZE_MAX, &text)) { mine.error = "it cannot be opened"; return mine; }
    if (!preset::Read(text, &p, &mine.error)) return mine;
    mine.any = true;
    mine.name = p.name;
    mine.fields = std::move(p.fields);
    /* An export holds changes the editor is still writing to disk, and its time has whole seconds. */
    mine.fresh = saved != 0 && saved <= created + 3 * SECOND;
    return mine;
}

std::string WriteForImport(const std::string& title, const preset::Fields& fields, std::string* error)
{
    std::string shown = "Editor Sync - ";
    for (char c : title) shown += (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == '-' ? c : '_';
    std::string text = preset::Write(shown, fields);
    std::wstring folder = WriteFolder(), path = folder + L"\\" + Wide(shown) + L".hd2rpreset.json", partial = path + L".partial";
    CreateDirectoryW(folder.c_str(), nullptr);
    HANDLE file = CreateFileW(partial.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD put = 0;
    bool ok = file != INVALID_HANDLE_VALUE && WriteFile(file, text.data(), (DWORD)text.size(), &put, nullptr) && put == text.size();
    if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    if (ok && MoveFileExW(partial.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) return shown;
    DeleteFileW(partial.c_str());
    *error = "The preset could not be written";
    return "";
}
} // namespace files
