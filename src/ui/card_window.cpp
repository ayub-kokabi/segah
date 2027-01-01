#include "card_window.hpp"

namespace segah {

bool CardWindow::CreateCardWindow(const wchar_t* className, WNDPROC proc, GraphicsDevice& device,
                                  HINSTANCE instance, DWORD exStyle, HCURSOR cursor) {
    if (window_ != nullptr) {
        return true;
    }
    device_ = &device;
    instance_ = instance;

    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.style = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = proc;
    windowClass.hInstance = instance;
    windowClass.hCursor = cursor;
    windowClass.lpszClassName = className;

    if (RegisterClassExW(&windowClass) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        DestroyCardWindow(className);
        return false;
    }
    classRegistered_ = true;

    window_ = CreateWindowExW(exStyle, className, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr,
                              instance, this);
    if (window_ == nullptr || !surface_.Initialize(device) || !surface_.BindWindow(window_)) {
        DestroyCardWindow(className);
        return false;
    }
    motion_.Attach(device.CompositionDevice(), surface_.Visual(), surface_.Effects());
    icons_.Initialize(device.D2DDevice(), instance);
    return true;
}

void CardWindow::DestroyCardWindow(const wchar_t* className) {
    if (window_ != nullptr && (IsWindow(window_) != 0)) {
        DestroyWindow(window_);
    }
    window_ = nullptr;
    surface_.Shutdown();
    motion_.Attach(nullptr, nullptr, nullptr);
    icons_.Shutdown();
    if (classRegistered_ && instance_ != nullptr) {
        UnregisterClassW(className, instance_);
        classRegistered_ = false;
    }
    device_ = nullptr;
}

void CardWindow::EnsureTopMost() {
    if (window_ == nullptr || !motion_.IsVisible() || (IsWindowVisible(window_) == 0)) {
        return;
    }
    SetWindowPos(window_, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
}

bool CardWindow::ScreenRect(RECT& rect) const {
    if (window_ == nullptr || (IsWindow(window_) == 0) || (IsWindowVisible(window_) == 0)) {
        return false;
    }
    return GetWindowRect(window_, &rect) != FALSE;
}

}
