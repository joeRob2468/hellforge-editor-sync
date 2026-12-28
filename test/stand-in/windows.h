/* The two calls editor_link.cpp needs, so its test runs without Windows. */
#pragma once
#define _WINDOWS_
#define WINAPI
typedef void* HMODULE;
typedef void* FARPROC;
extern FARPROC g_editorApi;
inline HMODULE GetModuleHandleW(const wchar_t*) { return g_editorApi; }
inline FARPROC GetProcAddress(HMODULE, const char*) { return g_editorApi; }
