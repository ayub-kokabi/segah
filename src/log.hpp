#pragma once

#include <string>

namespace segah::log {

std::wstring Directory();
std::wstring Path();
std::wstring CrashDumpPath();

void Error(const wchar_t* fmt, ...);
void NotifyError(const wchar_t* fmt, ...);

void InstallCrashHandlers();

}
