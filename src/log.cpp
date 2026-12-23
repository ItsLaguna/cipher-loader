#include "common.h"
#include <stdarg.h>
#include <deque>
std::wstring g_home;
static CRITICAL_SECTION s_cs; static HANDLE s_f = INVALID_HANDLE_VALUE; static LARGE_INTEGER s_t0, s_fr;
static std::mutex s_feed_mtx; static std::deque<std::string> s_feed;
void log_open(const std::wstring &path)
{
    InitializeCriticalSection(&s_cs); QueryPerformanceFrequency(&s_fr); QueryPerformanceCounter(&s_t0);
    s_f = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
}
static void write(const char *text)
{
    LARGE_INTEGER t; QueryPerformanceCounter(&t); char stamp[32];
    snprintf(stamp, sizeof stamp, "%10.3f ", (double)(t.QuadPart - s_t0.QuadPart) / s_fr.QuadPart);
    std::string l = stamp; l += text; l += "\r\n"; DWORD w;
    EnterCriticalSection(&s_cs); if (s_f != INVALID_HANDLE_VALUE) WriteFile(s_f, l.data(), (DWORD)l.size(), &w, 0); LeaveCriticalSection(&s_cs);
}
void put(const char *fmt, ...) { char b[1400]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a); write(b); }
void feed(const char *fmt, ...)
{
    char b[1400]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a); write(b);
    std::lock_guard<std::mutex> lk(s_feed_mtx); if (!s_feed.empty() && s_feed.back() == b) return; // the same again
    s_feed.push_back(b); if (s_feed.size() > 300) s_feed.pop_front();
}
std::vector<std::string> feed_lines() { std::lock_guard<std::mutex> lk(s_feed_mtx); return { s_feed.begin(), s_feed.end() }; }
std::string narrow(const std::wstring &w)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), 0, 0, 0, 0); std::string s(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, 0, 0); return s;
}
std::wstring wide(const std::string &s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), 0, 0); std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n); return w;
}
