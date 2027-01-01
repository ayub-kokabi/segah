#pragma once

#include <windows.h>

#if defined(NTDDI_WIN11_ZN) && NTDDI_VERSION < NTDDI_WIN11_ZN
typedef const char* sqlite3_filename;
#endif

#include <winsqlite/winsqlite3.h>
