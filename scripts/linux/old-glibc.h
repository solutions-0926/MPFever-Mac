/* Given to the compiler of libmpfever.so by scripts/build-linux.sh (-include). From glibc 2.38 on, a C++ program's sscanf is
   __isoc23_sscanf, which no older system has: the library would not load in the Steam runtime (glibc 2.31) nor on Debian 12.
   This asks for the function every glibc has. (package-release.py checks the result.) */
#if defined(__linux__)
#include <features.h>
#if defined(__GLIBC_USE_C2X_STRTOL)
#undef __GLIBC_USE_C2X_STRTOL
#define __GLIBC_USE_C2X_STRTOL 0
#endif
#if defined(__GLIBC_USE_C23_STRTOL)
#undef __GLIBC_USE_C23_STRTOL
#define __GLIBC_USE_C23_STRTOL 0
#endif
#endif
