// Random numbers. The Mac and the Windows game have the same generator (minstd_rand: x*48271 mod 2^31-1), but its start values are
// made with the C++ library's hashes, and what a draw makes of its numbers is the library's too: Microsoft's in the Windows game,
// Apple's in the Mac game. The draws differ in every value, now and then in how many numbers one takes, and wholly in how a list is
// shuffled: each town, person and vehicle the simulation draws for went its own way. The Windows game is what everybody else plays:
// here the Mac game's become Microsoft's, read from the Windows game's code (build 40464). docs/NATIVE_INTEGRATION.md says how the
// places were matched.
#include "lua_hook.h"
#include "engine_code.h"
#include <stdio.h>
#include <stdlib.h>
#include <algorithm>

#if defined(__aarch64__) || defined(__arm64__)
// ---- Microsoft's draws. A state is the generator's last number g (1..2^31-2); a draw's raw number is g-1.
static const uint32_t MOD = 0x7fffffff;
static uint32_t Next(uint32_t& g) { return (g = (uint32_t)((uint64_t)g * 48271 % MOD)) - 1; }
static uint32_t Before(uint32_t g) { return (uint32_t)((uint64_t)g * 1899818559 % MOD); }      // 48271 * 1899818559 = 1 mod 2^31-1
// uniform_real_distribution<float>: 2^24 values of 127 numbers each, the rest is drawn again
static const uint32_t FLOAT_MAX = 0x7effffff;
static uint32_t Accept(uint32_t& g) { while (g - 1 > FLOAT_MAX) Next(g); return g - 1; }
static float Turn(uint32_t raw) { return (float)(raw / 127) * 0x1p-24f; }
// uniform_real_distribution<double>: 2^53 values of 511 pairs each
static double Wide(uint32_t& g)
{
    for (;;) {
        uint64_t low = Next(g), v = low + (uint64_t)Next(g) * (MOD - 1);
        if (v >> 53 < 511) return (double)(v / 511) * 0x1p-53;
    }
}
static uint32_t Bits(uint32_t& g) { uint32_t r; do r = Next(g); while (r > 0x3fffffff); return r; }
// uniform_int_distribution: `values` of them (0: all there are of T). Microsoft's draws even where there is one value only.
template <class T, class Twice> static T Whole(uint32_t& g, T values)
{
    T mask = 0;
    int bits = 0;
    do { mask = (T)(mask << 30 | 0x3fffffff); bits += 30; } while (mask < (T)(values - 1));
    if (bits > (int)sizeof(T) * 8) bits = (int)sizeof(T) * 8;
    auto raw = [&] { T r = 0; for (int i = 0; i < bits; i += 30) r = (T)(r << 30 | Bits(g)); return r; };
    if (!values) return raw();
    Twice p = (Twice)raw() * values;
    if ((T)(p & mask) < values) {
        T least = (T)((T)(mask - values + 1) % values);
        while ((T)(p & mask) < least) p = (Twice)raw() * values;
    }
    return (T)(p >> bits);
}
// std::shuffle: from the second element on, each changes places with one up to itself
static uint64_t Below(uint32_t& g, uint64_t n)
{
    for (;;) {
        uint64_t r = 0, mask = 0;
        do { r = r << 30 | Bits(g); mask = mask << 30 | 0x3fffffff; } while (mask < n - 1);
        if (r / n < mask / n || mask % n == n - 1) return r % n;
    }
}
static void Shuffle(uint8_t* first, uint8_t* end, size_t size, uint32_t& g)
{
    uint8_t t[64];
    size_t n = (size_t)(end - first) / size;
    for (size_t i = 1; i < n; i++) {
        size_t k = (size_t)Below(g, i + 1);
        if (k == i) continue;
        memcpy(t, first + i * size, size); memcpy(first + i * size, first + k * size, size); memcpy(first + k * size, t, size);
    }
}

// ---- The animals' generator. Where the game asks for std::default_random_engine, Microsoft's library has mt19937 and Apple's
// minstd_rand. AnimalMoveSystem draws from one (the draws: its KEEP and TURN, the two PAIRs, DrawInt); which corner of the map an animal
// walks into makes and frees nodes of the octree, which are entities: with other numbers every later entity got another id. The
// generator is kept here, one a thread, for the state at one address; a number no one else is likely to have marks that state.
struct Mt {
    uint32_t* of; uint32_t i, s[624];
    void Start(uint32_t seed) { s[0] = seed; for (uint32_t k = 1; k < 624; k++) s[k] = (s[k - 1] ^ s[k - 1] >> 30) * 0x6c078965 + k; i = 624; }
    uint32_t Next()
    {
        if (i == 624) {
            for (uint32_t k = 0; k < 624; k++) { uint32_t y = (s[k] & 0x80000000) | (s[(k + 1) % 624] & 0x7fffffff); s[k] = s[(k + 397) % 624] ^ y >> 1 ^ (y & 1 ? 0x9908b0df : 0); }
            i = 0;
        }
        uint32_t y = s[i++];
        y ^= y >> 11; y ^= y << 7 & 0x9d2c5680; y ^= y << 15 & 0xefc60000;
        return y ^ y >> 18;
    }
    uint32_t Whole(uint32_t values)
    {
        if (!values) return Next();
        uint64_t p = (uint64_t)Next() * values;
        if ((uint32_t)p < values) { uint32_t least = (0u - values) % values; while ((uint32_t)p < least) p = (uint64_t)Next() * values; }
        return (uint32_t)(p >> 32);
    }
    float Float() { return (float)(Next() >> 8) * 0x1p-24f; }
};
static const uint32_t MARK = 0x4d6f7773;
static __thread Mt t_mt;
static Mt* MtOf(uint32_t* g, uint32_t value) { return value == MARK && t_mt.of == g ? &t_mt : nullptr; }

// ---- Whole functions of the game replaced; they are called as before.
struct Range { int32_t from, to; };
static int32_t DrawInt(void*, uint32_t* g, const Range* r)
{
    uint32_t values = (uint32_t)r->to - (uint32_t)r->from + 1;
    Mt* m = MtOf(g, *g);
    return (int32_t)((uint32_t)r->from + (m ? m->Whole(values) : Whole<uint32_t, uint64_t>(*g, values)));
}
static uint64_t DrawLong(uint32_t* g, uint64_t from, uint64_t to) { return from + Whole<uint64_t, unsigned __int128>(*g, to - from + 1); }
extern "C" double mpf_log(double);                            // as the Windows module gives the Windows game
// normal_distribution<double>: {mean, sigma, the second value kept, is there one}
struct Normal { double mean, sigma, kept; uint8_t has; };
static double DrawNormal(Normal* d, uint32_t* g, double mean, double sigma)
{
    double v;
    if (d->has) { v = d->kept; d->has = 0; }
    else {
        double a, b, s;
        do {
            a = __builtin_fma(Wide(*g), 2, -1);
            b = __builtin_fma(Wide(*g), 2, -1);
            s = __builtin_fma(a, a, b * b);
        } while (!(s < 1 && a != 0 && b != 0));
        double f = __builtin_sqrt(-2 * mpf_log(s) / s);
        d->kept = f * b; d->has = 1;
        v = f * a;
    }
    return __builtin_fma(v, sigma, mean);
}
// ---- Start values. The game makes them of numbers (which draw it is, the simulation's step, whose draw it is) with hash_combine over
// std::hash: Microsoft's is FNV-1a over the number's bytes, Apple's the number itself. The rest is the game's own, 64 bits wide,
// and the generator takes the lower 32.
static const uint64_t GOLD = 0x9e3779b9;
static uint64_t Hash(uint32_t v, int bytes = 4) { uint64_t h = 0xcbf29ce484222325; for (int i = 0; i < bytes; i++) h = (h ^ (v >> 8 * i & 255)) * 0x100000001b3; return h; }
static uint64_t More(uint64_t s) { return GOLD + (s << 6) + (s >> 2); }
static uint64_t Combine(uint64_t s, uint32_t v) { return s ^ (Hash(v) + More(s)); }
static uint64_t Rate(uint32_t seed, uint32_t which) { return Combine(Combine(0, seed), which); }
static uint64_t RateOf(uint32_t seed, uint32_t id, uint32_t index) { uint64_t s = Rate(seed, id); return s ^ (Hash(index, 2) + More(s)); }
static uint32_t Seed2(uint32_t a, uint32_t b) { return (uint32_t)Combine(Combine(0, a), b); }
static uint32_t Seed3(uint32_t a, uint32_t b, uint32_t c) { return (uint32_t)Combine(Combine(Combine(0, a), b), c); }
static uint32_t FloatHash(uint32_t bits) { return (uint32_t)Hash(bits << 1 ? bits : 0); }                                            // -0 is 0
static uint32_t State(uint32_t seed) { seed %= MOD; return seed ? seed : 1; }                                                        // minstd_rand's of a start value

struct Whole1 { uint32_t at, size, sum; void* to; const char* what; };
static const Whole1 WHOLE[] = {                                // they leave room for the ways to our code (ROOM)
    { 0x40a9fc, 916, 0xb7089243, (void*)&DrawInt, "uniform_int_distribution<int>" },
    { 0xfa5a54, 756, 0xf3286182, (void*)&DrawLong, "uniform_int_distribution<unsigned long>" },
    { 0xa9dc14, 404, 0x13b8d649, (void*)&DrawNormal, "normal_distribution<double>" },
    { 0xde9804, 308, 0x047ee1cb, nullptr, "the loop of the shuffle at de9800 (MIX_A), which nothing else enters" },
};

// ---- The other draws are part of the functions that need them. One instruction of each is replaced, a branch to our code:
enum Kind : uint8_t {
    DRAW,   // ucvtf s<to>,w<raw>,#31, the float made: the number is drawn again where Microsoft's library does
    KEEP,   // str w<state>,[..], where the float is made in one of two ways the code goes on only: drawn again here ...
    TURN,   // ... and made there
    WIDE,   // fdiv d<to>,.., the last step of a double of two numbers
    PAIR,   // fmul v<to>.2s,.., two floats at once
    LANES,  // the first instruction of a std::shuffle: LandVehicleMoveSystem's (sorted first), TransportVehicleSystem's three
    MIX_A, MIX_B, MIX_C,
    MIX,    // four more shuffles, taken at "sub x<last>,x<end>,#<size of one>"; x<raw> the first. MIX_AT: the seed's address is there
    MIX_AT,
    // no draws, but lists kept in the ids' order as the Windows module keeps them, whichever order this game learnt of them in:
    WAITING,    // str x0,[sp,#144]: the vehicles at a stop
    PLACES,     // movi v0.2d,#0: the places a person may go to, {first, end} at [sp+88]
    ROAD,       // str x<raw>,[x<base>,#16]: a road's entry was added, 20 bytes each, {first, end} at [x<base>+8]
    // two numbers drawn one after the other: str w<state>,[..], the first in w<raw>; the floats are made later (TURN)
    KEEP_2,
    // Draws that are arguments of one call: the Mac makes them from the first to the last, Windows from the last to the first. Of two
    // floats each gets the other's number: as DRAW, but ...
    SWAP_1, // ... the first place gets the second number ...
    SWAP_2, // ... and the second the first
    CELL,   // bl, the first of two whole numbers, x (to [sp+off]) and y: y first
    EDGE,   // bl, a place on one of a building's edges: a whole number, which edge, and a float, where on it: the float first
    // start values, made of hashes (see Hash): the last "eor" or "add" of one, w<to> the value before the generator's own modulo
    SEED_K,     // of (off, a): w<raw> = a + More(off + GOLD)
    SEED_2,     // of (a, b): x<raw> = a + GOLD, w<state> = b + More(x<raw>)
    SEED_3,     // of (off, a, b): x<raw> = (a + More(off + GOLD)) ^ (off + GOLD), w<state> = b + More(x<raw>)
    SEED_TOWN,  // of (a, b, c): as SEED_3, a + GOLD in memory
    SEED_RATE,  // of (a, on), all 64 bits, for a number modulo 10000: x<raw> = a + GOLD
    SEED_PAIR,  // the same of (a, the id and the 16 bits behind it x1 points to), a at [x0+8]
    SEED_MT,    // str: of (a, on the step), x19 and [x1+40]: the animals' generator
    SEED_1,     // str: of w<raw> alone, the generator's state itself
    SEED_XY,    // of two floats, s<raw> and s<state> (-1: in memory), and a number (on)
};
static bool IsSeed(Kind k) { return k >= SEED_K; }
struct Site { uint32_t at, is; Kind kind; int8_t raw, to, state, base; int16_t off; uint32_t on; };      // the state's register and place in memory, -1 none, base 31 sp; on: where the code goes on, 0 the next
static const Site SITES[] = {
    { 0xa84e10, 0x1e038500, DRAW, 8, 0, -1, 10, 0, 0 }, { 0xa8d8e8, 0x1e038501, DRAW, 8, 1, 9, -1, 0, 0 }, { 0xa9ca44, 0x1e038580, DRAW, 12, 0, 11, -1, 0, 0 },
    { 0xab58b8, 0x1e038500, DRAW, 8, 0, -1, -1, 0, 0 }, { 0xad5124, 0x1e038520, DRAW, 9, 0, 8, 29, -252, 0 }, { 0xad51b8, 0x1e038500, DRAW, 8, 0, -1, 29, -252, 0 },
    { 0xae34d8, 0x1e038561, DRAW, 11, 1, 9, -1, 0, 0 }, { 0xae3520, 0x1e038524, DRAW, 9, 4, -1, 31, 412, 0 }, { 0xae3720, 0x1e038540, SWAP_1, 10, 0, 8, -1, 0, 0 },
    { 0xae3758, 0x1e038500, SWAP_2, 8, 0, -1, 31, 412, 0 }, { 0xaf0e1c, 0x1e038520, DRAW, 9, 0, 8, -1, 0, 0 }, { 0xaf1098, 0x1e038520, DRAW, 9, 0, 8, -1, 0, 0 },
    { 0xaf16d0, 0x1e038520, DRAW, 9, 0, 8, -1, 0, 0 }, { 0xaf1bb0, 0x1e038520, DRAW, 9, 0, 8, -1, 0, 0 }, { 0xb10ee8, 0x1e038540, DRAW, 10, 0, 8, -1, 0, 0 },
    { 0xb10f28, 0x1e038501, DRAW, 8, 1, -1, -1, 0, 0 }, { 0xb26120, 0x1e038502, DRAW, 8, 2, -1, 31, 372, 0 }, { 0xb27930, 0x1e038500, DRAW, 8, 0, -1, 31, 372, 0 },
    { 0xb81854, 0x1e038500, DRAW, 8, 0, -1, 21, 376, 0 }, { 0xbc0fd4, 0x1e038500, DRAW, 8, 0, -1, 31, 116, 0 }, { 0xbc13b8, 0x1e038500, DRAW, 8, 0, -1, 31, 116, 0 },
    { 0xca1b38, 0xb9006fe8, KEEP, -1, -1, 8, 31, 108, 0 }, { 0xca1b5c, 0x1e038501, TURN, 8, 1, -1, -1, 0, 0 }, { 0xd4f5a8, 0x1e621821, WIDE, -1, 1, -1, 31, 208, 0 },
    { 0xd4fa04, 0x1e621821, WIDE, -1, 1, 20, -1, 0, 0 }, { 0xd7212c, 0x1e038500, DRAW, 8, 0, -1, -1, 0, 0 }, { 0xd721a8, 0x1e038500, DRAW, 8, 0, -1, -1, 0, 0 },
    { 0xd754d8, 0x97da5549, EDGE, -1, -1, -1, -1, 0, 0xd75524 }, { 0xd75534, 0x1e038500, TURN, 8, 0, -1, -1, 0, 0 }, { 0xd75df0, 0x1e038500, DRAW, 8, 0, -1, 22, 0, 0 },
    { 0xd76efc, 0x1e038500, DRAW, 8, 0, -1, 31, 396, 0 }, { 0xd77388, 0x1e038500, DRAW, 8, 0, -1, 31, 396, 0 }, { 0xd77e08, 0x1e038500, DRAW, 8, 0, -1, 31, 396, 0 },
    { 0xd78b9c, 0xb9000374, KEEP, -1, -1, 20, 27, 0, 0 }, { 0xd78d40, 0x1e038501, TURN, 8, 1, -1, -1, 0, 0 }, { 0xd79c5c, 0x1e038500, DRAW, 8, 0, -1, 31, 116, 0 },
    { 0xd7a494, 0x1e038500, DRAW, 8, 0, -1, 31, 116, 0 }, { 0xd7ab64, 0x1e038500, DRAW, 8, 0, -1, 31, 116, 0 }, { 0xd80e20, 0x1e038502, DRAW, 8, 2, -1, 11, 0, 0 },
    { 0xd83f04, 0x1e038502, DRAW, 8, 2, -1, 19, 0, 0 }, { 0xd85fb0, 0x1e038500, DRAW, 8, 0, -1, 29, -196, 0 }, { 0xd864a4, 0x1e038500, DRAW, 8, 0, -1, 29, -196, 0 },
    { 0xd86758, 0x1e038502, DRAW, 8, 2, -1, 29, -196, 0 }, { 0xd869a0, 0x1e038502, DRAW, 8, 2, -1, 29, -196, 0 }, { 0xd86c6c, 0x1e038500, DRAW, 8, 0, 19, 29, -196, 0 },
    { 0xd936d0, 0x1e038500, DRAW, 8, 0, -1, 31, 156, 0 }, { 0xe1c158, 0x2e23dc42, PAIR, -1, 2, -1, 0, 0, 0 }, { 0xe1c2ec, 0x2e21dc00, PAIR, -1, 0, -1, 20, 0, 0 },
    { 0xe1f2f8, 0x1e038540, DRAW, 10, 0, 9, -1, 0, 0 }, { 0xe1f340, 0x1e038503, DRAW, 8, 3, -1, -1, 0, 0 }, { 0xe35670, 0x1e038500, DRAW, 8, 0, -1, 31, 12, 0 },
    { 0xf5b718, 0x1e038520, DRAW, 9, 0, 8, -1, 0, 0 }, { 0xf5b748, 0x1e038501, DRAW, 8, 1, 19, -1, 0, 0 }, { 0xf5b78c, 0x1e038520, DRAW, 9, 0, 8, -1, 0, 0 },
    { 0xf5b7b8, 0x1e038501, DRAW, 8, 1, 23, -1, 0, 0 }, { 0xf5ba48, 0x1e038500, DRAW, 8, 0, -1, -1, 0, 0 }, { 0xf926d8, 0x1e038500, DRAW, 8, 0, -1, 31, 164, 0 },
    { 0xfa2228, 0xb900028b, KEEP, -1, -1, 11, 20, 0, 0 }, { 0xfa2238, 0x1e038560, TURN, 11, 0, -1, -1, 0, 0 }, { 0xfa45e0, 0x1e038522, DRAW, 9, 2, -1, 1, 0, 0 },
    { 0xfe6490, 0x1e038520, DRAW, 9, 0, 8, -1, 0, 0 }, { 0xfe64bc, 0x1e038501, DRAW, 8, 1, -1, 31, 88, 0 }, { 0x39cfe4c, 0x1e038500, DRAW, 8, 0, -1, 11, 0, 0 },
    { 0x39d0684, 0x1e038500, DRAW, 8, 0, -1, 11, 0, 0 }, { 0x3ae22b8, 0x1e038501, DRAW, 8, 1, -1, -1, 0, 0 }, { 0x4cc683c, 0x1e038502, DRAW, 8, 2, -1, 0, 0, 0 },
    { 0xcd4ce4, 0xd10006b6, LANES, -1, -1, -1, 31, 208, 0xcd4d34 }, { 0xde9800, 0xd343fd08, MIX_A, -1, -1, -1, 31, 180, 0xde9938 },
    { 0xde9b1c, 0xd1000516, MIX_B, -1, -1, -1, 31, 180, 0xde9b6c }, { 0xde9d34, 0xd1000516, MIX_C, -1, -1, -1, 31, 180, 0xde9d84 },
    { 0x782ac8, 0xd1006136, MIX, 21, -1, -1, 20, 2592, 0x782b48 }, { 0xa803f0, 0xd1002138, MIX, 23, -1, -1, 31, 76, 0xa803bc },
    { 0xa91f14, 0xd10082f8, MIX, 22, -1, -1, 21, 0, 0xa91f9c }, { 0xa92dec, 0xd1001159, MIX_AT, 21, -1, -1, 31, 48, 0xa92e54 },
    { 0xd4f198, 0xf9004be0, WAITING, -1, -1, -1, -1, 0, 0 }, { 0xa89ec8, 0x6f00e400, PLACES, -1, -1, -1, -1, 0, 0 },
    { 0x39a3c1c, 0xf9000b14, ROAD, 20, -1, -1, 24, 16, 0 }, { 0x39a40f8, 0xf9000b54, ROAD, 20, -1, -1, 26, 16, 0 },
    { 0x39a4138, 0xf9000b33, ROAD, 19, -1, -1, 25, 16, 0 }, { 0x39a42d0, 0xf9000b33, ROAD, 19, -1, -1, 25, 16, 0 },
    { 0x39a4314, 0xf9000b13, ROAD, 19, -1, -1, 24, 16, 0 }, { 0x39a44a4, 0xf9000b13, ROAD, 19, -1, -1, 24, 16, 0 },
    // the start values
    { 0xd71c70, 0x4a080128, SEED_3, 8, 8, 9, -1, 10, 0 }, { 0xd6ffc8, 0x4a080128, SEED_3, 8, 8, 9, -1, 10, 0 }, { 0xd72c20, 0x4a080128, SEED_3, 8, 8, 9, -1, 1, 0 },
    { 0xd75fb4, 0x4a080128, SEED_3, 8, 8, 9, -1, 2, 0 }, { 0xd87f38, 0x4a080128, SEED_3, 8, 8, 9, -1, 5, 0 }, { 0xd884cc, 0x4a080128, SEED_3, 8, 8, 9, -1, 6, 0 },
    { 0xd9331c, 0x4a080128, SEED_3, 8, 8, 9, -1, 7, 0 }, { 0xd94f88, 0x4a080128, SEED_3, 8, 8, 9, -1, 8, 0 }, { 0xd85794, 0x4a080128, SEED_3, 8, 8, 9, -1, 9, 0 },
    { 0xd4dc70, 0x4a0a0108, SEED_K, 8, 8, -1, -1, 13, 0 }, { 0xd76914, 0x4a0a0108, SEED_K, 8, 8, -1, -1, 3, 0 }, { 0xd79984, 0x4a0a0108, SEED_K, 8, 8, -1, -1, 4, 0 },
    { 0xd7b35c, 0x4a0a0108, SEED_K, 8, 8, -1, -1, 4, 0 }, { 0xbbf310, 0x4a0a0108, SEED_K, 8, 8, -1, -1, 21, 0 }, { 0xa8cefc, 0x4a090108, SEED_2, 9, 8, 8, -1, 0, 0 },
    { 0xa7843c, 0x4a080128, SEED_2, 8, 8, 9, -1, 0, 0 }, { 0xf92544, 0x4a080128, SEED_2, 8, 8, 9, -1, 0, 0 }, { 0xad4f58, 0x4a080128, SEED_TOWN, 8, 8, 9, 31, 48, 0 },
    // whose way or destination it is: the person and how often their id was given away; then how they weigh a walk, the roads and a line
    { 0xd7b6e0, 0x4a08013c, SEED_2, 8, 28, 9, -1, 0, 0 }, { 0xa78578, 0xca080136, SEED_2, 8, 22, 9, -1, 0, 0 },
    { 0xa78740, 0xca160108, SEED_RATE, 22, 8, -1, -1, 0, 436436 }, { 0xa78a88, 0xca080128, SEED_RATE, 8, 8, -1, -1, 0, 436436 },
    { 0xa78814, 0xca080128, SEED_RATE, 8, 8, -1, -1, 0, 12364532 }, { 0xa78c38, 0xca160108, SEED_RATE, 22, 8, -1, -1, 0, 12364532 },
    // ... and the same weights where the travel times to the places are compared (two functions each calls through a table)
    { 0xa8b3dc, 0xca080128, SEED_RATE, 8, 8, -1, -1, 0, 436436 }, { 0xa8c874, 0xca090149, SEED_RATE, 9, 9, -1, -1, 0, 12364532 },
    { 0xa79640, 0xca090108, SEED_PAIR, -1, 8, -1, -1, 0, 0 }, { 0xa8c038, 0xca090108, SEED_PAIR, -1, 8, -1, -1, 0, 0 },
    { 0xca182c, 0xb9006fe8, SEED_MT, -1, -1, -1, 31, 108, 0 },                               // the animals
    { 0xbb5760, 0x4a080128, SEED_2, 8, 8, 9, -1, 0, 0 }, { 0x390af58, 0x4a080128, SEED_2, 8, 8, 9, -1, 0, 0 },   // a building made by a command, by a script
    { 0xfe6128, 0xb9005be8, SEED_1, 27, -1, -1, 31, 88, 0 }, { 0x4ec3dc, 0x1b0a2d2a, SEED_XY, 2, 10, 0, -1, 0, 0x44572176 }, { 0x4ec478, 0x1b092388, SEED_XY, 11, 8, 0, -1, 0, 0xfd6ea13c },
    { 0x4ec510, 0x0b0a012a, SEED_XY, 11, 10, 0, -1, 0, 0x0c1c011e }, { 0x4ec58c, 0x0b080128, SEED_XY, 11, 8, -1, 29, -176, 0x457b8794 },
    // trees
    { 0x4ec454, 0x1e038544, DRAW, 10, 4, -1, -1, 0, 0 }, { 0x4ec4c8, 0x1e038502, DRAW, 8, 2, -1, -1, 0, 0 }, { 0x4ec56c, 0x1e038503, DRAW, 8, 3, -1, -1, 0, 0 },
    { 0x4ec5dc, 0x1e038503, DRAW, 8, 3, -1, -1, 0, 0 }, { 0x4d1394, 0x1e038520, SWAP_1, 9, 0, 8, -1, 0, 0 }, { 0x4d13dc, 0x1e038503, SWAP_2, 8, 3, -1, 27, 0, 0 },
    { 0x4de558, 0x97fcb129, CELL, -1, -1, -1, 31, 192, 0x4de570 },
    { 0x4df4fc, 0x1e038522, SWAP_1, 9, 2, 8, -1, 0, 0 }, { 0x4df538, 0x1e038503, SWAP_2, 8, 3, -1, 31, 276, 0 }, { 0x4df950, 0xb90117f6, KEEP_2, 21, -1, 22, 31, 276, 0 },
    { 0x4df9d8, 0x1e038540, DRAW, 10, 0, -1, 31, 276, 0 }, { 0x4dfd44, 0x1e038500, TURN, 8, 0, -1, -1, 0, 0 }, { 0x4dfd60, 0x1e038501, TURN, 8, 1, -1, -1, 0, 0 },
    { 0x4f2f4c, 0x1e038500, DRAW, 8, 0, -1, 1, 0, 0 }, { 0x4f30e8, 0xb9000154, KEEP, -1, -1, 20, 10, 0, 0 }, { 0x4f3154, 0x1e038500, TURN, 8, 0, -1, -1, 0, 0 },
};
static const size_t COUNT = sizeof(SITES) / sizeof(*SITES);
// where the code goes on: after a shuffle behind its loop
static uint32_t After(const Site& s)
{
    return s.on && !IsSeed(s.kind) ? s.on : s.at + 4;
}
// A branch reaches 128 MB, our library may be farther: the ways lie in the three functions no longer used, behind the jump at their
// start, and in the loop of a shuffle that is ours now. At ROOM[0] first the way to our library (four words), then for each place four: the two registers a call needs are put
// away below the function's own 128 bytes, the call, the registers back, the branch back.
static const struct { uint32_t at, ways; } ROOM[] = { { 0x40a9fc + 32, (916 - 32) / 16 }, { 0xfa5a54 + 16, (756 - 16) / 16 }, { 0xa9dc14 + 16, (404 - 16) / 16 }, { 0xde9804, 308 / 16 } };
static const uint32_t OUT = 0x40a9fc + 16;
static_assert(COUNT <= (916 - 32) / 16 + (756 - 16) / 16 + (404 - 16) / 16 + 308 / 16, "a way for every place");
static uint32_t WayAt(size_t i) { size_t k = 0; while (i >= ROOM[k].ways) i -= ROOM[k++].ways; return ROOM[k].at + (uint32_t)i * 16; }
static size_t PlaceOf(uint32_t way) { size_t k = 0, i = 0; while (way < ROOM[k].at || way >= ROOM[k].at + ROOM[k].ways * 16) i += ROOM[k++].ways; return i + (way - ROOM[k].at) / 16; }
static uint32_t Branch(uint32_t from, uint32_t to, uint32_t op) { return op | (((uint32_t)(to - from) >> 2) & 0x3ffffff); }
static const uint8_t* g_code;

// The vehicles that want track: {the record's index, how urgent}, sorted by their vehicle's id before the shuffle, as the Windows
// module does (the list's own order is the order the vehicles were made known to this game in)
struct Wants { int32_t index; float weight; };
static void SortWants(Wants* a, Wants* b, uint64_t system)
{
    const uint8_t* records = At<const uint8_t*>(At<uint64_t>(system, 8));
    auto id = [&](const Wants& w) { int32_t v; memcpy(&v, records + (int64_t)w.index * 20, 4); return v; };
    for (size_t gap = (size_t)(b - a) / 2, n = (size_t)(b - a); gap; gap /= 2)                  // no memory needed
        for (size_t i = gap; i < n; i++) {
            Wants w = a[i];
            int32_t at = id(w);
            size_t k = i;
            for (; k >= gap && id(a[k - gap]) > at; k -= gap) a[k] = a[k - gap];
            a[k] = w;
        }
}
// The other lists: ids, or records that start with one. Out of order only by what was just added
template <size_t WORDS> static void SortIds(uint64_t first, uint64_t end)
{
    struct One { int32_t w[WORDS]; };
    One *a = (One*)(uintptr_t)first, *b = (One*)(uintptr_t)end;
    if (WORDS == 1) { std::sort((int32_t*)a, (int32_t*)b); return; }
    for (One* i = a; i != b; i++) {                            // two entries of one id stay as they are; no memory needed
        One w = *i, *k = i;
        for (; k != a && k[-1].w[0] > w.w[0]; k--) *k = k[-1];
        *k = w;
    }
}
static bool g_order, g_roads, g_seeds;

extern "C" __attribute__((visibility("hidden"), used)) void mpfever_draw_do(Regs* r)
{
    const Site& s = SITES[PlaceOf((uint32_t)(r->x[30] - 8 - (uint64_t)(uintptr_t)g_code))];
    uint64_t sp = (uint64_t)(uintptr_t)StackOf(r) + 160;
    uint32_t* kept = s.base < 0 ? nullptr : &At<uint32_t>(s.base == 31 ? sp : r->x[s.base], (uint64_t)(int64_t)s.off);
    auto put = [&](const void* v, size_t n) { memset(r->q[s.to], 0, 16); memcpy(r->q[s.to], v, n); };
    switch (s.kind) {
    case DRAW: {
        uint32_t g = (uint32_t)r->x[s.raw] + 1, was = g;
        float f = Turn(Accept(g));
        put(&f, 4);
        if (g == was) return;
        r->x[s.raw] = g - 1;
        if (s.state >= 0) r->x[s.state] = g;
        if (kept) *kept = g;
        return;
    }
    case SWAP_1: case SWAP_2: {
        uint32_t g = (uint32_t)r->x[s.raw] + 1, other = s.kind == SWAP_2 ? Before(g) : 0;      // the draw before ended there
        Accept(g);
        r->x[s.raw] = g - 1;
        if (s.state >= 0) r->x[s.state] = g;
        if (kept) *kept = g;
        if (s.kind == SWAP_1) { Next(g); other = Accept(g) + 1; }
        float f = Turn(other - 1);
        put(&f, 4);
        return;
    }
    case CELL: {
        uint32_t* g = (uint32_t*)(uintptr_t)r->x[1];
        r->x[0] = (uint32_t)DrawInt(nullptr, g, &At<Range>(sp, 0x338));
        *kept = (uint32_t)DrawInt(nullptr, g, (const Range*)(uintptr_t)r->x[2]);
        return;
    }
    case EDGE: {                                               // goes on behind the Mac's own float, with its number in w25
        uint32_t* g = (uint32_t*)(uintptr_t)r->x[1];
        Next(*g); Accept(*g); r->x[25] = *g;
        r->x[0] = (uint32_t)DrawInt(nullptr, g, (const Range*)(uintptr_t)r->x[2]);
        r->x[23] = At<uint64_t>(At<uint64_t>(sp, 216), r->x[0] * 8);
        return;
    }
    case KEEP: if (Mt* m = MtOf(kept, *kept)) { r->x[s.state] = (m->Next() >> 8) * 127 + 1; return; } else { uint32_t g = (uint32_t)r->x[s.state]; Accept(g); r->x[s.state] = g; *kept = g; return; }
    case KEEP_2: {
        uint32_t g = (uint32_t)r->x[s.raw];
        Accept(g); r->x[s.raw] = g;
        Next(g); Accept(g); r->x[s.state] = *kept = g;
        return;
    }
    case SEED_K: r->x[s.to] = Seed2((uint32_t)s.off, (uint32_t)(r->x[s.raw] - More((uint32_t)s.off + GOLD))); return;
    case SEED_2: { uint64_t a = r->x[s.raw]; r->x[s.to] = Seed2((uint32_t)(a - GOLD), (uint32_t)(r->x[s.state] - More(a))); return; }
    case SEED_RATE: r->x[s.to] = Rate((uint32_t)(r->x[s.raw] - GOLD), s.on); return;
    case SEED_PAIR: r->x[s.to] = RateOf(At<uint32_t>(r->x[0], 8), At<uint32_t>(r->x[1]), At<uint16_t>(r->x[1], 4)); return;
    case SEED_MT: t_mt.of = kept; t_mt.Start(Seed2((uint32_t)r->x[19], At<uint32_t>(r->x[1], 40))); *kept = MARK; return;
    case SEED_3: case SEED_TOWN: {
        uint64_t a = s.kind == SEED_3 ? (uint64_t)s.off + GOLD : At<uint64_t>((uint64_t)(uintptr_t)kept), b = r->x[s.raw];
        r->x[s.to] = Seed3((uint32_t)(a - GOLD), (uint32_t)((b ^ a) - More(a)), (uint32_t)(r->x[s.state] - More(b)));
        return;
    }
    case SEED_1: *kept = State((uint32_t)Hash((uint32_t)r->x[s.raw])); return;
    case SEED_XY: {
        uint32_t x, y;
        memcpy(&x, r->q[s.raw], 4);
        if (s.state < 0) y = *kept; else memcpy(&y, r->q[s.state], 4);
        r->x[s.to] = (FloatHash(x) + 7) * (FloatHash(y) + 11) + s.on;
        return;
    }
    case TURN: { float f = Turn((uint32_t)r->x[s.raw]); put(&f, 4); return; }
    case WIDE: {
        uint32_t g = Before(Before(kept ? *kept : (uint32_t)r->x[s.state]));
        double d = Wide(g);
        put(&d, 8);
        if (s.state >= 0) r->x[s.state] = g;
        if (kept) *kept = g;
        return;
    }
    case PAIR: {
        uint32_t g = Before(Before(*kept));
        float f[2];
        if (Mt* m = MtOf(kept, g)) {                           // the two numbers taken from the mark are none
            for (float& v : f) v = m->Float();
            put(f, 8);
            *kept = MARK;
            return;
        }
        for (float& v : f) { Next(g); v = Turn(Accept(g)); }
        put(f, 8);
        *kept = g;
        return;
    }
    case LANES: {
        uint64_t first = At<uint64_t>(sp, 128), end = r->x[27];
        if (g_order) SortWants((Wants*)(uintptr_t)first, (Wants*)(uintptr_t)end, r->x[26]);
        Shuffle((uint8_t*)(uintptr_t)first, (uint8_t*)(uintptr_t)end, 8, *kept);
        r->x[22] = 0; r->x[23] = r->x[24] = r->x[20];         // as the loop leaves them
        return;
    }
    case MIX: case MIX_AT: {
        uint32_t size = s.is >> 10 & 0xfff;
        uint64_t end = r->x[s.is >> 5 & 31];
        Shuffle((uint8_t*)(uintptr_t)r->x[s.raw], (uint8_t*)(uintptr_t)end, size, s.kind == MIX ? *kept : **(uint32_t**)kept);
        r->x[s.is & 31] = end - size;
        return;
    }
    case WAITING:
        At<uint64_t>(sp, 144) = r->x[0];
        if (g_order) SortIds<1>(At<uint64_t>(r->x[0]), At<uint64_t>(r->x[0], 8));
        return;
    case PLACES:
        if (g_order) SortIds<1>(At<uint64_t>(sp, 88), At<uint64_t>(sp, 96));
        memset(r->q[0], 0, 16);
        return;
    case ROAD: {
        uint64_t end = At<uint64_t>(r->x[s.base], 16) = r->x[s.raw];
        if (g_roads) SortIds<5>(At<uint64_t>(r->x[s.base], 8), end);
        return;
    }
    case MIX_A: Shuffle((uint8_t*)(uintptr_t)r->x[20], (uint8_t*)(uintptr_t)r->x[23], 56, *kept); r->x[21] = 0; r->x[24] = r->x[26] = r->x[9]; return;
    case MIX_B: Shuffle((uint8_t*)(uintptr_t)r->x[26], (uint8_t*)(uintptr_t)r->x[19] + 4, 4, *kept); r->x[22] = 0; r->x[21] = r->x[24] = r->x[19]; return;
    case MIX_C: Shuffle((uint8_t*)(uintptr_t)r->x[27], (uint8_t*)(uintptr_t)r->x[19] + 4, 4, *kept); r->x[22] = 0; r->x[24] = r->x[26] = r->x[19]; return;
    }
}
extern "C" __attribute__((visibility("hidden"))) void mpfever_draw();
__asm__(".text\n.p2align 2\n.globl " ASM_NAME(mpfever_draw) "\n" ASM_NAME(mpfever_draw) ":\n" SAVE_ALL "mov x0, sp\n bl " ASM_NAME(mpfever_draw_do) "\n" LOAD_ALL
    "add sp, sp, #928\n ret\n");

// ---- Everything or nothing
static uint32_t* Code(const GameImage& g, uint32_t at) { return (uint32_t*)(uintptr_t)(g.base + at); }
static uint32_t Sum(const uint8_t* p, size_t n) { uint32_t h = 0x811c9dc5; for (size_t i = 0; i < n; i++) h = (h ^ p[i]) * 0x01000193; return h; }
#ifndef KNOWN_SUM                                               // the test has no game
#define KNOWN_SUM(w) (w).sum
#endif
static const char* Known(const GameImage& g)
{
    auto in = [&](uint32_t at, size_t n) { return g.base + at >= g.text && g.base + at + n <= g.text + g.textSize; };
    for (const Whole1& w : WHOLE) {
        if (!in(w.at, w.size)) return "outside the code";
        if (Sum(g.base + w.at, w.size) != KNOWN_SUM(w)) return "the code there is another";
    }
    for (const Site& s : SITES) {
        if (!in(s.at, 4)) return "outside the code";
        if (*Code(g, s.at) != s.is) return "the code there is another";
    }
    return nullptr;
}
static const char* Change(const GameImage& g)
{
    static uint32_t was[4][229];
    size_t heads[4], i = 0;
    int r = 0;
    for (size_t k = 0; k < 4; k++) { heads[k] = (ROOM[k].at - WHOLE[k].at) / 4 + ROOM[k].ways * 4; memcpy(was[k], Code(g, WHOLE[k].at), heads[k] * 4); }
    for (size_t k = 0; k < 4 && !r; k++) {
        uint32_t w[229] = { 0x58000050, 0xd61f0200 };          // ldr x16,#8 ; br x16
        uint64_t to = (uint64_t)(uintptr_t)WHOLE[k].to;
        memcpy(w + 2, &to, 8);
        size_t n = to ? 4 : 0;
        if (!k) { w[4] = 0x58000050; w[5] = 0xd61f0200; to = (uint64_t)(uintptr_t)&mpfever_draw; memcpy(w + 6, &to, 8); n = 8; }
        for (size_t left = ROOM[k].ways; left && i < COUNT; left--, i++) {
            uint32_t at = WayAt(i);
            w[n++] = 0xa9b67bf0;                               // stp x16,x30,[sp,#-160]!
            w[n++] = Branch(at + 4, OUT, 0x94000000);          // bl
            w[n++] = 0xa8ca7bf0;                               // ldp x16,x30,[sp],#160
            w[n++] = Branch(at + 12, After(SITES[i]), 0x14000000);
        }
        r = PlatformPatch(Code(g, WHOLE[k].at), w, n);
    }
    for (i = 0; i < COUNT && !r; i++) {
        if (IsSeed(SITES[i].kind) && !g_seeds) continue;
        uint32_t b = Branch(SITES[i].at, WayAt(i), 0x14000000);
        r = PlatformPatch(Code(g, SITES[i].at), &b, 1);
    }
    if (!r) return nullptr;
    for (const Site& s : SITES) if (*Code(g, s.at) != s.is) PlatformPatch(Code(g, s.at), &s.is, 1);
    for (size_t k = 0; k < 4; k++) if (memcmp(was[k], Code(g, WHOLE[k].at), heads[k] * 4)) PlatformPatch(Code(g, WHOLE[k].at), was[k], heads[k]);
    return "the system refused the change";
}
void FixDraws(const GameImage& g, void (*say)(const char*))
{
    char m[200];
    const char *e = getenv("MPFEVER_NODRAWS"), *o = getenv("MPFEVER_NOORDER"), *h = getenv("MPFEVER_NOSEEDS");
    if (e && *e) { say("engine: random numbers: off (MPFEVER_NODRAWS)"); return; }
    const char* roads = getenv("MPFEVER_NOROADORDER");
    g_order = !(o && *o);
    g_roads = g_order && !(roads && *roads);
    g_seeds = !(h && *h);
    g_code = g.base;
    const char* why = Known(g);
    if (!why) why = Change(g);
    if (why) snprintf(m, sizeof(m), "engine: random numbers: NOT fixed: %s", why);
    else snprintf(m, sizeof(m), "engine: random numbers: as on Windows (%zu places, 3 functions)%s%s", COUNT, g_seeds ? "" : "; start values off (MPFEVER_NOSEEDS)", g_order ? "; vehicles, places, roads in order" : "");
    say(m);
}
#endif
