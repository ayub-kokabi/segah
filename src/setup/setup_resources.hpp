#pragma once

namespace segah::setup {

// Resource IDs shared between resources/setup.rc and the setup sources. The
// segah.exe payload is not a resource; it is appended to setup.exe as an
// overlay by the after_link step in xmake.lua.
constexpr int kFontResourceId = 200;
constexpr int kSplashIconResourceId = 400;

constexpr wchar_t kAppExeName[] = L"segah.exe";
constexpr wchar_t kUninstallExeName[] = L"uninstall.exe";
constexpr wchar_t kProductName[] = L"Segah";
constexpr wchar_t kVersion[] = L"1.0.0";
constexpr wchar_t kPublisher[] = L"Segah Project";

}  // namespace segah::setup
