// The few names of Win32 and Winsock that mpf_steamnet.cpp uses, over POSIX (win_unix.cpp): that file is the same source in
// winhttp.dll, libmpfever.so and libmpfever.dylib, and so is what it says to Steam and to MPFever. Nothing else uses these.
#pragma once
#ifdef _WIN32
#error "for Linux and macOS; Windows has win.h"
#endif
#include <stddef.h>
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef long long i64;
typedef int i32;
typedef int BOOL;
typedef unsigned int DWORD;                // (32 bits, as on Windows: "unsigned long" has 64 here)
typedef void* HANDLE;
typedef void* HMODULE;
typedef DWORD (*LPTHREAD_START_ROUTINE)(void*);

#define WINAPI
#define GENERIC_READ 0x80000000u
#define GENERIC_WRITE 0x40000000u
#define FILE_SHARE_READ 1
#define FILE_SHARE_WRITE 2
#define FILE_SHARE_DELETE 4
#define CREATE_ALWAYS 2
#define OPEN_EXISTING 3
#define OPEN_ALWAYS 4
#define FILE_END 2
#define FILE_ATTRIBUTE_NORMAL 0x80
#define INVALID_FILE_SIZE 0xFFFFFFFFu
#define INVALID_HANDLE_VALUE ((HANDLE)(i64)-1)

static inline long _InterlockedExchange(long volatile* p, long v) { return __atomic_exchange_n(p, v, __ATOMIC_SEQ_CST); }
static inline long _InterlockedIncrement(long volatile* p) { return __atomic_add_fetch(p, 1, __ATOMIC_SEQ_CST); }

struct SRWLOCK_ { u64 room[8]; };          // all zeros: free (pthread_mutex_t on Linux, os_unfair_lock on macOS)
void AcquireSRWLockExclusive(SRWLOCK_*);
void ReleaseSRWLockExclusive(SRWLOCK_*);
u8 TryAcquireSRWLockExclusive(SRWLOCK_*);

u64 GetTickCount64();
DWORD GetTickCount();
void Sleep(DWORD ms);
DWORD GetCurrentThreadId();
DWORD GetCurrentProcessId();
HANDLE CreateThread(void*, u64, LPTHREAD_START_ROUTINE start, void* arg, DWORD, DWORD*);
BOOL CloseHandle(HANDLE);                  // (a file's; a thread's handle says only that it started)
DWORD GetEnvironmentVariableA(const char* name, char* out, DWORD size);
void* HeapAlloc(HANDLE, DWORD, u64);
BOOL HeapFree(HANDLE, DWORD, void*);
HANDLE GetProcessHeap();

HANDLE CreateFileA(const char* path, DWORD access, DWORD share, void*, DWORD how, DWORD, HANDLE);
BOOL WriteFile(HANDLE, const void*, DWORD, DWORD* done, void*);
BOOL ReadFile(HANDLE, void*, DWORD, DWORD* done, void*);
DWORD SetFilePointer(HANDLE, long at, long*, DWORD from);
DWORD GetFileSize(HANDLE, DWORD*);
BOOL SetEndOfFile(HANDLE);

// "ws2_32.dll" is the table of socket functions of win_unix.cpp, with Winsock's constants and errors; any other name: not there
HMODULE GetModuleHandleW(const wchar_t*);
HMODULE LoadLibraryW(const wchar_t*);
void* GetProcAddress(HMODULE, const char*);

typedef u64 SOCKET_;
#define INVALID_SOCKET_ (~(SOCKET_)0)
struct sockaddr_in_ { u16 family; u16 port; u32 addr; u8 zero[8]; };   // port and address in network order
struct WSAPOLLFD_ { SOCKET_ fd; short events; short revents; };
#define AF_INET_ 2
#define SOCK_STREAM_ 1
#define IPPROTO_TCP_ 6
#define TCP_NODELAY_ 1
#define SOL_SOCKET_ 0xffff
#define SO_SNDBUF_ 0x1001
#define SO_RCVBUF_ 0x1002
#define SO_ERROR_ 0x1007
#define FIONBIO_ ((long)0x8004667E)
#define SD_SEND_ 1
#define POLLRDNORM_ 0x0100
#define POLLWRNORM_ 0x0010
#define POLLERR_ 0x0001
#define POLLHUP_ 0x0002
#define POLLNVAL_ 0x0004
#define WSAEWOULDBLOCK_ 10035

#include "../steam_types.h"
