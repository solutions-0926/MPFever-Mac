// A TEST DOUBLE, not Transport Fever 3: a small Windows program that answers MPFever's launcher through the session folder as the
// game with MPFever's mod does (menu_state.txt, in.log, out.log), so that tests/test_linux_server.py can start, save, crash and stop
// a dedicated server on a computer without the game. It simulates nothing: a clock that runs or stands, and a text file as savegame.
//   x86_64-w64-mingw32-g++ -O2 -static -o TransportFever3.exe fake_game.cpp -luser32
// fake_game.txt next to it: the savegame folder as Windows sees it. A file "crash" there: it closes at once, as after a crash.
// A file "refuse": the save is refused.
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <string>
using std::string;

static string dir, here, saves, who = "Host";

static string read(const string& f)
{
    string s; char b[4096]; DWORD n;
    HANDLE h = CreateFileA(f.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0, OPEN_EXISTING, 0, 0);
    if (h == INVALID_HANDLE_VALUE) return s;
    while (ReadFile(h, b, sizeof b, &n, 0) && n) s.append(b, n);
    CloseHandle(h);
    return s;
}
static void append(const string& f, const string& s)
{
    HANDLE h = CreateFileA(f.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0, OPEN_ALWAYS, 0, 0);
    DWORD n; WriteFile(h, s.data(), (DWORD)s.size(), &n, 0); CloseHandle(h);
}
static void say(const string& kind, const string& payload) { append(dir + "\\out.log", kind + "\t" + who + "\t" + payload + "\n"); }
static bool exists(const string& f) { return GetFileAttributesA(f.c_str()) != INVALID_FILE_ATTRIBUTES; }
// key=value line of a text
static string value(const string& t, const string& key)
{
    size_t i = ("\n" + t).find("\n" + key + "=");
    if (i == string::npos) return "";
    i += key.size() + 1;
    return t.substr(i, t.find_first_of("\r\n", i) - i);
}
// number of a Lua table literal, or none
static long number(const string& t, const string& key, long none)
{
    size_t i = t.find("[\"" + key + "\"]=");
    return i == string::npos ? none : atol(t.c_str() + i + key.size() + 5);
}
static string text(const string& t, const string& key)
{
    size_t i = t.find("[\"" + key + "\"]=\"");
    if (i == string::npos) return "";
    i += key.size() + 6;
    return t.substr(i, t.find('"', i) - i);
}

int main()
{
    char b[MAX_PATH]; GetModuleFileNameA(0, b, MAX_PATH);
    here = b; here = here.substr(0, here.find_last_of('\\'));
    saves = value(read(here + "\\fake_game.txt"), "saves");
    const char* d = getenv("MPFEVER_DIR");
    if (!d || saves.empty()) { puts("fake game: not started by MPFever"); return 2; }
    dir = d;
    bool window = CreateWindowA("STATIC", "fake game", WS_OVERLAPPED, 0, 0, 64, 64, 0, 0, 0, 0) != 0;
    append(here + "\\fake_game.log", string("started window=") + (window ? "1" : "0") + " args=" + GetCommandLineA()
        + " server=" + (getenv("MPFEVER_SERVER") ? getenv("MPFEVER_SERVER") : "") + " headless=" + (getenv("MPFEVER_HEADLESS") ? getenv("MPFEVER_HEADLESS") : "") + "\n");
    if (!window) return 3;   // (the game closes without an X server)

    string seq, world; size_t at = 0;
    long t = 0, pauseAt = -1, speed = 0; int saved = 0;
    for (int tick = 0; ; tick++)
    {
        Sleep(50);
        if (exists(here + "\\crash")) { DeleteFileA((here + "\\crash").c_str()); TerminateProcess(GetCurrentProcess(), 0xC0000005); }
        string menu = read(dir + "\\menu_state.txt");
        if (menu.find("end=1") != string::npos && value(menu, "load") != "" && value(menu, "loadSeq") != seq)
        {
            seq = value(menu, "loadSeq"); world = value(menu, "load");
            if (!exists(saves + "\\" + world + ".sav")) { append(here + "\\fake_game.log", "no savegame " + world + "\n"); continue; }
            who = value(read(dir + "\\identity.txt"), "name");
            append(here + "\\fake_game.log", "loaded " + world + "\n");
            t = 1000; pauseAt = -1; speed = 0;
            say("hello", "{[\"name\"]=\"" + who + "\",[\"role\"]=\"host\",[\"build\"]=\"fake\",[\"time\"]=1000}");
        }
        if (world.empty()) continue;
        string in = read(dir + "\\in.log");
        if (in.size() < at) at = 0;   // (emptied at a session's end)
        for (size_t e; (e = in.find('\n', at)) != string::npos; at = e + 1)
        {
            string line = in.substr(at, e - at), kind = line.substr(0, line.find('\t'));
            if (kind == "session") { speed = number(line, "speed", 0); pauseAt = number(line, "pauseAt", -1); }
            else if (kind == "resync_save")
            {
                char id[32]; sprintf(id, "%ld", number(line, "id", 0));
                bool ok = !exists(here + "\\refuse");
                string name = text(line, "name");
                if (ok) { DeleteFileA((saves + "\\" + name + ".sav").c_str()); char s[64]; sprintf(s, "fake savegame, save %d, time %ld\n", ++saved, t); append(saves + "\\" + name + ".sav", s); }
                say("save_done", string("{[\"id\"]=") + id + ",[\"name\"]=\"" + name + "\",[\"ok\"]=" + (ok ? "true" : "false,[\"err\"]=\"refused by the test\"") + "}");
            }
        }
        bool runs = speed > 0 && (pauseAt < 0 || t < pauseAt);
        if (runs) { t += 200 * speed; if (pauseAt >= 0 && t > pauseAt) t = pauseAt; }
        if (tick % 5 == 0) { char c[96]; sprintf(c, "{[\"t\"]=%ld,[\"sp\"]=%ld,[\"ah\"]=3}", t, runs ? speed : 0); say("clock", c); }
    }
}
