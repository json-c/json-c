#ifndef __unistd_compat_h
#define __unistd_compat_h

#include "config.h"

#if HAVE_UNISTD_H
#include <unistd.h>
#endif

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <io.h>
#include <windows.h>
#endif /* defined(_WIN32) */

#if !defined(HAVE_OPEN) && defined(_WIN32)
#define open _open
#endif

#if !defined(HAVE_READ) && defined(_WIN32)
#define read _read
#endif

#endif
