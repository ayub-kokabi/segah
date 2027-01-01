#pragma once

#include <windows.h>

#include <cstdint>
#include <functional>
#include <string>
#include <utility>

#include "card_window.hpp"

namespace segah {

class AboutWindow : public CardWindow {
public:
    AboutWindow() = default;
    ~AboutWindow();

    AboutWindow(const AboutWindow&) = delete;
    AboutWindow& operator=(const AboutWindow&) = delete;

    bool Create(GraphicsDevice& device, HINSTANCE instance);
    void Destroy();

    bool Show(HWND owner, const RECT& anchor, const RECT& monitor, UINT dpi);
    void Hide();

    void SetBackHandler(std::function<void()> handler) { backHandler_ = std::move(handler); }

    void SetPalette(const UiPalette& palette) {
        palette_ = palette;
        if (motion_.IsVisible()) {
            Render();
            motion_.ApplyFrame(motion_.alpha(), 0);
        }
    }

    void SetAppIcon(IconId icon) {
        appIcon_ = icon;
        if (motion_.IsVisible()) {
            Render();
            motion_.ApplyFrame(motion_.alpha(), 0);
        }
    }

private:
    enum class Target : std::uint8_t {
        None,
        Back,
        Copy,
        Author,
        Star,
        ThanksFont,
    };

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

    bool Render();
    void Animate();
    void OnCopyTimer();
    void StartAnimationTimer();
    void StopAnimationTimer();

    Target HitTest(POINT screenPoint) const;
    void UpdateHover(POINT screenPoint);
    void CopyCardNumber();

    RECT anchor_{};
    RECT monitor_{};
    UINT dpi_ = 96;
    IconId appIcon_ = IconId::AppLight;

    int bodyLeft_ = 0;
    int bodyTop_ = 0;
    int bodyWidth_ = 0;
    int bodyHeight_ = 0;
    float radius_ = 16.0F;
    float scale_ = 1.0F;

    RECT backRect_{};
    RECT copyRect_{};
    RECT authorRect_{};
    RECT starRect_{};
    RECT thanksFontRect_{};

    Target hovered_ = Target::None;
    Target pressed_ = Target::None;
    float hoverAnim_[6]{};
    bool copied_ = false;
    ULONGLONG copiedUntil_ = 0;
    std::function<void()> backHandler_;

    int slideDistance_ = 8;
};

}
