#pragma once

#include <windows.h>

namespace segah {

class PopoverController {
public:
    enum class Command {
        None,
        Show,
        Hide,
        HideNow,
    };

    struct Input {
        ULONGLONG now = 0;
        bool haveCursor = false;
        bool overClock = false;
        bool overPopover = false;
        bool nearAbout = false;
        bool taskbarValid = false;
        bool taskbarVisible = false;
        bool taskbarUnderClock = false;
        bool fullscreen = false;
        bool trayMenuVisible = false;
        bool cardWindowVisible = false;
        bool tooltipVisible = false;
        bool expanded = false;
        bool menuOpen = false;
        bool pinned = false;
        bool searchFocused = false;
        bool clockButtonDown = false;
        bool clickSuppressed = false;
        bool hoverDelayElapsed = false;
    };

    struct Output {
        Command command = Command::None;
        bool updateContent = false;
        bool clearTrayClick = false;
        bool announcementActive = false;
    };

    void Reset();
    void ResetHover();
    void OnOutsideClick();
    void NotifyTrayShown();
    void NotifyShowFailed();
    void Announce(ULONGLONG deadline);
    void RequestStartupAnnouncement();
    void BeginReturnGrace(ULONGLONG now);
    void ClearGrace();
    void SyncExpanded(bool expanded);
    bool Hovering() const { return hovering_; }
    bool AnnouncementActive() const { return announcementActive_; }
    bool StartupPending() const { return startupAnnounce_; }
    bool GraceActive() const { return graceUntil_ != 0; }

    Output Tick(const Input& in);

private:
    void EndHover(bool hide);

    bool hovering_ = false;
    bool trayClickShown_ = false;
    bool clickSuppressed_ = false;
    bool announcementActive_ = false;
    bool startupAnnounce_ = false;
    bool wasExpanded_ = false;
    bool graceSawOutside_ = false;
    ULONGLONG announcementDeadline_ = 0;
    ULONGLONG graceUntil_ = 0;
    ULONGLONG hoverSinceTick_ = 0;
};

}
