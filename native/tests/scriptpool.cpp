// The places script_pool.cpp must know, and the ones it must leave alone: code as compilers write it, put together here. Nothing of it
// runs. NOT the game.
#include "../unix/script_pool.cpp"
#if defined(__aarch64__) || defined(__arm64__)
#include <vector>
static int g_bad, g_lines;
static void Hear(const char*) { g_lines++; }
static void Check(bool ok, const char* what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) g_bad++; }
static uint32_t Bl(int at, int to) { return 0x94000000 | ((uint32_t)(to - at) & 0x3ffffff); }
static uint32_t B(int at, int to) { return 0x14000000 | ((uint32_t)(to - at) & 0x3ffffff); }
static uint32_t Bc(int c, int at, int to) { return 0x54000000 | ((uint32_t)(to - at) & 0x7ffff) << 5 | (uint32_t)c; }
enum { NOP = 0xd503201f, RET = 0xd65f03c0, CMP7 = 0x71001c1f, CMP8 = 0x7100201f, HALF = 0x53017c00 };
static std::vector<uint32_t> t;
static void New() { t.assign(1500, NOP); g_from = t.data(); g_to = g_from + t.size(); }
static unsigned Ask(int call) { return Threads(&t[(size_t)call + 1], 14); }
int main()
{
    g_tell = Hear;
    const int F = 1400;                                  // hardware_concurrency's stub
    struct { uint32_t cmp; int cond; bool few; const char* what; } ways[] = {
        { CMP7, 12, false, "cmp #7, b.gt" }, { CMP7, 8, false, "cmp #7, b.hi" }, { CMP8, 2, false, "cmp #8, b.hs" }, { CMP8, 10, false, "cmp #8, b.ge" },
        { CMP7, 13, true, "cmp #7, b.le" }, { CMP8, 3, true, "cmp #8, b.lo" } };
    for (auto& w : ways) {
        New();
        t[500] = Bl(500, F); t[501] = w.cmp; t[502] = Bc(w.cond, 502, 560);
        int own = w.few ? 560 : 503, all = w.few ? 503 : 560;
        t[(size_t)own + 3] = Bl(own + 3, F); t[(size_t)own + 4] = HALF; t[(size_t)own + 9] = RET;
        t[(size_t)all + 5] = Bl(all + 5, F + 2); t[(size_t)all + 7] = RET;
        t[700] = Bl(700, F); t[701] = 0x2a0003f3; t[704] = RET;                 // the general pool's own question, next to it
        bool ok = Ask(500) == 2 && Ask(own + 3) == 2 && Ask(700) == 14 && Ask(all + 5) == 14;
        Check(ok, w.what);
    }
    New();                                               // kept in w19, the static's guard on the way, its slow part further down
    t[500] = Bl(500, F); t[501] = 0x2a0003f3; t[502] = CMP7 | 19 << 5; t[503] = Bc(12, 503, 560);
    t[506] = 0x36000000 | (uint32_t)(600 - 506) << 5 | 8; t[507] = RET;
    t[601] = Bl(601, F + 8); t[602] = 0x34000000 | ((uint32_t)(507 - 602) & 0x7ffff) << 5; t[603] = B(603, 650); t[651] = Bl(651, F); t[652] = HALF; t[655] = RET; t[565] = RET;
    Check(Ask(500) == 2 && Ask(651) == 2 && Ask(601) == 14, "a register between, the second question far away");
    New(); t[500] = Bl(500, F); t[501] = 0x53037c08; t[502] = 0x35000008 | (560 - 502) << 5; t[505] = Bl(505, F); t[508] = RET; t[565] = RET;
    Check(Ask(500) == 2 && Ask(505) == 2, "lsr #3, cbnz");
    New(); t[500] = Bl(500, F); t[501] = CMP7; t[502] = Bc(12, 502, 560); t[508] = RET; t[563] = Bl(563, F); t[565] = RET;
    Check(Ask(500) == 14 && Ask(563) == 14, "asked again only with many threads: left alone");
    New(); t[500] = Bl(500, F); t[501] = 0x7100101f; t[502] = Bc(12, 502, 560); t[504] = Bl(504, F); t[508] = RET; t[565] = RET;
    Check(Ask(500) == 14 && Ask(504) == 14, "compared with 4: left alone");
    New(); t[500] = Bl(500, F); t[501] = CMP7 | 5 << 5; t[502] = Bc(12, 502, 560); t[504] = Bl(504, F); t[508] = RET;
    Check(Ask(500) == 14, "another number compared: left alone");
    New(); t[0] = Bl(0, F); t[1499] = Bl(1499, F); t[1498] = Bl(1498, F);
    Check(Ask(0) == 14 && Ask(1499) == 14 && Ask(1498) == 14 && Threads(&g_bad, 9) == 9, "at the ends of the code, and outside it");
    int before = g_lines;
    g_tell = nullptr;
    Check(Ask(0) == 14 && g_lines == before && before <= 14, "not set up: the processor's number; few lines in the log");
    printf("%s\n", g_bad ? "FAILED" : "all passed");
    return g_bad != 0;
}
#else
int main() { printf("NOT RUN: ARM64 only\n"); return 0; }
#endif
