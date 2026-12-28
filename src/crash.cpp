// When the game crashes, writes where to cipher.log. Changes nothing else about it.
#include "common.h"
#include <psapi.h>
#include <tlhelp32.h>
#include <vector>
static uint8_t *s_exe; static uint32_t s_exe_size; static volatile LONG s_count;
static std::string where(uint64_t a) // "module+offset"
{
    char b[80]; if (a >= (uint64_t)s_exe && a < (uint64_t)s_exe + s_exe_size) { snprintf(b, sizeof b, "game+%llx", (unsigned long long)(a - (uint64_t)s_exe)); return b; }
    HMODULE m = 0; char n[MAX_PATH] = {}; if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)a, &m) || !m) return "";
    GetModuleFileNameA(m, n, MAX_PATH - 1); const char *s = strrchr(n, '\\'); snprintf(b, sizeof b, "%.40s+%llx", s ? s + 1 : n, (unsigned long long)(a - (uint64_t)m)); return b;
}
// If there is no first frame after a while, the start is stuck: writes where each thread is, the game's
// own first. Other modules are looked up without the loader's lock, which may be what they wait for.
volatile bool g_shown; static HANDLE s_main; static DWORD s_main_id;
static std::string place(uint64_t a)
{
    static HMODULE m[512]; DWORD n = 0; char b[90], name[80] = {}; if (!K32EnumProcessModules(GetCurrentProcess(), m, sizeof m, &n)) return "";
    for (DWORD i = 0; i < n / sizeof *m && i < 512; i++) { MODULEINFO f = {}; if (!K32GetModuleInformation(GetCurrentProcess(), m[i], &f, sizeof f) || a < (uint64_t)f.lpBaseOfDll || a >= (uint64_t)f.lpBaseOfDll + f.SizeOfImage) continue;
        if ((uint8_t *)m[i] == s_exe) strcpy(name, "game"); else K32GetModuleBaseNameA(GetCurrentProcess(), m[i], name, 60);
        snprintf(b, sizeof b, "%s+%llx", name, (unsigned long long)(a - (uint64_t)f.lpBaseOfDll)); return b; }
    return "";
}
static void tell(DWORD id, HANDLE t, int most)
{
    static uint64_t copy[700]; CONTEXT c = {}; c.ContextFlags = CONTEXT_CONTROL; size_t n = 0; if (SuspendThread(t) == (DWORD)-1) return;
    if (GetThreadContext(t, &c)) { MEMORY_BASIC_INFORMATION r; if (VirtualQuery((void *)c.Rsp, &r, sizeof r) && r.State == MEM_COMMIT) { n = ((uint64_t)r.BaseAddress + r.RegionSize - c.Rsp) / 8; if (n > 700) n = 700; memcpy(copy, (void *)c.Rsp, n * 8); } }
    ResumeThread(t); std::string l = place(c.Rip); int k = 0;
    for (size_t i = 0; i < n && k < most; i++) { MEMORY_BASIC_INFORMATION r; if (copy[i] < 0x10000 || !VirtualQuery((void *)copy[i], &r, sizeof r) || r.State != MEM_COMMIT || !(r.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))) continue; std::string p = place(copy[i]); if (!p.empty()) { l += " < " + p; k++; } }
    put("    thread %lu%s: %.1200s", id, id == s_main_id ? " (main)" : "", l.c_str());
}
static DWORD WINAPI boot_watch(void *)
{
    for (int round = 0; round < 2; round++) {
        for (int i = 0; i < 60; i++) { Sleep(500); if (g_shown) return 0; }
        put("! no first frame after %d s, this is where the game is (%d stops skipped):", 30 * (round + 1), freeze_skipped()); tell(s_main_id, s_main, 40);
        HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0); THREADENTRY32 e = {}; e.dwSize = sizeof e; std::vector<DWORD> ids; if (s != INVALID_HANDLE_VALUE) { for (BOOL ok = Thread32First(s, &e); ok; ok = Thread32Next(s, &e)) if (e.th32OwnerProcessID == GetCurrentProcessId() && e.th32ThreadID != GetCurrentThreadId() && e.th32ThreadID != s_main_id) ids.push_back(e.th32ThreadID); CloseHandle(s); }
        for (size_t i = 0; i < ids.size() && i < 60; i++) if (HANDLE t = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, ids[i])) { tell(ids[i], t, 10); CloseHandle(t); }
    }
    return 0;
}
static LONG CALLBACK on_error(EXCEPTION_POINTERS *e)
{
    EXCEPTION_RECORD *r = e->ExceptionRecord; CONTEXT *c = e->ContextRecord; DWORD k = r->ExceptionCode;
    if (k != EXCEPTION_ACCESS_VIOLATION && k != EXCEPTION_ILLEGAL_INSTRUCTION && k != EXCEPTION_INT_DIVIDE_BY_ZERO && k != EXCEPTION_PRIV_INSTRUCTION && k != 0xc0000409 && k != 0xc0000374 && k != EXCEPTION_STACK_OVERFLOW) return EXCEPTION_CONTINUE_SEARCH;
    if (k == EXCEPTION_STACK_OVERFLOW) { static volatile LONG once; if (!InterlockedExchange(&once, 1)) put("! ERROR: a thread ran out of stack"); return EXCEPTION_CONTINUE_SEARCH; }
    const uint64_t at = c->Rip; HMODULE me = 0; GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)on_error, &me);
    HMODULE in = 0; GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)at, &in);
    if (in && in != me && (uint8_t *)in != s_exe) { static volatile LONG early; static volatile LONG late; if (!g_shown && InterlockedIncrement(&early) <= 6) put("note: error %08lx in %s while starting, which may be normal", k, where(at).c_str()); else if (g_shown && InterlockedIncrement(&late) <= 20) put("note: error %08lx in %s, which may be normal", k, where(at).c_str()); if (k == 0xc0000374) put("! ERROR: the game's memory is damaged"); return EXCEPTION_CONTINUE_SEARCH; } // Windows and others test addresses this way, and expect it to fail sometimes
    if (InterlockedIncrement(&s_count) > 4) return EXCEPTION_CONTINUE_SEARCH;
    const char *how = k != EXCEPTION_ACCESS_VIOLATION || r->NumberParameters < 2 ? "" : r->ExceptionInformation[0] == 1 ? "writing" : r->ExceptionInformation[0] == 8 ? "running" : "reading"; uint64_t to = r->NumberParameters > 1 ? r->ExceptionInformation[1] : 0;
    put("! ERROR %08lx at %s (%llx) %s %llx, thread %lu", k, where(at).c_str(), (unsigned long long)at, how, (unsigned long long)to, GetCurrentThreadId());
    put("    rax %llx rbx %llx rcx %llx rdx %llx rsi %llx rdi %llx rbp %llx rsp %llx", c->Rax, c->Rbx, c->Rcx, c->Rdx, c->Rsi, c->Rdi, c->Rbp, c->Rsp);
    put("    r8 %llx r9 %llx r10 %llx r11 %llx r12 %llx r13 %llx r14 %llx r15 %llx", c->R8, c->R9, c->R10, c->R11, c->R12, c->R13, c->R14, c->R15);
    std::string l; int n = 0; NT_TIB *tib = (NT_TIB *)NtCurrentTeb(); uint64_t *p = (uint64_t *)c->Rsp, *end = (uint64_t *)tib->StackBase; // what called it: every address of code on the stack
    if (p >= (uint64_t *)tib->StackLimit) for (int i = 0; i < 1200 && p + i < end && n < 48; i++) { uint64_t v = p[i]; if (v >= (uint64_t)s_exe + 0x1000 && v < (uint64_t)s_exe + s_exe_size && ((uint8_t *)v)[-5] == 0xe8) { char b[24]; snprintf(b, sizeof b, " %llx", (unsigned long long)(v - (uint64_t)s_exe)); l += b; n++; } else if (v >= (uint64_t)s_exe + 0x1000 && v < (uint64_t)s_exe + s_exe_size && (((uint8_t *)v)[-2] == 0xff || ((uint8_t *)v)[-3] == 0xff || ((uint8_t *)v)[-6] == 0xff)) { char b[24]; snprintf(b, sizeof b, " *%llx", (unsigned long long)(v - (uint64_t)s_exe)); l += b; n++; } }
    put("    from%s", l.c_str()); return EXCEPTION_CONTINUE_SEARCH;
}
void crash_start(uint8_t *base) { s_exe = base; s_exe_size = ((IMAGE_NT_HEADERS64 *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew))->OptionalHeader.SizeOfImage; AddVectoredExceptionHandler(1, on_error);
    s_main_id = GetCurrentThreadId(); DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &s_main, 0, FALSE, DUPLICATE_SAME_ACCESS); if (HANDLE t = CreateThread(NULL, 0, boot_watch, NULL, 0, NULL)) CloseHandle(t); }
