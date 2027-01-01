#pragma once

#include <windows.h>

namespace segah {

constexpr UINT kTrayCallbackMessage = WM_APP + 1;
constexpr UINT_PTR kPollTimerId = 1;
constexpr UINT kPollIntervalIdleMs = 200;
constexpr UINT kPollIntervalActiveMs = 50;
constexpr ULONGLONG kTrayRetryIntervalMs = 5000;

constexpr ULONGLONG kPopoverHoverDelayMs = 500;

constexpr ULONGLONG kTopMostReassertIntervalMs = 500;

constexpr UINT kTrayExitCommand = 40003;
constexpr UINT kTrayAboutCommand = 40004;
constexpr UINT kTraySettingsCommand = 40005;

constexpr wchar_t kInstanceMutexName[] = L"Local\\Segah.Instance";

}
