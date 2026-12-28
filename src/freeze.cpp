// IHHook, V Framework, FoxGlass and FoxPhysics each place their hooks from threads of their own, and stop all other threads while they do. When two
// of them do that at the same moment they stop each other, and nobody is left to let go: the game hangs before its first frame. So a thread that is
// just stopping others isn't stopped itself. And if everything stands still anyway, because the one who stopped the others waits for something that
// one of them holds, they are let go. SuspendThread and ResumeThread are replaced as a whole, the system's own functions below them do the work.
#include "common.h"
#include <atomic>
typedef LONG (NTAPI *NtFn)(HANDLE, PULONG);
struct Count { std::atomic<DWORD> id; std::atomic<int> n; };
static NtFn s_stop, s_go; static Count s_who[128], s_held[1024]; // who stops others, and how many; who is stopped, and how often
static std::atomic<DWORD> s_never, s_last; static std::atomic<int> s_skipped, s_unknown;
template <int N> static Count *find(Count (&all)[N], DWORD id, bool add) // no memory and no locks here, the others may be standing still
{
    if (!id) return nullptr;
    for (auto &c : all) { DWORD now = c.id; if (now == id) return &c; if (now) continue; if (!add) return nullptr; if (c.id.compare_exchange_strong(now, id) || now == id) return &c; } return nullptr;
}
static DWORD id_of(HANDLE t) // V Framework opens them without the right to ask for this
{
    if (DWORD id = GetThreadId(t)) return id; HANDLE h = nullptr; DWORD id = 0; const HANDLE me = GetCurrentProcess();
    if (DuplicateHandle(me, t, me, &h, THREAD_QUERY_LIMITED_INFORMATION, FALSE, 0)) { id = GetThreadId(h); CloseHandle(h); } if (!id) s_unknown++; return id;
}
static DWORD WINAPI stop(HANDLE t)
{
    const DWORD it = id_of(t), me = GetCurrentThreadId(); s_last = GetTickCount(); Count *held = nullptr;
    if (it != me) { if (Count *m = find(s_who, me, true)) m->n++; const Count *w = find(s_who, it, false); if (it && (it == s_never || (w && w->n > 0))) { s_skipped++; return 0; } if ((held = find(s_held, it, true))) held->n++; }
    ULONG was = 0; const LONG e = s_stop(t, &was); if (e >= 0) return was; if (held) held->n--; SetLastError(ERROR_ACCESS_DENIED); return (DWORD)-1;
}
static DWORD WINAPI go(HANDLE t)
{
    ULONG was = 0; const DWORD it = id_of(t); const LONG e = s_go(t, &was); s_last = GetTickCount(); if (Count *h = find(s_held, it, false)) if (h->n > 0) h->n--;
    if (Count *m = find(s_who, GetCurrentThreadId(), false)) if (m->n > 0) m->n--; if (e >= 0) return was; SetLastError(ERROR_ACCESS_DENIED); return (DWORD)-1;
}
static DWORD WINAPI watch(void *) // a stop takes milliseconds. After 3 seconds without any progress nobody will let go anymore
{
    s_never = GetCurrentThreadId(); // never stopped itself
    for (;;) {
        Sleep(500); bool busy = false; for (auto &w : s_who) busy |= w.n > 0; if (!busy || GetTickCount() - s_last < 3000) continue;
        int freed = 0; DWORD who = 0; for (auto &w : s_who) if (w.n > 0) { who = w.id; w.n = 0; }
        for (auto &h : s_held) { const int n = h.n.exchange(0); if (n <= 0) continue; if (HANDLE t = OpenThread(THREAD_SUSPEND_RESUME, FALSE, h.id)) { ULONG was = 0; for (int i = 0; i < n; i++) if (s_go(t, &was) >= 0 && was) freed++; CloseHandle(t); } }
        if (freed) put("! threads: everything stood still for 3 s, stopped by thread %lu. %d let go again", who, freed); // only now, the log may have been what they waited for
    }
}
int freeze_skipped() { return s_skipped; }
void freeze_start(int (*hook)(uint8_t *, const void *))
{
    HMODULE nt = GetModuleHandleW(L"ntdll.dll"), k = GetModuleHandleW(L"kernelbase.dll"); if (!nt || !k) return;
    s_stop = (NtFn)(void *)GetProcAddress(nt, "NtSuspendThread"); s_go = (NtFn)(void *)GetProcAddress(nt, "NtResumeThread");
    uint8_t *a = (uint8_t *)(void *)GetProcAddress(k, "SuspendThread"), *b = (uint8_t *)(void *)GetProcAddress(k, "ResumeThread");
    const bool ok = s_stop && s_go && a && b && hook(b, (const void *)go) && hook(a, (const void *)stop); put(ok ? "threads: mods can't stop each other while they start" : "! threads: mods could stop each other while they start");
    if (ok) if (HANDLE t = CreateThread(NULL, 0, watch, NULL, 0, NULL)) CloseHandle(t);
}
