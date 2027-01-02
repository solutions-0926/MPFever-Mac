// win_unix.h over POSIX: files, threads, locks and the loopback sockets of mpf_steamnet.cpp.
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "win_unix.h"
#include <arpa/inet.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include <wchar.h>
#if defined(__APPLE__)
#include <os/lock.h>
#else
#include <sys/syscall.h>
#endif

#if defined(__x86_64__) && defined(__linux__)
// (as in platform_linux.cpp: the C library of Steam's runtime may be older than this machine's)
__asm__(".symver dlsym,dlsym@GLIBC_2.2.5");
__asm__(".symver pthread_create,pthread_create@GLIBC_2.2.5");
__asm__(".symver pthread_detach,pthread_detach@GLIBC_2.2.5");
__asm__(".symver pthread_mutex_trylock,pthread_mutex_trylock@GLIBC_2.2.5");
#endif

// ---------------------------------------------------------------- locks, time, threads
#if defined(__APPLE__)
static_assert(sizeof(os_unfair_lock) <= sizeof(SRWLOCK_), "a lock has room");
static os_unfair_lock_t L(SRWLOCK_* l) { return (os_unfair_lock_t)(void*)l; }
void AcquireSRWLockExclusive(SRWLOCK_* l) { os_unfair_lock_lock(L(l)); }
void ReleaseSRWLockExclusive(SRWLOCK_* l) { os_unfair_lock_unlock(L(l)); }
u8 TryAcquireSRWLockExclusive(SRWLOCK_* l) { return os_unfair_lock_trylock(L(l)) ? 1 : 0; }
#else
static_assert(sizeof(pthread_mutex_t) <= sizeof(SRWLOCK_), "a lock has room");
static pthread_mutex_t* L(SRWLOCK_* l) { return (pthread_mutex_t*)(void*)l; }
void AcquireSRWLockExclusive(SRWLOCK_* l) { pthread_mutex_lock(L(l)); }
void ReleaseSRWLockExclusive(SRWLOCK_* l) { pthread_mutex_unlock(L(l)); }
u8 TryAcquireSRWLockExclusive(SRWLOCK_* l) { return pthread_mutex_trylock(L(l)) == 0 ? 1 : 0; }
#endif

u64 GetTickCount64() { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (u64)t.tv_sec * 1000 + (u64)t.tv_nsec / 1000000; }
DWORD GetTickCount() { return (DWORD)GetTickCount64(); }
void Sleep(DWORD ms) { struct timespec t = { (time_t)(ms / 1000), (long)(ms % 1000) * 1000000 }; nanosleep(&t, nullptr); }
DWORD GetCurrentThreadId()
{
#if defined(__APPLE__)
    uint64_t id = 0; pthread_threadid_np(nullptr, &id); return (DWORD)id;
#else
    return (DWORD)syscall(SYS_gettid);
#endif
}
DWORD GetCurrentProcessId() { return (DWORD)getpid(); }

struct Begin { LPTHREAD_START_ROUTINE f; void* arg; };
static void* Run(void* p) { Begin b = *(Begin*)p; free(p); b.f(b.arg); return nullptr; }
static char g_threadHandle;
HANDLE CreateThread(void*, u64, LPTHREAD_START_ROUTINE start, void* arg, DWORD, DWORD*)
{
    Begin* b = (Begin*)malloc(sizeof(Begin));
    if (!b) return nullptr;
    b->f = start; b->arg = arg;
    pthread_t t;
    if (pthread_create(&t, nullptr, Run, b)) { free(b); return nullptr; }
    pthread_detach(t);
    return &g_threadHandle;
}

DWORD GetEnvironmentVariableA(const char* name, char* out, DWORD size)
{
    const char* v = getenv(name);
    size_t n = v ? strlen(v) : 0;
    if (!n) return 0;
    if (n >= size) return (DWORD)n + 1;    // (as Windows: the room it needs, nothing written)
    memcpy(out, v, n + 1);
    return (DWORD)n;
}
void* HeapAlloc(HANDLE, DWORD, u64 n) { return malloc((size_t)n); }
BOOL HeapFree(HANDLE, DWORD, void* p) { free(p); return 1; }
HANDLE GetProcessHeap() { return nullptr; }

// ---------------------------------------------------------------- files (a handle is the descriptor + 1: never null)
static int Fd(HANDLE h) { return (int)(intptr_t)h - 1; }
HANDLE CreateFileA(const char* path, DWORD access, DWORD, void*, DWORD how, DWORD, HANDLE)
{
    int f = O_CLOEXEC | (access & GENERIC_WRITE ? access & GENERIC_READ ? O_RDWR : O_WRONLY : O_RDONLY);
    if (how != OPEN_EXISTING) f |= O_CREAT;
    if (how == CREATE_ALWAYS) f |= O_TRUNC;
    int fd = open(path, f, 0644);
    return fd < 0 ? INVALID_HANDLE_VALUE : (HANDLE)(intptr_t)(fd + 1);
}
BOOL CloseHandle(HANDLE h) { return h == &g_threadHandle || close(Fd(h)) == 0; }
BOOL WriteFile(HANDLE h, const void* p, DWORD n, DWORD* done, void*)
{
    DWORD at = 0;
    while (at < n) {
        ssize_t r = write(Fd(h), (const char*)p + at, n - at);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) break;
        at += (DWORD)r;
    }
    *done = at;
    return at == n;
}
BOOL ReadFile(HANDLE h, void* p, DWORD n, DWORD* done, void*)
{
    ssize_t r;
    do r = read(Fd(h), p, n); while (r < 0 && errno == EINTR);
    *done = r > 0 ? (DWORD)r : 0;
    return r >= 0;
}
DWORD SetFilePointer(HANDLE h, long at, long*, DWORD from) { return (DWORD)lseek(Fd(h), at, from == FILE_END ? SEEK_END : SEEK_SET); }
// (its callers set the position before each read and write)
DWORD GetFileSize(HANDLE h, DWORD*) { off_t n = lseek(Fd(h), 0, SEEK_END); return n < 0 ? INVALID_FILE_SIZE : (DWORD)n; }
BOOL SetEndOfFile(HANDLE h) { off_t at = lseek(Fd(h), 0, SEEK_CUR); return at >= 0 && ftruncate(Fd(h), at) == 0; }

// ---------------------------------------------------------------- sockets, with Winsock's constants and errors
static int WsStartup(u16, void*) { return 0; }
static SOCKET_ WsSocket(int, int, int)
{
    int s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s < 0) return INVALID_SOCKET_;
    fcntl(s, F_SETFD, FD_CLOEXEC);
#if defined(__APPLE__)
    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));     // (a closed connection must not end the game)
#endif
    return (SOCKET_)s;
}
static int WsConnect(SOCKET_ s, const sockaddr_in_* a, int)
{
    struct sockaddr_in to;
    memset(&to, 0, sizeof(to));
    to.sin_family = AF_INET; to.sin_port = a->port; to.sin_addr.s_addr = a->addr;
    return connect((int)s, (struct sockaddr*)&to, sizeof(to));
}
static int WsSend(SOCKET_ s, const char* p, int n, int)
{
#if defined(__APPLE__)
    return (int)send((int)s, p, (size_t)n, 0);
#else
    return (int)send((int)s, p, (size_t)n, MSG_NOSIGNAL);
#endif
}
static int WsRecv(SOCKET_ s, char* p, int n, int) { return (int)recv((int)s, p, (size_t)n, 0); }
static int WsClose(SOCKET_ s) { return close((int)s); }
static int WsIoctl(SOCKET_ s, long what, u32* on)
{
    if (what != FIONBIO_) { errno = EINVAL; return -1; }
    int f = fcntl((int)s, F_GETFL);
    return f < 0 ? -1 : fcntl((int)s, F_SETFL, *on ? f | O_NONBLOCK : f & ~O_NONBLOCK);
}
static bool Option(int level, int name, int* l, int* n)
{
    if (level == IPPROTO_TCP_ && name == TCP_NODELAY_) { *l = IPPROTO_TCP; *n = TCP_NODELAY; return true; }
    *l = SOL_SOCKET;
    *n = name == SO_SNDBUF_ ? SO_SNDBUF : name == SO_RCVBUF_ ? SO_RCVBUF : name == SO_ERROR_ ? SO_ERROR : -1;
    return level == SOL_SOCKET_ && *n != -1;
}
static int WsSetOpt(SOCKET_ s, int level, int name, const char* v, int size) { int l, n; return Option(level, name, &l, &n) ? setsockopt((int)s, l, n, v, (socklen_t)size) : -1; }
static int WsGetOpt(SOCKET_ s, int level, int name, char* v, int* size)
{
    int l, n;
    if (!Option(level, name, &l, &n)) return -1;
    socklen_t k = (socklen_t)*size;
    int r = getsockopt((int)s, l, n, v, &k);
    *size = (int)k;
    return r;
}
static int WsShutdown(SOCKET_ s, int) { return shutdown((int)s, SHUT_WR); }
static int WsPoll(WSAPOLLFD_* f, u32 n, int ms)
{
    struct pollfd p[64];
    if (n > 64) n = 64;
    for (u32 i = 0; i < n; i++) {
        p[i].fd = (int)f[i].fd; p[i].revents = 0;
        p[i].events = (short)((f[i].events & POLLRDNORM_ ? POLLIN : 0) | (f[i].events & POLLWRNORM_ ? POLLOUT : 0));
    }
    int r = poll(p, n, ms);
    for (u32 i = 0; i < n; i++)
        f[i].revents = r <= 0 ? (short)0 : (short)((p[i].revents & POLLIN ? POLLRDNORM_ : 0) | (p[i].revents & POLLOUT ? POLLWRNORM_ : 0)
            | (p[i].revents & POLLERR ? POLLERR_ : 0) | (p[i].revents & POLLHUP ? POLLHUP_ : 0) | (p[i].revents & POLLNVAL ? POLLNVAL_ : 0));
    return r;
}
static int WsLastError() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINPROGRESS || errno == EINTR ? WSAEWOULDBLOCK_ : errno; }

static char g_winsock;
HMODULE GetModuleHandleW(const wchar_t* n) { return !wcscmp(n, L"ws2_32.dll") ? &g_winsock : nullptr; }
HMODULE LoadLibraryW(const wchar_t*) { return nullptr; }
void* GetProcAddress(HMODULE m, const char* name)
{
    if (m != &g_winsock) return dlsym(m, name);
    static const struct { const char* name; void* f; } T[] = {
        { "WSAStartup", (void*)WsStartup }, { "socket", (void*)WsSocket }, { "connect", (void*)WsConnect }, { "send", (void*)WsSend },
        { "recv", (void*)WsRecv }, { "closesocket", (void*)WsClose }, { "ioctlsocket", (void*)WsIoctl }, { "setsockopt", (void*)WsSetOpt },
        { "getsockopt", (void*)WsGetOpt }, { "shutdown", (void*)WsShutdown }, { "WSAPoll", (void*)WsPoll }, { "WSAGetLastError", (void*)WsLastError } };
    for (auto& t : T) if (!strcmp(t.name, name)) return t.f;
    return nullptr;
}
