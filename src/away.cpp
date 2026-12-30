// Metal Gear Online starts from inside The Phantom Pain, in the same folder, so it loads what is there too. IHHook knows that it isn't for that game and leaves
// its functions alone, but it still takes over its picture (IHH::Initialize), and then Metal Gear Online closes again. Nothing is done to Metal Gear Online: the
// file is only out of the way for the moment in which Windows loads that game's DLLs, and back in its place right after that
#include "common.h"
#include <cstring>
#include <algorithm>
#include <algorithm>
#define IS L"dinput8.dll"
#define ASIDE L"dinput8.dll.not_for_mgo"
static BOOL (WINAPI *o_process)(LPCSTR, LPSTR, LPSECURITY_ATTRIBUTES, LPSECURITY_ATTRIBUTES, BOOL, DWORD, LPVOID, LPCSTR, LPSTARTUPINFOA, LPPROCESS_INFORMATION);
static std::wstring s_dir;
static bool there(const std::wstring &p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
static bool is_ihhook(const std::wstring &p)
{
    static const char SAYS[] = "IHHook is not for mgo"; HANDLE f = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0, OPEN_EXISTING, 0, 0); if (f == INVALID_HANDLE_VALUE) return false;
    const DWORD n = GetFileSize(f, 0); DWORD got = 0; std::vector<char> b(n > 0 && n < 32000000 ? n : 0); const bool ok = !b.empty() && ReadFile(f, b.data(), n, &got, 0) && got == n; CloseHandle(f);
    return ok && std::search(b.begin(), b.end(), SAYS, SAYS + sizeof SAYS - 1) != b.end();
}
int away_back(const std::wstring &dir) // 0 nothing to do, 1 it is back, -1 it can't be put back. Metal Gear Online calls it as well, as the only thing that Cipher does there
{
    const std::wstring a = dir + ASIDE, p = dir + IS; if (!there(a)) return 0; if (there(p)) { DeleteFileW(a.c_str()); return 0; } return MoveFileW(a.c_str(), p.c_str()) ? 1 : -1;
}
static BOOL WINAPI h_process(LPCSTR app, LPSTR cmd, LPSECURITY_ATTRIBUTES a, LPSECURITY_ATTRIBUTES b, BOOL i, DWORD f, LPVOID env, LPCSTR dir, LPSTARTUPINFOA si, LPPROCESS_INFORMATION pi)
{
    std::string l = std::string(app ? app : "") + "|" + (cmd ? cmd : ""); for (char &c : l) if (c >= 'A' && c <= 'Z') c += 32; bool out = false;
    if (l.find("mgsvmgo.exe") != std::string::npos) { const std::wstring p = s_dir + IS, to = s_dir + ASIDE; if (is_ihhook(p)) { DeleteFileW(to.c_str()); out = MoveFileW(p.c_str(), to.c_str()) != 0; put(out ? "Metal Gear Online starts, without IHHook" : "! Metal Gear Online starts, IHHook couldn't be moved out of its way (error %lu)", GetLastError()); } else put("Metal Gear Online starts"); }
    const BOOL ok = o_process(app, cmd, a, b, i, f, env, dir, si, pi); const DWORD e = GetLastError(); if (!ok && out) away_back(s_dir); if (!ok) put("! it could not be started (error %lu)", e); SetLastError(e); return ok;
}
void away_start(uint8_t *base, const std::wstring &dir)
{
    s_dir = dir; const int back = away_back(dir); if (back) feed(back > 0 ? "! IHHook was still out of the way from the last time you went to Metal Gear Online. It is back, restart the game to have it" : "! IHHook is still named \"dinput8.dll.not_for_mgo\", please name it dinput8.dll again");
    const IMAGE_NT_HEADERS64 *nt = (IMAGE_NT_HEADERS64 *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew); const IMAGE_DATA_DIRECTORY &d = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT]; if (!d.VirtualAddress) return;
    for (auto *m = (IMAGE_IMPORT_DESCRIPTOR *)(base + d.VirtualAddress); m->Name; m++) { // the game's own list of what it calls
        if (_stricmp((char *)base + m->Name, "kernel32.dll")) continue; const FARPROC want = GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "CreateProcessA");
        const uint32_t names = m->OriginalFirstThunk; void **at = (void **)(base + m->FirstThunk); auto *n = (uint64_t *)(base + (names ? names : m->FirstThunk));
        for (int i = 0; names ? n[i] != 0 : at[i] != nullptr; i++) if (at[i] == (void *)want || (names && !(n[i] >> 63) && !strcmp((char *)base + (uint32_t)n[i] + 2, "CreateProcessA"))) {
            DWORD old, tmp; if (!VirtualProtect(at + i, 8, PAGE_READWRITE, &old)) return; o_process = (decltype(o_process))at[i]; at[i] = (void *)h_process; VirtualProtect(at + i, 8, old, &tmp); return; }
    }
    put("! the way to Metal Gear Online is not as expected");
}
