#pragma once

#include <windows.h>

#include "card_motion.hpp"
#include "composition_surface.hpp"
#include "graphics_device.hpp"
#include "icon_cache.hpp"
#include "ui_theme.hpp"

namespace segah {

class CardWindow {
public:
    void EnsureTopMost();
    bool ScreenRect(RECT& rect) const;

protected:
    bool CreateCardWindow(const wchar_t* className, WNDPROC proc, GraphicsDevice& device,
                          HINSTANCE instance, DWORD exStyle, HCURSOR cursor);
    void DestroyCardWindow(const wchar_t* className);

    HWND window_ = nullptr;
    GraphicsDevice* device_ = nullptr;
    HINSTANCE instance_ = nullptr;
    bool classRegistered_ = false;
    CompositionSurface surface_;
    CardMotion motion_;
    IconCache icons_;
    UiPalette palette_ = PaletteFor(ThemeId::Light);
};

}
