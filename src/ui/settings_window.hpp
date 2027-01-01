#pragma once

#include <windows.h>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "app_settings.hpp"
#include "calendar_service.hpp"
#include "card_window.hpp"

namespace segah {

class SettingsWindow : public CardWindow {
public:
    SettingsWindow() = default;
    ~SettingsWindow();

    SettingsWindow(const SettingsWindow&) = delete;
    SettingsWindow& operator=(const SettingsWindow&) = delete;

    bool Create(GraphicsDevice& device, HINSTANCE instance);
    void Destroy();

    bool Show(HWND owner, const RECT& anchor, const RECT& monitor, UINT dpi);
    void Hide();

    void SetBackHandler(std::function<void()> handler) { backHandler_ = std::move(handler); }
    void SetChangedHandler(std::function<void(const AppSettings&)> handler) {
        changedHandler_ = std::move(handler);
    }
    void SetCities(std::vector<CityInfo> cities);
    void SetSettings(const AppSettings& settings);
    void SetPalette(const UiPalette& palette);

private:
    enum class Target : std::uint8_t {
        None,
        Back,
        HolidaysOnly,
        PrayerTimes,
        CityField,
        ThemeField,
        ShowHijri,
        StartAtLogon,
    };

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

    bool Render();
    void Redraw();
    void Animate();
    void StartAnimationTimer();
    void StopAnimationTimer();

    Target HitTest(POINT screenPoint) const;
    void UpdateHover(POINT screenPoint);
    int PressZone(POINT screenPoint) const;
    void PerformClick(int zone);
    void ApplyChange();

    void OpenDropdown();
    void CloseDropdown();
    void RefilterCities();
    void UpdateSuggestion();
    void SelectCity(size_t cityIndex);
    void SetQuery(std::wstring text, size_t caret);
    bool HandleSearchKey(WPARAM key);
    void EnsureRowVisible();
    void StartUiTimer();
    bool StepUi();
    int ListRowAt(POINT clientPoint, int& cityIndex) const;
    void ScrollListBy(int deltaItems);

    void OpenThemeDropdown();
    void CloseThemeDropdown();
    void SelectTheme(int index);

    RECT anchor_{};
    RECT monitor_{};
    UINT dpi_ = 96;

    AppSettings settings_;
    std::vector<CityInfo> cities_;
    std::vector<size_t> filteredCities_;
    std::wstring filterText_;
    int suggestionCity_ = -1;
    size_t suggestionTypedLen_ = 0;

    int bodyLeft_ = 0;
    int bodyTop_ = 0;
    int bodyWidth_ = 0;
    int bodyHeight_ = 0;
    float radius_ = 16.0F;
    float scale_ = 1.0F;

    RECT backRect_{};
    RECT holidaysRect_{};
    RECT prayerRect_{};
    RECT hijriRect_{};
    RECT startAtLogonRect_{};
    RECT cityRect_{};
    RECT themeRect_{};

    bool dropdownOpen_ = false;
    RECT dropdownListRect_{};
    RECT dropdownThumbRect_{};
    float dropdownItemHeight_ = 0.0F;
    int dropdownScroll_ = 0;
    int dropdownVisible_ = 0;
    int hoveredRow_ = -1;
    bool scrollbarDragging_ = false;
    int scrollbarGrabOffset_ = 0;

    bool themeDropdownOpen_ = false;
    RECT themeListRect_{};
    float themeItemHeight_ = 0.0F;
    int themeHoveredRow_ = -1;

    Target hovered_ = Target::None;
    bool pressArmed_ = false;
    int pressZone_ = 0;
    float hoverAnim_[8]{};
    size_t caret_ = 0;
    bool caretOn_ = true;
    float cityTextLeft_ = 0.0F;
    Microsoft::WRL::ComPtr<IDWriteTextLayout> inputLayout_;
    float holidaysAnim_ = 0.0F;
    float prayerAnim_ = 0.0F;
    float hijriAnim_ = 0.0F;
    float startAtLogonAnim_ = 0.0F;
    float openAnim_ = 1.0F;
    int slideDistance_ = 8;
    std::function<void()> backHandler_;
    std::function<void(const AppSettings&)> changedHandler_;
};

}
