#pragma once

#include <windows.h>

#include <string>

namespace segah {

struct AppSettings;

// Shows the modal settings card and copies the accepted values into result.
// Returns false when the user cancels or closes the window.
bool ShowSettingsDialog(HWND owner, HINSTANCE instance, const AppSettings& current,
                        AppSettings& result, const std::wstring& fontFamily);

}  // namespace segah
