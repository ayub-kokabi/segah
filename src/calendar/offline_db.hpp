#pragma once

#include <windows.h>

#include <string>

#include "winsqlite.hpp"

namespace segah {

std::wstring OfflineDbPath();

std::wstring Utf8ToWide(const char* text);

sqlite3* OpenOfflineDb();

ULONGLONG OfflineDbWriteTime();

}
