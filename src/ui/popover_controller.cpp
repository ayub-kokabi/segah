#include "popover_controller.hpp"

#include "app_messages.hpp"

namespace segah {
namespace {

constexpr ULONGLONG kReturnGraceMs = 3500;

}

void PopoverController::Reset() {
    hovering_ = false;
    trayClickShown_ = false;
    clickSuppressed_ = false;
    announcementActive_ = false;
    announcementDeadline_ = 0;
    graceUntil_ = 0;
    graceSawOutside_ = false;
    hoverSinceTick_ = 0;
}

void PopoverController::ResetHover() {
    hoverSinceTick_ = 0;
    hovering_ = false;
    trayClickShown_ = false;
}

void PopoverController::OnOutsideClick() {
    trayClickShown_ = false;
    graceUntil_ = 0;
    graceSawOutside_ = false;
}

void PopoverController::NotifyTrayShown() {
    trayClickShown_ = true;
    hovering_ = false;
    hoverSinceTick_ = 0;
    clickSuppressed_ = false;
    graceUntil_ = 0;
    graceSawOutside_ = false;
    announcementActive_ = false;
    announcementDeadline_ = 0;
}

void PopoverController::NotifyShowFailed() {
    trayClickShown_ = false;
}

void PopoverController::Announce(ULONGLONG deadline) {
    announcementActive_ = true;
    announcementDeadline_ = deadline;
}

void PopoverController::RequestStartupAnnouncement() {
    startupAnnounce_ = true;
}

void PopoverController::BeginReturnGrace(ULONGLONG now) {
    graceUntil_ = now + kReturnGraceMs;
    graceSawOutside_ = false;
}

void PopoverController::ClearGrace() {
    graceUntil_ = 0;
    graceSawOutside_ = false;
}

void PopoverController::SyncExpanded(bool expanded) {
    if (wasExpanded_ && !expanded) {
        BeginReturnGrace(GetTickCount64());
    }
    wasExpanded_ = expanded;
}

PopoverController::Output PopoverController::Tick(const Input& in) {
    Output out;
    out.announcementActive = announcementActive_;

    if (in.trayMenuVisible) {
        return out;
    }

    if (in.cardWindowVisible) {
        if (hovering_ || in.tooltipVisible) {
            hovering_ = false;
            out.command = Command::HideNow;
        }
        return out;
    }

    if (in.fullscreen) {
        hovering_ = false;
        if (in.tooltipVisible) {
            out.command = Command::HideNow;
        }
        return out;
    }

    if (wasExpanded_ && !in.expanded && in.tooltipVisible) {
        BeginReturnGrace(in.now);
    }
    wasExpanded_ = in.expanded;

    if (in.pinned || in.searchFocused || trayClickShown_) {
        graceUntil_ = 0;
        graceSawOutside_ = false;
        if (announcementActive_ && in.now >= announcementDeadline_) {
            announcementActive_ = false;
        }
        out.command = Command::Show;
        out.updateContent = in.tooltipVisible;
        out.announcementActive = announcementActive_;
        return out;
    }

    if (graceUntil_ != 0) {
        out.command = Command::Show;
        out.updateContent = in.tooltipVisible;
        const bool settled = graceUntil_ - in.now < kReturnGraceMs - 450;
        const bool back =
            in.haveCursor && (in.overPopover || in.overClock);
        if (!back) {
            graceSawOutside_ = true;
        }
        if (settled && back && graceSawOutside_) {
            graceUntil_ = 0;
            graceSawOutside_ = false;
            hovering_ = true;
        } else if (in.now >= graceUntil_) {
            graceUntil_ = 0;
            graceSawOutside_ = false;
            hovering_ = false;
            out.command = Command::Hide;
        }
        return out;
    }

    if (startupAnnounce_ && in.taskbarValid && in.taskbarVisible && !in.fullscreen) {
        startupAnnounce_ = false;
        announcementActive_ = true;
        announcementDeadline_ = in.now + 6000;
        out.command = Command::Show;
        out.announcementActive = true;
        return out;
    }

    if (announcementActive_) {
        if (!in.tooltipVisible || !in.taskbarValid) {
            announcementActive_ = false;
            out.announcementActive = false;
        } else {
            if (in.haveCursor && in.overPopover) {
                announcementDeadline_ = in.now + 5000;
            }
            if (in.now >= announcementDeadline_) {
                announcementActive_ = false;
                out.announcementActive = false;
                hovering_ = false;
                out.command = Command::HideNow;
            }
        }
        return out;
    }

    if (!in.haveCursor || !in.taskbarValid || !in.taskbarVisible) {
        EndHover(false);
        out.command = in.tooltipVisible ? Command::Hide : Command::None;
        return out;
    }

    if (!in.overClock && !in.overPopover && !in.nearAbout) {
        clickSuppressed_ = false;
        EndHover(false);
        out.command = in.tooltipVisible ? Command::Hide : Command::None;
        return out;
    }

    if (in.overClock) {
        if (in.clockButtonDown) {
            clickSuppressed_ = true;
            EndHover(false);
            out.command = in.tooltipVisible ? Command::Hide : Command::None;
            return out;
        }
        if (clickSuppressed_) {
            EndHover(false);
            out.command = in.tooltipVisible ? Command::Hide : Command::None;
            return out;
        }
    }

    if (!in.taskbarUnderClock) {
        EndHover(false);
        out.command = in.tooltipVisible ? Command::Hide : Command::None;
        return out;
    }

    if (!in.tooltipVisible && !in.hoverDelayElapsed) {
        return out;
    }

    if (!hovering_) {
        hovering_ = true;
        out.command = Command::Show;
        out.updateContent = false;
        return out;
    }

    if (!in.tooltipVisible) {
        out.command = Command::Show;
        return out;
    }

    out.updateContent = true;
    return out;
}

void PopoverController::EndHover(bool hide) {
    hoverSinceTick_ = 0;
    hovering_ = false;
    if (hide) {
        trayClickShown_ = false;
    }
}

}
