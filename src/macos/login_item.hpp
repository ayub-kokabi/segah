#pragma once

namespace segah::mac {

// Reports whether Segah is currently registered to launch at login (via
// SMAppService on macOS 13+ or a user LaunchAgent plist fallback).
bool IsStartAtLoginEnabled();

// Enables or disables launch at login. Returns true when the requested state
// succeeded.
bool SetStartAtLoginEnabled(bool enabled);

}  // namespace segah::mac
