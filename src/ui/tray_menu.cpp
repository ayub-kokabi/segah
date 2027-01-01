#include "tray_menu.hpp"

#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cwchar>

#include "app_messages.hpp"
#include "d2d_paint.hpp"
#include "menu_metrics.hpp"
#include "menu_paint.hpp"
#include "window_proc.hpp"

namespace segah {
namespace {

constexpr wchar_t kMenuClass[] = L"SegahTrayMenu";
constexpr UINT_PTR kOpenTimerId = 1;
constexpr float kOpenMs = 160.0F;

}

bool TrayMenu::Create(GraphicsDevice& device, HINSTANCE instance) {
    device_ = &device;
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.style = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = WindowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.lpszClassName = kMenuClass;
    if (RegisterClassExW(&windowClass) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return false;
    }
    window_ = CreateWindowExW(
        WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kMenuClass, L"", WS_POPUP, 0,
        0, 0, 0, nullptr, nullptr, instance, this);
    return window_ != nullptr && surface_.Initialize(device) && surface_.BindWindow(window_) &&
           icons_.Initialize(device.D2DDevice(), instance);
}

void TrayMenu::Destroy() {
    if (window_ != nullptr) {
        DestroyWindow(window_);
        window_ = nullptr;
    }
    icons_.Shutdown();
    surface_.Shutdown();
}

void TrayMenu::Show(HWND owner, POINT cursor) {
    if (window_ == nullptr) {
        return;
    }
    if (IsVisible()) {
        Hide();
        return;
    }
    owner_ = owner;
    hot_ = -1;

    SetWindowPos(window_, nullptr, cursor.x, cursor.y, 1, 1, SWP_NOACTIVATE | SWP_NOZORDER);
    scale_ = static_cast<float>(GetDpiForWindow(window_)) / 96.0F;
    const auto px = [this](float v) { return static_cast<int>(std::lround(v * scale_)); };
    const int margin = px(menu::kMargin);
    const int item = px(menu::kRowHeight);
    const int gap = px(menu::kSeparatorGap);
    width_ = px(menu::kWidth) + margin * 2;
    height_ = margin * 2 + item * 3 + gap;
    for (int i = 0; i < 3; ++i) {
        const int top = margin + i * item + (i == 2 ? gap : 0);
        rows_[i] = {margin, top, width_ - margin, top + item};
    }
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST), &info);
    const bool left = cursor.x + width_ > info.rcWork.right;
    const bool up = cursor.y + height_ > info.rcWork.bottom;
    const int x = left ? cursor.x - width_ + margin : cursor.x - margin;
    const int y = up ? cursor.y - height_ + margin : cursor.y - margin;
    origin_ = D2D1::Point2F(static_cast<float>(left ? width_ - margin : margin),
                            static_cast<float>(up ? height_ - margin : margin));
    SetWindowPos(window_, HWND_TOPMOST, x, y, width_, height_, SWP_NOACTIVATE);
    start_ = GetTickCount64();
    Render();

    ShowWindow(window_, SW_SHOW);
    SetForegroundWindow(window_);
    SetFocus(window_);
    SetTimer(window_, kOpenTimerId, 15, nullptr);
}

void TrayMenu::Hide() {
    pressed_ = -1;
    if (window_ != nullptr && GetCapture() == window_) {
        ReleaseCapture();
    }
    if (window_ != nullptr) {
        KillTimer(window_, kOpenTimerId);
        ShowWindow(window_, SW_HIDE);
    }
}

bool TrayMenu::ContainsPoint(POINT screenPoint) const {
    RECT rect{};
    return window_ != nullptr && GetWindowRect(window_, &rect) != FALSE &&
           PtInRect(&rect, screenPoint) != FALSE;
}

void TrayMenu::Render() {
    ID2D1DeviceContext* const context = surface_.Context();
    const float s = scale_;
    const auto format = device_->CreateTextFormat(
        menu::kFontSize * s, DWRITE_TEXT_ALIGNMENT_LEADING,
        DWRITE_READING_DIRECTION_RIGHT_TO_LEFT, DWRITE_WORD_WRAPPING_NO_WRAP,
        DWRITE_PARAGRAPH_ALIGNMENT_CENTER, DWRITE_FONT_WEIGHT_MEDIUM);
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
    if (format == nullptr || !surface_.EnsureSurface(width_, height_) ||
        FAILED(context->CreateSolidColorBrush(palette_.text, brush.GetAddressOf()))) {
        return;
    }
    BOOL animate = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0);
    const float t =
        animate ? std::min(1.0F, static_cast<float>(GetTickCount64() - start_) / kOpenMs) : 1.0F;
    const float eased = 1.0F - std::pow(1.0F - t, 3.0F);
    const float zoom = 0.85F + 0.15F * eased;

    context->BeginDraw();
    context->SetTransform(D2D1::Matrix3x2F::Identity());
    context->Clear(D2D1::ColorF(0, 0, 0, 0));
    context->SetTransform(D2D1::Matrix3x2F::Scale(zoom, zoom, origin_));
    context->PushLayer(D2D1::LayerParameters1(D2D1::InfiniteRect(), nullptr,
                                              D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
                                              D2D1::IdentityMatrix(), eased),
                       nullptr);
    const float m = menu::kMargin * s;
    const D2D1_RECT_F body = D2D1::RectF(m, m, width_ - m, height_ - m);

    menu_paint::DrawPanel(context, brush.Get(), palette_, body, s);
    for (int i = 0; i < 3; ++i) {
        const D2D1_RECT_F row = D2D1::RectF(static_cast<float>(rows_[i].left),
                                            static_cast<float>(rows_[i].top),
                                            static_cast<float>(rows_[i].right),
                                            static_cast<float>(rows_[i].bottom));
        menu_paint::DrawRow(context, brush.Get(), icons_, palette_, format.Get(), row, i,
                            i == hot_, s);
    }
    context->PopLayer();
    if (SUCCEEDED(context->EndDraw())) {
        surface_.Present();
    }
}

int TrayMenu::RowAt(LPARAM lParam) const {
    const POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
    for (int i = 0; i < 3; ++i) {
        if (PtInRect(&rows_[i], point)) {
            return i;
        }
    }
    return -1;
}

void TrayMenu::Choose(int index) {
    if (index < 0) {
        return;
    }
    Hide();

    PostMessageW(owner_, WM_COMMAND,
                 index == 0 ? kTraySettingsCommand
                            : index == 1 ? kTrayAboutCommand : kTrayExitCommand,
                 0);
}

LRESULT CALLBACK TrayMenu::WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    return WindowProcDispatch<TrayMenu>(window, message, wParam, lParam, &TrayMenu::HandleMessage);
}

LRESULT TrayMenu::HandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_MOUSEACTIVATE:
            return MA_ACTIVATE;
        case WM_ACTIVATE:
            if (LOWORD(wParam) == WA_INACTIVE) {
                Hide();
            }
            return 0;
        case WM_KILLFOCUS:
            Hide();
            return 0;
        case WM_MOUSEMOVE: {
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window, 0};
            TrackMouseEvent(&track);
            SetCursor(LoadCursorW(nullptr, IDC_ARROW));
            const int row = RowAt(lParam);
            if (row != hot_) {
                hot_ = row;
                Render();
            }
            return 0;
        }
        case WM_MOUSELEAVE:
            hot_ = -1;
            Render();
            return 0;
        case WM_LBUTTONDOWN: {
            pressed_ = RowAt(lParam);
            if (pressed_ >= 0) {
                SetCapture(window);
            }
            return 0;
        }
        case WM_LBUTTONUP: {
            const int pressed = pressed_;
            pressed_ = -1;
            if (GetCapture() == window) {
                ReleaseCapture();
            }
            if (pressed >= 0 && RowAt(lParam) == pressed) {
                Choose(pressed);
            }
            return 0;
        }
        case WM_CAPTURECHANGED:
            pressed_ = -1;
            return 0;
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                Hide();
            } else if (wParam == VK_UP || wParam == VK_DOWN) {
                const int delta = wParam == VK_UP ? -1 : 1;
                hot_ = hot_ < 0 ? 0 : (hot_ + delta + 3) % 3;
                Render();
            } else if (wParam == VK_RETURN) {
                Choose(hot_);
            }
            return 0;
        case WM_TIMER:
            if (GetTickCount64() - start_ >= kOpenMs) {
                KillTimer(window, kOpenTimerId);
            }
            Render();
            return 0;
        default:
            break;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

}
