// Updates (Settings > Updates). Nothing is asked unless you press "Check now" or turn on checking at the start.
//
// Cipher: the latest release of its repository on GitHub. Its msacm32.dll is only used if its checksum is in
// the release's SHA256SUMS.txt. A DLL in use can't be overwritten but it can be moved, so the running one
// goes to cipher\old (emptied at the next start) and the new one takes its place.
//
// Mods: the version on their Nexus Mods page, found through the website in their metadata or set by hand. This needs no
// account or key, only the numbers of the pages are sent. Nexus only lets its own site and approved apps
// download for you, so the new version is fetched on the mod's page.
#include "common.h"
#include <winhttp.h>
#include <thread>
#include <algorithm>
#include <time.h>
#ifndef CIPHER_GITHUB
#define CIPHER_GITHUB "https://api.github.com"
#define CIPHER_NEXUS "https://api.nexusmods.com"
#endif
#define REPO "ItsLaguna/cipher-loader"

static std::mutex s_mtx; static UpdateState s_up;
UpdateState updates_state() { std::lock_guard<std::mutex> lk(s_mtx); return s_up; }
static void say(int state, const std::string &msg) { std::lock_guard<std::mutex> lk(s_mtx); s_up.state = state; s_up.msg = msg; }

// ---- HTTPS. winhttp.dll is loaded when it is first needed ----
static int http(const std::string &url, std::string &body, const std::string *post = nullptr) // the status, or 0 without a connection
{
    body.clear(); static HMODULE m = LoadLibraryW(L"winhttp.dll"); if (!m) return 0;
#define F(n) static auto p##n = (decltype(&n))(void *)GetProcAddress(m, #n); if (!p##n) return 0
    F(WinHttpCrackUrl); F(WinHttpOpen); F(WinHttpSetTimeouts); F(WinHttpConnect); F(WinHttpOpenRequest); F(WinHttpSendRequest); F(WinHttpReceiveResponse); F(WinHttpQueryHeaders); F(WinHttpReadData); F(WinHttpCloseHandle);
#undef F
    std::wstring u = wide(url); wchar_t host[256] = {}, path[2048] = {}; URL_COMPONENTS c = {}; c.dwStructSize = sizeof c; c.lpszHostName = host; c.dwHostNameLength = 255; c.lpszUrlPath = path; c.dwUrlPathLength = 2047;
    if (!pWinHttpCrackUrl(u.c_str(), 0, 0, &c)) return 0;
    HINTERNET s = pWinHttpOpen(L"Cipher/" CIPHER_VERSION, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0); if (!s) return 0;
    pWinHttpSetTimeouts(s, 10000, 10000, 15000, 30000); int status = 0;
    HINTERNET con = pWinHttpConnect(s, host, c.nPort, 0), r = con ? pWinHttpOpenRequest(con, post ? L"POST" : L"GET", path, 0, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, c.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0) : nullptr;
    const wchar_t *h = post ? L"Content-Type: application/json\r\nAccept: application/json\r\nApplication-Name: Cipher\r\nApplication-Version: " CIPHER_VERSION "\r\n" : L"";
    if (r && pWinHttpSendRequest(r, h, (DWORD)-1, post ? (void *)post->data() : 0, post ? (DWORD)post->size() : 0, post ? (DWORD)post->size() : 0, 0) && pWinHttpReceiveResponse(r, 0)) {
        DWORD code = 0, n = sizeof code; pWinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, 0, &code, &n, 0); status = (int)code;
        std::vector<char> b(65536); for (;;) { DWORD got = 0; if (!pWinHttpReadData(r, b.data(), (DWORD)b.size(), &got)) { status = 0; break; } if (!got) break; body.append(b.data(), got); if (body.size() > 32u << 20) break; } // nothing asked for is this big
    }
    if (r) pWinHttpCloseHandle(r);
    if (con) pWinHttpCloseHandle(con);
    pWinHttpCloseHandle(s); return status;
}
static std::string sha256(const std::string &in)
{
    static const uint32_t K[64] = {
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
    uint32_t h[8] = { 0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 }; auto rr = [](uint32_t x, int n) { return x >> n | x << (32 - n); };
    std::string d = in; d += (char)0x80; while (d.size() % 64 != 56) d += (char)0; uint64_t bits = (uint64_t)in.size() * 8; for (int i = 56; i >= 0; i -= 8) d += (char)(bits >> i);
    for (size_t p = 0; p < d.size(); p += 64) {
        uint32_t w[64], v[8]; memcpy(v, h, sizeof v); for (int i = 0; i < 16; i++) { const uint8_t *q = (const uint8_t *)&d[p + i * 4]; w[i] = (uint32_t)q[0] << 24 | q[1] << 16 | q[2] << 8 | q[3]; }
        for (int i = 16; i < 64; i++) w[i] = w[i - 16] + (rr(w[i - 15], 7) ^ rr(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (rr(w[i - 2], 17) ^ rr(w[i - 2], 19) ^ w[i - 2] >> 10);
        for (int i = 0; i < 64; i++) {
            uint32_t a = v[7] + (rr(v[4], 6) ^ rr(v[4], 11) ^ rr(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[i] + w[i], b = (rr(v[0], 2) ^ rr(v[0], 13) ^ rr(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
            memmove(v + 1, v, 28); v[4] += a; v[0] = a + b;
        }
        for (int i = 0; i < 8; i++) h[i] += v[i];
    }
    char o[72]; for (int i = 0; i < 8; i++) snprintf(o + i * 8, 9, "%08x", h[i]);
    return o;
}

// ---- versions ----
// "r25", "v1.2", "1.02b": what comes before the first number doesn't count. Numbers are compared as numbers
// (a missing one is 0), then letters after them: none < b < c, but beta, alpha, rc and pre come before none.
int version_cmp(const std::string &a, const std::string &b)
{
    auto parts = [](const std::string &s) {
        std::vector<std::pair<long long, std::string>> v; size_t p = 0; while (p < s.size() && !isdigit((unsigned char)s[p])) p++;
        while (p < s.size()) {
            long long n = 0; int d = 0; while (p < s.size() && isdigit((unsigned char)s[p])) { if (d++ < 15) n = n * 10 + (s[p] - '0'); p++; }
            std::string t; while (p < s.size() && !isdigit((unsigned char)s[p])) { if (isalpha((unsigned char)s[p])) t += (char)tolower((unsigned char)s[p]); p++; }
            v.push_back({ n, t });
        }
        return v;
    };
    auto rank = [](const std::string &t) { return t.empty() ? 1 : t == "beta" || t == "alpha" || t == "rc" || t == "pre" ? 0 : 2; };
    auto x = parts(a), y = parts(b); size_t n = std::max(x.size(), y.size()); x.resize(n); y.resize(n);
    for (size_t i = 0; i < n; i++) {
        if (x[i].first != y[i].first) return x[i].first < y[i].first ? -1 : 1;
        int r = rank(x[i].second) - rank(y[i].second); if (r) return r < 0 ? -1 : 1;
        if (x[i].second != y[i].second) return x[i].second < y[i].second ? -1 : 1;
    }
    return 0;
}
int nexus_page(const std::string &site) // "https://www.nexusmods.com/metalgearsolidvtpp/mods/45/" -> 45, or 0
{
    std::string s = site; for (char &c : s) c = (char)tolower((unsigned char)c);
    size_t a = s.find("nexusmods.com/"), b = a == std::string::npos ? a : s.find("metalgearsolidvtpp/mods/", a); if (b == std::string::npos) return 0;
    int n = atoi(s.c_str() + b + 24); return n > 0 ? n : 0;
}
int mod_page(const Mod &m) { return m.page ? m.page : nexus_page(m.website); }
std::string nexus_url(int page) { return "https://www.nexusmods.com/metalgearsolidvtpp/mods/" + std::to_string(page); }

// ---- the little JSON there is to read ----
static bool json_text(const std::string &j, size_t q, std::string &out, size_t &end) // q: the opening quote
{
    out.clear(); if (q >= j.size() || j[q] != '"') return false;
    for (size_t i = q + 1; i < j.size(); i++) {
        if (j[i] == '"') { end = i + 1; return true; }
        if (j[i] != '\\') { out += j[i]; continue; }
        if (++i >= j.size()) return false;
        if (j[i] == 'u') { if (i + 4 >= j.size()) return false; wchar_t w[2] = { (wchar_t)strtoul(j.substr(i + 1, 4).c_str(), 0, 16), 0 }; out += narrow(w); i += 4; } else out += j[i] == 'n' ? '\n' : j[i] == 't' ? ' ' : j[i];
    }
    return false;
}
static size_t skip(const std::string &j, size_t p) { while (p < j.size() && strchr(" \t\r\n", j[p])) p++; return p; }
static std::string json_after(const std::string &j, const char *key, size_t from, size_t &end) // the text or number of a key
{
    size_t k = j.find("\"" + std::string(key) + "\"", from); end = std::string::npos; if (k == std::string::npos) return "";
    k = skip(j, k + strlen(key) + 2); if (k >= j.size() || j[k] != ':') return "";
    k = skip(j, k + 1); std::string t; if (json_text(j, k, t, end)) return t;
    size_t e = k; while (e < j.size() && !strchr(",}] \r\n", j[e])) e++;
    end = e; return j.substr(k, e - k);
}
struct Page { std::string version, status, name; };
static bool read_pages(const std::string &j, std::map<int, Page> &out) // {"data":{"legacyModsByDomain":{"nodes":[{"modId":45,"version":"r267","status":"published"},...]}}}
{
    size_t p = j.find("\"nodes\""); if (p == std::string::npos || (p = j.find('[', p)) == std::string::npos) return false;
    for (p++; (p = skip(j, p)) < j.size() && j[p] != ']';) {
        if (j[p] == ',') { p++; continue; }
        if (j[p] != '{') return false;
        size_t e = p + 1; for (std::string t; e < j.size() && j[e] != '}';) if (j[e] != '"') e++; else if (!json_text(j, e, t, e)) return false;
        std::string o = j.substr(p, e - p + 1); size_t x; int id = atoi(json_after(o, "modId", 0, x).c_str()); if (id > 0) out[id] = { json_after(o, "version", 0, x), json_after(o, "status", 0, x), json_after(o, "name", 0, x) };
        p = e + 1;
    }
    return p < j.size();
}

// ---- checking ----
static std::string s_installed; // the version put in place since the game started. Only used by one thread at a time
static UpdateItem check_cipher(int &status)
{
    UpdateItem it; it.what = "Cipher"; it.now = CIPHER_VERSION; std::string j; size_t e;
    status = http(CIPHER_GITHUB "/repos/" REPO "/releases/latest", j);
    if (status != 200) { it.st = status == 404 ? IT_NONE : IT_UNREACHABLE; put("updates: no release from GitHub (%d)", status); return it; }
    std::string tag = json_after(j, "tag_name", 0, e); it.next = !tag.empty() && (tag[0] == 'v' || tag[0] == 'V') ? tag.substr(1) : tag;
    if (version_cmp(it.next, CIPHER_VERSION) <= 0) return it;
    std::string sums_at; for (size_t p = 0;;) {
        std::string u = json_after(j, "browser_download_url", p, e); if (e == std::string::npos) break;
        p = e; std::string n = u.substr(u.find_last_of('/') + 1); if (n == "msacm32.dll") it.url = u; else if (n == "SHA256SUMS.txt") sums_at = u;
    }
    if (version_cmp(it.next, s_installed) <= 0) { it.st = IT_INSTALLED; return it; }
    if (it.url.empty()) return it; // a release that is still being made
    std::string sums; if (!sums_at.empty() && http(sums_at, sums) == 200) { size_t p = sums.find("msacm32.dll"), l = p == std::string::npos ? p : sums.rfind('\n', p); if (p != std::string::npos) it.sum = sums.substr(l == std::string::npos ? 0 : l + 1, 64); }
    it.st = IT_NEWER; return it;
}
static void check()
{
    say(UP_BUSY, "Checking..."); int gs = 0; UpdateItem me = check_cipher(gs); std::vector<UpdateItem> l; std::set<int> pages;
    {
        std::lock_guard<std::mutex> lk(g_mods_mtx);
        for (auto &m : g_mods) { if (m->sep || m->broken) continue; UpdateItem it; it.id = m->id; it.what = m->shown(); it.now = m->version; it.page = mod_page(*m); it.st = it.page ? IT_UNREACHABLE : IT_NOSOURCE; if (it.page) pages.insert(it.page); l.push_back(it); }
    }
    std::vector<int> ids(pages.begin(), pages.end()); std::map<int, Page> got; bool ok = true; int ns = 200;
    for (size_t i = 0; i < ids.size() && ok; i += 50) { // one question for up to 50 mods. Without a count, only 20 come back
        std::string q = "{\"query\":\"query($ids:[CompositeDomainWithIdInput!]!,$count:Int){legacyModsByDomain(ids:$ids,count:$count){nodes{modId version status name}}}\",\"variables\":{\"count\":50,\"ids\":[", j;
        for (size_t k = i; k < ids.size() && k < i + 50; k++) q += (k > i ? "," : "") + std::string("{\"gameDomain\":\"metalgearsolidvtpp\",\"modId\":") + std::to_string(ids[k]) + "}";
        q += "]}}"; ns = http(CIPHER_NEXUS "/v2/graphql", j, &q); ok = ns == 200 && read_pages(j, got); if (!ok) put("updates: Nexus Mods did not answer as expected (%d): %.300s", ns, j.c_str());
    }
    int n = 0; for (auto &it : l) {
        if (!it.page) continue;
        auto g = got.find(it.page); if (g == got.end()) { it.st = ok ? IT_GONE : IT_UNREACHABLE; continue; }
        it.next = g->second.version; std::string at = page_version(it.id), now = it.now;
        if (at[0] == '?') { at = time(nullptr) - atoll(at.c_str() + 1) < 2 * 86400 ? it.next : ""; page_version_set(it.id, at); }
        if (!at.empty() && (now.empty() || version_cmp(at, now) > 0)) now = at;
        it.title = g->second.name; it.st = g->second.status != "published" ? IT_GONE : now.empty() || it.next.empty() ? IT_UNKNOWN : version_cmp(it.next, now) > 0 ? IT_NEWER : IT_CURRENT;
        if (it.st == IT_NEWER) { n++; put("updates: %s has %s, Nexus Mods has %s", it.what.c_str(), it.now.c_str(), it.next.c_str()); }
    }
    std::string msg = !gs && !ns ? "Couldn't connect. Check your internet connection." : !ok ? "Nexus Mods didn't answer. Try again later." : me.st == IT_UNREACHABLE ? "GitHub didn't answer. Try again later." : me.st == IT_NEWER || n ? "Updates available." : "Up to date.";
    put("updates: checked, %d mod(s) with a page on Nexus Mods. %s", (int)ids.size(), msg.c_str());
    std::lock_guard<std::mutex> lk(s_mtx); s_up.cipher = me; s_up.mods = l; s_up.state = !ok || me.st == IT_UNREACHABLE ? UP_ERROR : UP_DONE; s_up.msg = msg; s_up.checked = true;
}

// ---- updating Cipher ----
// The game asks for "MSACM32.dll", in capitals, and that is also what it says is loaded. The file is always
// msacm32.dll, as in the release: on Linux the two are different files, and only one of them would be used.
static const wchar_t DLL[] = L"msacm32.dll";
static std::wstring game_folder() { return g_home.substr(0, g_home.find_last_of(L"\\/") + 1); }
static std::vector<std::wstring> copies() // every spelling of it that is there
{
    std::vector<std::wstring> v; WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW((game_folder() + L"msacm32*").c_str(), &d); if (h == INVALID_HANDLE_VALUE) return v;
    do if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !_wcsicmp(d.cFileName, DLL)) v.push_back(d.cFileName); while (FindNextFileW(h, &d));
    FindClose(h); return v;
}
static std::wstring aside() // a DLL in use can't be deleted, but it can be moved. The folder is emptied when the game starts
{
    static int n; std::wstring old = g_home + L"\\old"; CreateDirectoryW(old.c_str(), 0); return old + L"\\msacm32." + std::to_wstring(GetTickCount()) + L"_" + std::to_wstring(n++) + L".dll";
}
static std::string version_in(const std::wstring &path) // of a Cipher DLL, or "" if it isn't one
{
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0, OPEN_EXISTING, 0, 0); if (f == INVALID_HANDLE_VALUE) return "";
    std::string d; DWORD n = GetFileSize(f, 0); if (n != INVALID_FILE_SIZE && n < 64u << 20) { d.resize(n); if (!ReadFile(f, &d[0], n, &n, 0)) n = 0; d.resize(n); } CloseHandle(f);
    for (size_t p = 0; (p = d.find("Cipher ", p)) != std::string::npos;) { p += 7; size_t e = p; while (e < d.size() && (isdigit((unsigned char)d[e]) || d[e] == '.')) e++; if (e > p && isdigit((unsigned char)d[p]) && d.substr(p, e - p).find('.') != std::string::npos) return d.substr(p, e - p); }
    return "";
}
// Leaves one msacm32.dll, the newest, when there are two or its name is in capitals.
void updates_tidy()
{
    auto v = copies(); if (v.empty() || (v.size() == 1 && v[0] == DLL)) return;
    std::wstring dir = game_folder(), keep; std::string best;
    for (auto &n : v) { std::string x = version_in(dir + n); if (x.empty()) return; int c = keep.empty() ? 1 : version_cmp(x, best); if (c > 0 || (!c && n == DLL)) { keep = n; best = x; } }
    for (auto &n : v) if (n != keep && !MoveFileExW((dir + n).c_str(), aside().c_str(), 0)) { put("! updates: a second msacm32.dll could not be moved away (error %lu)", GetLastError()); return; }
    if (keep != DLL) {
        std::wstring t = aside(); if (!MoveFileExW((dir + keep).c_str(), t.c_str(), 0)) { put("! updates: msacm32.dll could not be renamed (error %lu)", GetLastError()); return; }
        if (!MoveFileExW(t.c_str(), (dir + DLL).c_str(), 0)) { put("! updates: msacm32.dll could not be renamed (error %lu)", GetLastError()); MoveFileExW(t.c_str(), (dir + keep).c_str(), 0); return; }
    }
    put("updates: %d file(s) named msacm32.dll, kept %s", (int)v.size(), best.c_str());
    if (version_cmp(best, CIPHER_VERSION)) feed("Cipher %s was in the game folder too, restart the game to use it", best.c_str());
}
static std::string install(const UpdateItem &it) // why it failed, or ""
{
    std::string d; int st = http(it.url, d); if (st != 200 || d.size() < 1024 || d[0] != 'M' || d[1] != 'Z') return "the download failed (" + std::to_string(st) + ")";
    if (it.sum.size() != 64) return "the release has no checksum for it";
    if (sha256(d) != it.sum) return "its checksum doesn't match";
    std::wstring tmp = g_home + L"\\msacm32.new", dir = game_folder(); HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); DWORD n = 0; if (f == INVALID_HANDLE_VALUE) return "it could not be saved";
    bool ok = WriteFile(f, d.data(), (DWORD)d.size(), &n, 0) && n == d.size(); CloseHandle(f); if (!ok) { DeleteFileW(tmp.c_str()); return "it could not be saved"; }
    std::vector<std::pair<std::wstring, std::wstring>> moved; auto back = [&] { for (auto &m : moved) MoveFileExW(m.second.c_str(), m.first.c_str(), 0); DeleteFileW(tmp.c_str()); };
    for (auto &c : copies()) {
        std::wstring to = aside(); if (!MoveFileExW((dir + c).c_str(), to.c_str(), 0)) { DWORD e = GetLastError(); back(); return "the current one could not be moved away (error " + std::to_string(e) + ")"; }
        moved.push_back({ dir + c, to });
    }
    if (!MoveFileExW(tmp.c_str(), (dir + DLL).c_str(), 0)) { DWORD e = GetLastError(); back(); return "it could not be put in place (error " + std::to_string(e) + ")"; }
    return "";
}
static void apply()
{
    UpdateItem it = updates_state().cipher; if (it.st != IT_NEWER) return;
    say(UP_BUSY, "Downloading Cipher " + it.next + "..."); std::string why = install(it);
    if (why.empty()) s_installed = it.next;
    if (why.empty()) feed("Cipher %s installed, restart the game to use it", it.next.c_str()); else feed("! Cipher %s was not installed: %s", it.next.c_str(), why.c_str());
    std::lock_guard<std::mutex> lk(s_mtx); s_up.cipher.st = why.empty() ? IT_INSTALLED : IT_FAILED; s_up.cipher.why = why; s_up.state = why.empty() ? UP_DONE : UP_ERROR; s_up.msg = why.empty() ? "Updated. Restart the game to use it." : "The update failed: " + why + ".";
}
static volatile LONG s_busy;
static void run(void (*f)()) { if (!InterlockedExchange(&s_busy, 1)) std::thread([f] { f(); InterlockedExchange(&s_busy, 0); }).detach(); }
void updates_check() { run(check); }
void updates_apply() { run(apply); }
