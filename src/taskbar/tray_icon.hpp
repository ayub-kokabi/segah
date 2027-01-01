#pragma once

#include <windows.h>

#include <shellapi.h>

#include <string>

namespace segah {

class TrayIcon {
public:
    TrayIcon() = default;
    ~TrayIcon();

    TrayIcon(const TrayIcon&) = delete;
    TrayIcon& operator=(const TrayIcon&) = delete;

    bool Add(HWND owner, HICON icon, const std::wstring& tooltip);
    bool SetIcon(HICON icon);
    void Remove();
    bool IsAdded() const { return added_; }

private:
    NOTIFYICONDATAW data_{};
    bool added_ = false;
};

}
