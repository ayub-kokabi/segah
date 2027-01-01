#pragma once

#include <windows.h>

#include "composition_surface.hpp"
#include "graphics_device.hpp"
#include "icon_cache.hpp"
#include "ui_theme.hpp"

namespace segah {

class TrayMenu {
public:
    TrayMenu() = default;
    ~TrayMenu() { Destroy(); }
    TrayMenu(const TrayMenu&) = delete;
    TrayMenu& operator=(const TrayMenu&) = delete;

    bool Create(GraphicsDevice& device, HINSTANCE instance);
    void Destroy();

    void Show(HWND owner, POINT cursor);
    void Hide();
    bool IsVisible() const { return window_ != nullptr && IsWindowVisible(window_) != 0; }
    bool ContainsPoint(POINT screenPoint) const;
    void SetPalette(const UiPalette& palette) { palette_ = palette; }

private:
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    void Render();
    void Choose(int index);
    int RowAt(LPARAM lParam) const;

    HWND window_ = nullptr;
    HWND owner_ = nullptr;
    GraphicsDevice* device_ = nullptr;
    CompositionSurface surface_;
    IconCache icons_;
    UiPalette palette_ = PaletteFor(ThemeId::Light);
    RECT rows_[3]{};
    D2D1_POINT_2F origin_{};
    int width_ = 0;
    int height_ = 0;
    float scale_ = 1.0F;
    int hot_ = -1;
    int pressed_ = -1;
    ULONGLONG start_ = 0;
};

}
