// How many steps the next batch of the simulation makes: StepsForBatch of mpfever_native.cpp, which says why, for the native Mac game.
// The mod writes the step this game must stop at into native_stop.txt ("<step> <sequence>", -1: none); a batch never runs past it, and
// native_stop_state.txt says what the last batch did ("<sequence> <its first step> <its steps> <stop point>"). Batches end at
// the multiples of the speed and the runs of still ones are even (batch_align.h); the batch made as a game is loaded makes no step.
#pragma once
#include "../batch_align.h"
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

struct Batches {
    BatchAlign align;
    int alignOn, parityOn, loadOn, state, logged;
    long long stopAt, stopSeq, wroteSeq;
    uint32_t last, wroteS, wroteN;                  // last: the step seen before (~0: none)
    char alive[24]; int aliveLen; double aliveAt, aliveRead;
    void (*say)(const char*);
};

static bool BatchPath(char* p, size_t n, const char* name)
{
    const char* d = getenv("MPFEVER_DIR");
    return d && *d && snprintf(p, n, "%s/%s", d, name) < (int)n;
}
static int BatchRead(const char* name, char* b, size_t n)
{
    char p[1200];
    if (!BatchPath(p, sizeof(p), name)) return -1;
    int f = open(p, O_RDONLY | O_CLOEXEC);
    if (f < 0) return -1;
    ssize_t k = read(f, b, n - 1);
    close(f);
    b[k > 0 ? k : 0] = 0;
    return (int)k;
}
static double BatchClock() { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec * 1e-9; }
static bool BatchOff(const char* name) { const char* v = getenv(name); return v && v[0] == '0'; }

static void BatchInit(Batches* b, void (*say)(const char*))
{
    memset(b, 0, sizeof(*b));
    b->say = say; b->state = -1; b->stopAt = -1; b->stopSeq = -1; b->wroteSeq = -2; b->last = b->wroteS = b->wroteN = ~0u; b->aliveLen = -1;
    b->aliveAt = b->aliveRead = -1e9;
    b->alignOn = !BatchOff("MPFEVER_ALIGNBATCH"); b->parityOn = b->alignOn && !BatchOff("MPFEVER_ALIGNPARITY");
    const char* v = getenv("MPFEVER_LOADSTEP"); b->loadOn = !(v && v[0] == '1');
    char p[1200];
    if (BatchPath(p, sizeof(p), "native_stop.txt")) unlink(p);      // (a stop point of the game before)
}
// the mod's script rewrites bridge_alive.txt every 2 s: without it for 10 s its stop point is left alone
static bool BatchAlive(Batches* b, double now)
{
    if (now - b->aliveRead >= 0.5) {
        b->aliveRead = now;
        char t[24]; int n = BatchRead("bridge_alive.txt", t, sizeof(t));
        if (n > 0 && (n != b->aliveLen || memcmp(t, b->alive, (size_t)n))) { memcpy(b->alive, t, (size_t)n); b->aliveLen = n; b->aliveAt = now; }
    }
    return now - b->aliveAt < 10;
}
static void BatchStop(Batches* b)
{
    char t[64]; long long at, seq; int used = 0;
    if (BatchRead("native_stop.txt", t, sizeof(t)) <= 0) return;
    if (sscanf(t, "%lld %lld%n", &at, &seq, &used) != 2 || (t[used] != '\n' && t[used] != '\r') || seq < 0) return;      // (being written: the last one stays)
    b->stopAt = at < 0 ? -1 : at; b->stopSeq = seq;
}
static void BatchTell(Batches* b, uint32_t S, uint32_t n)
{
    if (S == b->wroteS && n == b->wroteN && b->stopSeq == b->wroteSeq) return;
    char p[1200], t[100];
    if (b->state < 0 && (!BatchPath(p, sizeof(p), "native_stop_state.txt") || (b->state = open(p, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644)) < 0)) return;
    int k = snprintf(t, sizeof(t), "%lld %u %u %lld\n", b->stopSeq, S, n, b->stopAt);
    if (pwrite(b->state, t, (size_t)k, 0) != k) return;              // (in place: the mod keeps the file open)
    if (ftruncate(b->state, k)) return;
    b->wroteS = S; b->wroteN = n; b->wroteSeq = b->stopSeq;
}
static void BatchLog(Batches* b, const char* what, uint32_t S, uint32_t n, uint32_t of)
{
    if (!b->say || b->logged++ >= 40) return;
    char m[200];
    snprintf(m, sizeof(m), "batches: at step %u %s: %u step(s) instead of %u (stop point %lld)", S, what, n, of, b->stopAt);
    b->say(m);
}
// S: the step the simulation stands at; speed; asked: exact steps asked for (the old way, 0: none); loading: the batch made as a game is loaded
static uint32_t BatchSteps(Batches* b, uint32_t S, uint32_t speed, uint32_t asked, bool loading, double now)
{
    uint32_t sp = speed > asked ? speed : asked;
    BatchStop(b);
    if (loading || (b->last != ~0u && (S < b->last || S > b->last + 64))) b->align.stillRun = 0;
    b->last = S;
    if (loading && b->loadOn) {
        if (b->alignOn) AlignBatch(&b->align, 0, sp, 0, b->parityOn);
        if (sp) BatchLog(b, "a game loaded", S, 0, sp);
        return 0;
    }
    if (b->stopSeq < 0 || !BatchAlive(b, now)) {                     // no session: only counted
        if (sp == 0) b->align.stillRun++; else b->align.stillRun = 0;
        return sp;
    }
    uint32_t n = sp;
    if (b->stopAt >= 0) { if ((long long)S >= b->stopAt) n = 0; else if ((long long)S + sp > b->stopAt) n = (uint32_t)(b->stopAt - S); }
    uint32_t stop = n;
    if (b->alignOn && asked <= speed) n = AlignBatch(&b->align, S, sp, n, b->parityOn);
    else if (n == 0) b->align.stillRun++; else b->align.stillRun = 0;
    if (n != sp) BatchLog(b, n == stop ? "the stop point" : n ? "the end at a multiple of the speed" : "an even run of still batches", S, n, sp);
    BatchTell(b, S, n);
    return n;
}
