#include "settings_window.hpp"

#include <commctrl.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <windowsx.h>

#include <algorithm>
#include <cstdlib>
#include <cwchar>
#include <iterator>
#include <string>

#include "resource_ids.hpp"
#include "settings.hpp"
#include "theme.hpp"

namespace segah {
namespace {

constexpr wchar_t kSettingsClass[] = L"SegahSettingsWindow";

enum ControlId : int {
    kStartup = 1001,
    kTheme = 1002,
    kAccent = 1003,
    kFont = 1004,
    kScale = 1005,
    kShowJalali = 1006,
    kShowGregorian = 1007,
    kShowHijri = 1008,
    kShowOccasions = 1009,
    kShowHoliday = 1010,
    kHoverDelay = 1011,
    kReset = 1012,
    kAppearanceGroup = 1101,
    kDatesGroup = 1102,
    kBehaviorGroup = 1103,
};

constexpr int kScaleChoices[] = {60, 70, 75, 80, 85, 100, 115, 130, 150};

struct DialogState {
    HINSTANCE instance = nullptr;
    HWND owner = nullptr;
    HWND window = nullptr;
    AppSettings settings{};
    AppSettings* result = nullptr;
    std::wstring fontFamily;
    UINT dpi = 96;
    HFONT font = nullptr;
    HFONT titleFont = nullptr;
    HFONT smallFont = nullptr;
    HBRUSH background = nullptr;
    HBRUSH editBackground = nullptr;
    HBRUSH borderBrush = nullptr;
    COLORREF textColor = RGB(37, 33, 28);
    COLORREF mutedColor = RGB(110, 102, 92);
    bool dark = false;
    bool done = false;
    bool accepted = false;

    HWND startup = nullptr;
    HWND theme = nullptr;
    HWND accent = nullptr;
    HWND fontChoice = nullptr;
    HWND scale = nullptr;
    HWND jalali = nullptr;
    HWND gregorian = nullptr;
    HWND hijri = nullptr;
    HWND occasions = nullptr;
    HWND holiday = nullptr;
    HWND hover = nullptr;
    HWND appearanceGroup = nullptr;
    HWND datesGroup = nullptr;
    HWND behaviorGroup = nullptr;

    int S(int value) const { return MulDiv(value, static_cast<int>(dpi), 96); }

    void ApplyFont(HWND control, HFONT value = nullptr) const {
        if (control != nullptr) {
            SendMessageW(control, WM_SETFONT,
                         reinterpret_cast<WPARAM>(value != nullptr ? value : font), TRUE);
        }
    }

    void SetCheck(HWND control, bool value) const {
        SendMessageW(control, BM_SETCHECK, value ? BST_CHECKED : BST_UNCHECKED, 0);
    }

    bool IsChecked(HWND control) const {
        return SendMessageW(control, BM_GETCHECK, 0, 0) == BST_CHECKED;
    }
};

constexpr UINT kComboSubclassId = 1;
constexpr UINT kEditSubclassId = 2;

LRESULT CALLBACK ComboSubclassProc(HWND control, UINT message, WPARAM wParam, LPARAM lParam,
                                   UINT_PTR subclassId, DWORD_PTR refData);
LRESULT CALLBACK EditSubclassProc(HWND control, UINT message, WPARAM wParam, LPARAM lParam,
                                  UINT_PTR subclassId, DWORD_PTR refData);

std::wstring ComboSelection(HWND combo) {
    const int index = static_cast<int>(SendMessageW(combo, CB_GETCURSEL, 0, 0));
    if (index < 0) {
        return {};
    }
    wchar_t text[256]{};
    SendMessageW(combo, CB_GETLBTEXT, static_cast<WPARAM>(index),
                 reinterpret_cast<LPARAM>(text));
    return text;
}

COLORREF AccentColor(int index, bool dark) {
    switch (index) {
        case 1:
            return dark ? RGB(108, 176, 245) : RGB(37, 99, 166);
        case 2:
            return dark ? RGB(91, 204, 190) : RGB(25, 112, 102);
        case 3:
            return dark ? RGB(240, 128, 166) : RGB(156, 55, 91);
        case 4:
            return dark ? RGB(181, 153, 243) : RGB(102, 72, 153);
        default:
            return dark ? RGB(232, 170, 98) : RGB(150, 94, 42);
    }
}

void PaintFieldFrame(HWND control, HDC dc, const DialogState& state) {
    RECT client{};
    GetClientRect(control, &client);
    FillRect(dc, &client, state.editBackground);
    FrameRect(dc, &client, state.borderBrush);
}

void PaintCombo(HWND control, HDC dc, const DialogState& state) {
    PaintFieldFrame(control, dc, state);
    RECT client{};
    GetClientRect(control, &client);
    const std::wstring text = ComboSelection(control);
    RECT textRect = client;
    textRect.left += state.S(8);
    textRect.right -= state.S(24);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, state.textColor);
    HFONT previous = static_cast<HFONT>(SelectObject(dc, state.font));
    DrawTextW(dc, text.c_str(), -1, &textRect,
              DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_RTLREADING | DT_NOPREFIX);
    SelectObject(dc, previous);

    const int centerX = client.right - state.S(12);
    const int centerY = (client.top + client.bottom) / 2;
    const int half = state.S(4);
    HPEN pen = CreatePen(PS_SOLID, 1, state.mutedColor);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    MoveToEx(dc, centerX - half, centerY - state.S(2), nullptr);
    LineTo(dc, centerX, centerY + state.S(2));
    LineTo(dc, centerX + half, centerY - state.S(2));
    SelectObject(dc, oldPen);
    DeleteObject(pen);

    if (GetFocus() == control) {
        RECT focus = client;
        InflateRect(&focus, -state.S(3), -state.S(3));
        DrawFocusRect(dc, &focus);
    }
}

void PaintEdit(HWND control, HDC dc, const DialogState& state) {
    PaintFieldFrame(control, dc, state);
    RECT client{};
    GetClientRect(control, &client);
    wchar_t text[64]{};
    GetWindowTextW(control, text, static_cast<int>(std::size(text)));
    RECT textRect = client;
    textRect.left += state.S(7);
    textRect.right -= state.S(7);

    const int length = static_cast<int>(wcslen(text));
    SIZE full{};
    HFONT previous = static_cast<HFONT>(SelectObject(dc, state.font));
    GetTextExtentPoint32W(dc, text, length, &full);
    const DWORD selection = static_cast<DWORD>(SendMessageW(control, EM_GETSEL, 0, 0));
    DWORD start = LOWORD(selection);
    DWORD end = HIWORD(selection);
    start = (std::min)(start, static_cast<DWORD>(length));
    end = (std::min)(end, static_cast<DWORD>(length));
    const int textLeft = textRect.right - full.cx;
    if (end > start) {
        SIZE before{};
        SIZE selected{};
        GetTextExtentPoint32W(dc, text, static_cast<int>(start), &before);
        GetTextExtentPoint32W(dc, text, static_cast<int>(end), &selected);
        RECT highlight{textLeft + before.cx, client.top + state.S(3),
                       textLeft + selected.cx, client.bottom - state.S(3)};
        HBRUSH selectionBrush =
            CreateSolidBrush(state.dark ? RGB(69, 97, 126) : RGB(205, 225, 247));
        FillRect(dc, &highlight, selectionBrush);
        DeleteObject(selectionBrush);
    }
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, state.textColor);
    DrawTextW(dc, text, -1, &textRect,
              DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, previous);

    if (GetFocus() == control && start == end) {
        SIZE prefix{};
        GetTextExtentPoint32W(dc, text, static_cast<int>(end), &prefix);
        const int caretX = textLeft + prefix.cx;
        RECT caret{caretX, client.top + state.S(4), caretX + 1, client.bottom - state.S(4)};
        HBRUSH caretBrush = CreateSolidBrush(state.textColor);
        FillRect(dc, &caret, caretBrush);
        DeleteObject(caretBrush);
    }
}

LRESULT CALLBACK ComboSubclassProc(HWND control, UINT message, WPARAM wParam, LPARAM lParam,
                                   UINT_PTR subclassId, DWORD_PTR refData) {
    auto* state = reinterpret_cast<DialogState*>(refData);
    switch (message) {
        case WM_ERASEBKGND: {
            RECT client{};
            GetClientRect(control, &client);
            FillRect(reinterpret_cast<HDC>(wParam), &client, state->editBackground);
            return 1;
        }
        case WM_PAINT: {
            PAINTSTRUCT paint{};
            HDC dc = BeginPaint(control, &paint);
            PaintCombo(control, dc, *state);
            EndPaint(control, &paint);
            return 0;
        }
        case WM_PRINT:
        case WM_PRINTCLIENT:
            PaintCombo(control, reinterpret_cast<HDC>(wParam), *state);
            return 0;
        case WM_SETFOCUS:
        case WM_KILLFOCUS: {
            const LRESULT result = DefSubclassProc(control, message, wParam, lParam);
            InvalidateRect(control, nullptr, FALSE);
            return result;
        }
        case WM_KEYDOWN:
        case WM_LBUTTONDOWN:
        case WM_LBUTTONUP: {
            const LRESULT result = DefSubclassProc(control, message, wParam, lParam);
            InvalidateRect(control, nullptr, FALSE);
            return result;
        }
        case WM_NCDESTROY:
            RemoveWindowSubclass(control, ComboSubclassProc, subclassId);
            break;
        default:
            break;
    }
    return DefSubclassProc(control, message, wParam, lParam);
}

LRESULT CALLBACK EditSubclassProc(HWND control, UINT message, WPARAM wParam, LPARAM lParam,
                                  UINT_PTR subclassId, DWORD_PTR refData) {
    auto* state = reinterpret_cast<DialogState*>(refData);
    switch (message) {
        case WM_ERASEBKGND: {
            RECT client{};
            GetClientRect(control, &client);
            FillRect(reinterpret_cast<HDC>(wParam), &client, state->editBackground);
            return 1;
        }
        case WM_PAINT: {
            PAINTSTRUCT paint{};
            HDC dc = BeginPaint(control, &paint);
            PaintEdit(control, dc, *state);
            EndPaint(control, &paint);
            return 0;
        }
        case WM_PRINT:
        case WM_PRINTCLIENT:
            PaintEdit(control, reinterpret_cast<HDC>(wParam), *state);
            return 0;
        case WM_CHAR:
        case WM_KEYDOWN:
        case WM_PASTE:
        case WM_CUT:
        case WM_CLEAR:
        case WM_UNDO:
        case WM_LBUTTONDOWN:
        case WM_LBUTTONUP:
        case WM_MOUSEMOVE: {
            const LRESULT result = DefSubclassProc(control, message, wParam, lParam);
            InvalidateRect(control, nullptr, FALSE);
            return result;
        }
        case WM_SETFOCUS:
        case WM_KILLFOCUS: {
            const LRESULT result = DefSubclassProc(control, message, wParam, lParam);
            InvalidateRect(control, nullptr, FALSE);
            return result;
        }
        case WM_NCDESTROY:
            RemoveWindowSubclass(control, EditSubclassProc, subclassId);
            break;
        default:
            break;
    }
    return DefSubclassProc(control, message, wParam, lParam);
}

LRESULT CALLBACK SettingsProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

HBRUSH DialogBackground(const DialogState& state) {
    return state.background;
}

void SetControlFont(DialogState& state, HWND control, HFONT font) {
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
}

HWND AddLabel(DialogState& state, const wchar_t* text, int x, int y, int width, int height,
              bool title = false) {
    HWND control = CreateWindowExW(
        WS_EX_RTLREADING, L"STATIC", text,
        WS_CHILD | WS_VISIBLE | SS_RIGHT | SS_CENTERIMAGE | SS_NOPREFIX, state.S(x), state.S(y),
        state.S(width), state.S(height), state.window, nullptr, state.instance, nullptr);
    SetControlFont(state, control, title ? state.titleFont : state.font);
    return control;
}

HWND AddGroup(DialogState& state, int id, const wchar_t* text, int x, int y, int width,
              int height) {
    HWND control = CreateWindowExW(
        WS_EX_RTLREADING, L"BUTTON", text, WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, state.S(x),
        state.S(y), state.S(width), state.S(height), state.window,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), state.instance, nullptr);
    SetControlFont(state, control, state.font);
    return control;
}

HWND AddCheck(DialogState& state, int id, const wchar_t* text, int x, int y, int width,
              int height, bool checked) {
    HWND control = CreateWindowExW(
        WS_EX_RTLREADING, L"BUTTON", text,
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, state.S(x), state.S(y),
        state.S(width), state.S(height), state.window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), state.instance,
        nullptr);
    SetControlFont(state, control, state.font);
    state.SetCheck(control, checked);
    return control;
}

HWND AddCombo(DialogState& state, int id, int x, int y, int width, int height) {
    HWND control = CreateWindowExW(
        WS_EX_RTLREADING, L"COMBOBOX", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST |
            CBS_OWNERDRAWFIXED | CBS_HASSTRINGS,
        state.S(x), state.S(y),
        state.S(width), state.S(height), state.window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), state.instance,
        nullptr);
    SetControlFont(state, control, state.font);
    SetWindowSubclass(control, ComboSubclassProc, kComboSubclassId,
                      reinterpret_cast<DWORD_PTR>(&state));
    return control;
}

HWND AddEdit(DialogState& state, int id, const wchar_t* text, int x, int y, int width,
             int height) {
    HWND control = CreateWindowExW(
        WS_EX_RTLREADING, L"EDIT", text,
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_NUMBER | ES_RIGHT | ES_AUTOHSCROLL, state.S(x),
        state.S(y), state.S(width), state.S(height), state.window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
        state.instance, nullptr);
    SetControlFont(state, control, state.font);
    SetWindowSubclass(control, EditSubclassProc, kEditSubclassId,
                      reinterpret_cast<DWORD_PTR>(&state));
    return control;
}

HWND AddButton(DialogState& state, int id, const wchar_t* text, int x, int y, int width,
               int height, bool defaultButton = false) {
    HWND control = CreateWindowExW(
        0, L"BUTTON", text,
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
        state.S(x), state.S(y), state.S(width), state.S(height), state.window,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), state.instance, nullptr);
    SetControlFont(state, control, state.font);
    return control;
}

void AddComboText(HWND combo, const wchar_t* text) {
    SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text));
}

void SelectCombo(HWND combo, int index) {
    SendMessageW(combo, CB_SETCURSEL, static_cast<WPARAM>(index), 0);
}

void SetControls(DialogState& state, const AppSettings& values) {
    state.SetCheck(state.startup, values.startAtLogon);
    SelectCombo(state.theme, static_cast<int>(values.themeMode));
    SelectCombo(state.accent, (std::max)(0, (std::min)(4, values.accent)));
    SelectCombo(state.fontChoice, values.fontFamily == L"Segoe UI" ? 1 : 0);

    int scaleIndex = 0;
    int bestDistance = 1000;
    for (int index = 0; index < static_cast<int>(std::size(kScaleChoices)); ++index) {
        const int distance = std::abs(kScaleChoices[index] - values.scalePercent);
        if (distance < bestDistance) {
            bestDistance = distance;
            scaleIndex = index;
        }
    }
    SelectCombo(state.scale, scaleIndex);
    state.SetCheck(state.jalali, values.showJalali);
    state.SetCheck(state.gregorian, values.showGregorian);
    state.SetCheck(state.hijri, values.showHijri);
    state.SetCheck(state.occasions, values.showOccasions);
    state.SetCheck(state.holiday, values.showHoliday);
    const std::wstring delay = std::to_wstring(values.hoverDelayMs);
    SetWindowTextW(state.hover, delay.c_str());
}

bool ReadControls(DialogState& state, AppSettings& values) {
    values = state.settings;
    values.startAtLogon = state.IsChecked(state.startup);

    const int theme = static_cast<int>(SendMessageW(state.theme, CB_GETCURSEL, 0, 0));
    values.themeMode = theme == 1 ? ThemeMode::Light
                                  : (theme == 2 ? ThemeMode::Dark : ThemeMode::System);
    values.accent = (std::max)(0, static_cast<int>(SendMessageW(state.accent, CB_GETCURSEL, 0, 0)));
    values.fontFamily = SendMessageW(state.fontChoice, CB_GETCURSEL, 0, 0) == 1 ? L"Segoe UI"
                                                                                 : L"Vazirmatn";

    const int scaleIndex = static_cast<int>(SendMessageW(state.scale, CB_GETCURSEL, 0, 0));
    if (scaleIndex >= 0 && scaleIndex < static_cast<int>(std::size(kScaleChoices))) {
        values.scalePercent = kScaleChoices[scaleIndex];
    }

    values.showJalali = state.IsChecked(state.jalali);
    values.showGregorian = state.IsChecked(state.gregorian);
    values.showHijri = state.IsChecked(state.hijri);
    values.showOccasions = state.IsChecked(state.occasions);
    values.showHoliday = state.IsChecked(state.holiday);

    wchar_t buffer[32]{};
    GetWindowTextW(state.hover, buffer, static_cast<int>(std::size(buffer)));
    wchar_t* end = nullptr;
    const long delay = wcstol(buffer, &end, 10);
    if (end == buffer || *end != L'\0' || delay < 0 || delay > 2000) {
        MessageBoxW(state.window,
                    L"تأخیر نمایش باید عددی بین ۰ تا ۲۰۰۰ میلی‌ثانیه باشد.",
                    L"تنظیمات سه‌گاه", MB_OK | MB_ICONWARNING | 0x00100000);
        SetFocus(state.hover);
        return false;
    }
    values.hoverDelayMs = static_cast<int>(delay);

    if (!values.showJalali && !values.showGregorian && !values.showHijri) {
        MessageBoxW(state.window, L"حداقل یکی از تاریخ‌ها باید روشن بماند.", L"تنظیمات سه‌گاه",
                    MB_OK | MB_ICONWARNING | 0x00100000);
        return false;
    }
    return true;
}

void LoadDialogFonts(DialogState& state) {
    HRSRC resource =
        FindResourceW(state.instance, MAKEINTRESOURCEW(IDR_VAZIRMATN), RT_RCDATA);
    if (resource != nullptr) {
        HGLOBAL loaded = LoadResource(state.instance, resource);
        const void* data = loaded != nullptr ? LockResource(loaded) : nullptr;
        const DWORD size = SizeofResource(state.instance, resource);
        DWORD count = 0;
        if (data != nullptr && size != 0) {
            AddFontMemResourceEx(const_cast<void*>(data), size, nullptr, &count);
        }
    }

    const wchar_t* face = state.fontFamily.empty() ? L"Segoe UI" : state.fontFamily.c_str();
    state.font = CreateFontW(-MulDiv(9, static_cast<int>(state.dpi), 72), 0, 0, 0, FW_NORMAL,
                             FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
    state.titleFont = CreateFontW(-MulDiv(16, static_cast<int>(state.dpi), 72), 0, 0, 0,
                                  FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                  OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                  DEFAULT_PITCH, face);
    state.smallFont = CreateFontW(-MulDiv(8, static_cast<int>(state.dpi), 72), 0, 0, 0, FW_NORMAL,
                                  FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                  CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
}

void CreateControls(DialogState& state) {
    state.background = CreateSolidBrush(state.dark ? RGB(32, 31, 29) : RGB(250, 248, 244));
    state.editBackground = CreateSolidBrush(state.dark ? RGB(42, 40, 37) : RGB(255, 255, 255));
    state.borderBrush = CreateSolidBrush(state.dark ? RGB(82, 76, 68) : RGB(218, 209, 195));
    state.textColor = state.dark ? RGB(246, 241, 232) : RGB(37, 33, 28);
    state.mutedColor = state.dark ? RGB(170, 160, 146) : RGB(110, 102, 92);

    // Header.
    AddLabel(state, L"تنظیمات سه‌گاه", 24, 14, 422, 30, true);
    AddLabel(state, L"ظاهر، تاریخ‌ها و رفتار پنجره را به سلیقه خودتان تنظیم کنید.", 24, 44, 422, 20);
    state.smallFont = state.smallFont != nullptr ? state.smallFont : state.font;

    // Appearance group.
    state.appearanceGroup = AddGroup(state, kAppearanceGroup, L"ظاهر", 18, 76, 434, 174);
    AddLabel(state, L"حالت نمایش", 32, 106, 120, 26);
    state.theme = AddCombo(state, kTheme, 174, 102, 258, 200);
    AddComboText(state.theme, L"خودکار (هماهنگ با ویندوز)");
    AddComboText(state.theme, L"روشن");
    AddComboText(state.theme, L"تیره");

    AddLabel(state, L"رنگ تأکیدی", 32, 140, 120, 26);
    state.accent = AddCombo(state, kAccent, 174, 136, 258, 200);
    for (int index = 0; index < 5; ++index) {
        AddComboText(state.accent, AccentName(index));
    }

    AddLabel(state, L"قلم", 32, 174, 120, 26);
    state.fontChoice = AddCombo(state, kFont, 174, 170, 258, 200);
    AddComboText(state.fontChoice, L"وزیرمتن");
    AddComboText(state.fontChoice, L"سگوئی UI (سیستم)");

    AddLabel(state, L"اندازه پنجره", 32, 208, 120, 26);
    state.scale = AddCombo(state, kScale, 174, 204, 258, 200);
    for (const int choice : kScaleChoices) {
        const std::wstring label = std::to_wstring(choice) + L"٪";
        AddComboText(state.scale, label.c_str());
    }

    // Date and event group.
    state.datesGroup = AddGroup(state, kDatesGroup, L"تاریخ‌ها و رویدادها", 18, 262, 434, 154);
    state.jalali = AddCheck(state, kShowJalali, L"تاریخ شمسی", 32, 290, 120, 26, true);
    state.gregorian = AddCheck(state, kShowGregorian, L"تاریخ میلادی", 164, 290, 120, 26, true);
    state.hijri = AddCheck(state, kShowHijri, L"تاریخ قمری", 296, 290, 120, 26, true);
    state.occasions = AddCheck(state, kShowOccasions, L"نمایش مناسبت‌ها", 32, 326, 180, 26, true);
    state.holiday = AddCheck(state, kShowHoliday, L"نمایش تعطیلات", 240, 326, 180, 26, true);
    AddLabel(state, L"حداقل یکی از سه تاریخ باید روشن بماند.", 32, 356, 390, 22);

    // Behavior group.
    state.behaviorGroup = AddGroup(state, kBehaviorGroup, L"رفتار", 18, 428, 434, 90);
    state.startup = AddCheck(state, kStartup, L"اجرای خودکار همراه با ویندوز", 32, 452, 300, 26,
                            true);
    AddLabel(state, L"تأخیر نمایش", 32, 484, 120, 24);
    state.hover = AddEdit(state, kHoverDelay, L"500", 174, 480, 90, 26);
    AddLabel(state, L"میلی‌ثانیه", 270, 484, 100, 24);

    // Buttons.
    AddButton(state, IDOK, L"ذخیره", 348, 532, 100, 32, true);
    AddButton(state, IDCANCEL, L"انصراف", 238, 532, 100, 32);
    AddButton(state, kReset, L"بازنشانی به پیش‌فرض", 24, 532, 190, 32);
    SendMessageW(state.window, DM_SETDEFID, IDOK, 0);

    if (state.dark) {
        SetWindowTheme(state.theme, nullptr, nullptr);
        SetWindowTheme(state.accent, nullptr, nullptr);
        SetWindowTheme(state.fontChoice, nullptr, nullptr);
        SetWindowTheme(state.scale, nullptr, nullptr);
        SetWindowTheme(state.startup, L"DarkMode_Explorer", nullptr);
        SetWindowTheme(state.jalali, L"DarkMode_Explorer", nullptr);
        SetWindowTheme(state.gregorian, L"DarkMode_Explorer", nullptr);
        SetWindowTheme(state.hijri, L"DarkMode_Explorer", nullptr);
        SetWindowTheme(state.occasions, L"DarkMode_Explorer", nullptr);
        SetWindowTheme(state.holiday, L"DarkMode_Explorer", nullptr);
        SetWindowTheme(state.hover, nullptr, nullptr);
    }

    SetControls(state, state.settings);
}

void CleanupDialog(DialogState& state) {
    if (state.background != nullptr) {
        DeleteObject(state.background);
        state.background = nullptr;
    }
    if (state.editBackground != nullptr) {
        DeleteObject(state.editBackground);
        state.editBackground = nullptr;
    }
    if (state.borderBrush != nullptr) {
        DeleteObject(state.borderBrush);
        state.borderBrush = nullptr;
    }
    if (state.font != nullptr) {
        DeleteObject(state.font);
        state.font = nullptr;
    }
    if (state.titleFont != nullptr) {
        DeleteObject(state.titleFont);
        state.titleFont = nullptr;
    }
    if (state.smallFont != nullptr) {
        DeleteObject(state.smallFont);
        state.smallFont = nullptr;
    }
}

LRESULT CALLBACK SettingsProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    DialogState* state = reinterpret_cast<DialogState*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        CREATESTRUCTW* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        state = static_cast<DialogState*>(create->lpCreateParams);
        if (state != nullptr) {
            state->window = window;
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
        }
    }
    if (state == nullptr) {
        return DefWindowProcW(window, message, wParam, lParam);
    }

    switch (message) {
        case WM_ERASEBKGND: {
            RECT client{};
            GetClientRect(window, &client);
            FillRect(reinterpret_cast<HDC>(wParam), &client, state->background);
            return 1;
        }
        case WM_PAINT: {
            PAINTSTRUCT paint{};
            HDC dc = BeginPaint(window, &paint);
            RECT client{};
            GetClientRect(window, &client);
            FillRect(dc, &client, state->background);
            EndPaint(window, &paint);
            return 0;
        }
        case WM_CTLCOLORSTATIC: {
            HDC dc = reinterpret_cast<HDC>(wParam);
            HWND control = reinterpret_cast<HWND>(lParam);
            const HWND parent = control != nullptr ? GetParent(control) : nullptr;
            const bool comboChild = parent != nullptr &&
                                    (parent == state->theme || parent == state->accent ||
                                     parent == state->fontChoice || parent == state->scale);
            SetTextColor(dc, state->textColor);
            if (comboChild) {
                SetBkColor(dc, state->dark ? RGB(42, 40, 37) : RGB(255, 255, 255));
                SetBkMode(dc, OPAQUE);
                return reinterpret_cast<LRESULT>(state->editBackground);
            }
            SetBkColor(dc, state->dark ? RGB(32, 31, 29) : RGB(250, 248, 244));
            SetBkMode(dc, OPAQUE);
            return reinterpret_cast<LRESULT>(state->background);
        }
        case WM_CTLCOLORBTN: {
            HDC dc = reinterpret_cast<HDC>(wParam);
            SetTextColor(dc, state->textColor);
            SetBkColor(dc, state->dark ? RGB(32, 31, 29) : RGB(250, 248, 244));
            SetBkMode(dc, OPAQUE);
            return reinterpret_cast<LRESULT>(state->background);
        }
        case WM_CTLCOLOREDIT: {
            HDC dc = reinterpret_cast<HDC>(wParam);
            SetTextColor(dc, state->textColor);
            SetBkColor(dc, state->dark ? RGB(42, 40, 37) : RGB(255, 255, 255));
            SetBkMode(dc, OPAQUE);
            return reinterpret_cast<LRESULT>(state->editBackground);
        }
        case WM_CTLCOLORLISTBOX: {
            HDC dc = reinterpret_cast<HDC>(wParam);
            SetTextColor(dc, state->textColor);
            SetBkColor(dc, state->dark ? RGB(42, 40, 37) : RGB(255, 255, 255));
            SetBkMode(dc, OPAQUE);
            return reinterpret_cast<LRESULT>(state->editBackground);
        }
        case WM_DRAWITEM: {
            const auto* draw = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
            if (draw == nullptr) {
                break;
            }
            if (draw->CtlID == IDOK || draw->CtlID == IDCANCEL || draw->CtlID == kReset) {
                const bool primary = draw->CtlID == IDOK;
                const bool pressed = (draw->itemState & ODS_SELECTED) != 0;
                COLORREF fill = state->dark ? RGB(42, 40, 37) : RGB(255, 255, 255);
                COLORREF text = state->textColor;
                if (primary) {
                    fill = state->dark ? RGB(232, 170, 98) : RGB(150, 94, 42);
                    text = state->dark ? RGB(28, 25, 21) : RGB(255, 255, 255);
                }
                if (pressed) {
                    fill = state->dark ? RGB(64, 59, 52) : RGB(236, 229, 217);
                    if (primary) {
                        fill = state->dark ? RGB(205, 146, 77) : RGB(122, 73, 29);
                    }
                }
                HBRUSH fillBrush = CreateSolidBrush(fill);
                HPEN outlinePen = CreatePen(PS_SOLID, 1,
                                             state->dark ? RGB(96, 88, 77) : RGB(205, 195, 180));
                HGDIOBJ oldBrush = SelectObject(draw->hDC, fillBrush);
                HGDIOBJ oldPen = SelectObject(draw->hDC, outlinePen);
                RoundRect(draw->hDC, draw->rcItem.left, draw->rcItem.top, draw->rcItem.right,
                          draw->rcItem.bottom, state->S(8), state->S(8));
                SelectObject(draw->hDC, oldPen);
                SelectObject(draw->hDC, oldBrush);
                wchar_t caption[128]{};
                GetWindowTextW(draw->hwndItem, caption, static_cast<int>(std::size(caption)));
                SetBkMode(draw->hDC, TRANSPARENT);
                SetTextColor(draw->hDC, text);
                HFONT oldFont = static_cast<HFONT>(SelectObject(draw->hDC, state->font));
                RECT textRect = draw->rcItem;
                DrawTextW(draw->hDC, caption, -1, &textRect,
                          DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_RTLREADING | DT_NOPREFIX);
                SelectObject(draw->hDC, oldFont);
                DeleteObject(fillBrush);
                DeleteObject(outlinePen);
                return TRUE;
            }
            if (draw->CtlID == kTheme || draw->CtlID == kAccent ||
                draw->CtlID == kFont || draw->CtlID == kScale) {
                if (draw->itemID == static_cast<UINT>(-1)) {
                    return TRUE;
                }
                wchar_t item[256]{};
                SendMessageW(draw->hwndItem, CB_GETLBTEXT, draw->itemID,
                             reinterpret_cast<LPARAM>(item));
                const bool selected = (draw->itemState & ODS_SELECTED) != 0;
                HBRUSH background = CreateSolidBrush(
                    selected ? AccentColor(state->settings.accent, state->dark)
                             : (state->dark ? RGB(42, 40, 37) : RGB(255, 255, 255)));
                FillRect(draw->hDC, &draw->rcItem, background);
                DeleteObject(background);
                SetBkMode(draw->hDC, TRANSPARENT);
                SetTextColor(draw->hDC,
                             selected ? (state->dark ? RGB(28, 25, 21) : RGB(255, 255, 255))
                                      : state->textColor);
                HFONT oldItemFont = static_cast<HFONT>(SelectObject(draw->hDC, state->font));
                RECT itemRect = draw->rcItem;
                itemRect.left += state->S(8);
                itemRect.right -= state->S(8);
                DrawTextW(draw->hDC, item, -1, &itemRect,
                          DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_RTLREADING | DT_NOPREFIX);
                SelectObject(draw->hDC, oldItemFont);
                return TRUE;
            }
            if (draw->CtlID < kAppearanceGroup || draw->CtlID > kBehaviorGroup) {
                break;
            }
            RECT box = draw->rcItem;
            FillRect(draw->hDC, &box, state->background);
            FrameRect(draw->hDC, &box, state->borderBrush);
            wchar_t title[128]{};
            GetWindowTextW(draw->hwndItem, title, static_cast<int>(std::size(title)));
            RECT titleRect = box;
            titleRect.left = box.right - state->S(210);
            titleRect.right = box.right - state->S(10);
            titleRect.top = box.top;
            titleRect.bottom = box.top + state->S(20);
            FillRect(draw->hDC, &titleRect, state->background);
            SetBkMode(draw->hDC, TRANSPARENT);
            SetTextColor(draw->hDC, state->mutedColor);
            HFONT previous = static_cast<HFONT>(SelectObject(draw->hDC, state->font));
            DrawTextW(draw->hDC, title, -1, &titleRect,
                      DT_RIGHT | DT_SINGLELINE | DT_VCENTER | DT_RTLREADING | DT_NOPREFIX);
            SelectObject(draw->hDC, previous);
            return TRUE;
        }
        case WM_MEASUREITEM: {
            auto* measure = reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
            if (measure != nullptr && measure->CtlType == ODT_COMBOBOX) {
                measure->itemHeight = static_cast<UINT>(state->S(24));
                return TRUE;
            }
            break;
        }
        case WM_COMMAND: {
            const int id = LOWORD(wParam);
            const int notification = HIWORD(wParam);
            if (notification == CBN_SELCHANGE && lParam != 0) {
                InvalidateRect(reinterpret_cast<HWND>(lParam), nullptr, FALSE);
                return 0;
            }
            if (notification == EN_CHANGE && lParam != 0) {
                InvalidateRect(reinterpret_cast<HWND>(lParam), nullptr, FALSE);
                return 0;
            }
            if (id == IDOK) {
                AppSettings values;
                if (ReadControls(*state, values)) {
                    if (state->result != nullptr) {
                        *state->result = values;
                    }
                    state->accepted = true;
                    DestroyWindow(window);
                }
                return 0;
            }
            if (id == IDCANCEL) {
                DestroyWindow(window);
                return 0;
            }
            if (id == kReset) {
                SetControls(*state, AppSettings{});
                return 0;
            }
            break;
        }
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                DestroyWindow(window);
                return 0;
            }
            break;
        case WM_CLOSE:
            DestroyWindow(window);
            return 0;
        case WM_DESTROY:
            state->done = true;
            state->window = nullptr;
            return 0;
        default:
            break;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

}  // namespace

bool ShowSettingsDialog(HWND owner, HINSTANCE instance, const AppSettings& current,
                        AppSettings& result, const std::wstring& fontFamily) {
    if (instance == nullptr) {
        return false;
    }

    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = SettingsProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.lpszClassName = kSettingsClass;
    windowClass.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_APP_ICON));
    windowClass.hIconSm = windowClass.hIcon;
    if (RegisterClassExW(&windowClass) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return false;
    }

    DialogState state;
    state.instance = instance;
    state.owner = owner;
    state.settings = current;
    state.result = &result;
    state.fontFamily = fontFamily;
    state.dpi = owner != nullptr ? GetDpiForWindow(owner) : GetDpiForSystem();
    if (state.dpi == 0) {
        state.dpi = 96;
    }
    state.dark = ResolveTheme(current).dark;

    const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
    const DWORD extendedStyle = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT;
    RECT rectangle{0, 0, state.S(470), state.S(575)};
    AdjustWindowRectExForDpi(&rectangle, style, FALSE, extendedStyle, state.dpi);
    const int width = rectangle.right - rectangle.left;
    const int height = rectangle.bottom - rectangle.top;

    RECT work{};
    HMONITOR monitor = MonitorFromWindow(owner != nullptr ? owner : GetDesktopWindow(),
                                         MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (monitor != nullptr && GetMonitorInfoW(monitor, &info) != 0) {
        work = info.rcWork;
    } else {
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    }

    HWND window = CreateWindowExW(
        extendedStyle, kSettingsClass, L"تنظیمات سه‌گاه", style,
        work.left + ((work.right - work.left) - width) / 2,
        work.top + ((work.bottom - work.top) - height) / 2, width, height, owner, nullptr, instance,
        &state);
    if (window == nullptr) {
        return false;
    }

    LoadDialogFonts(state);
    CreateControls(state);

    const BOOL dark = state.dark ? TRUE : FALSE;
    DwmSetWindowAttribute(window, 20, &dark, sizeof(dark));

    ShowWindow(window, SW_SHOWNORMAL);
    UpdateWindow(window);
    if (owner != nullptr) {
        EnableWindow(owner, FALSE);
    }

    MSG message{};
    bool quit = false;
    while (!state.done && GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(window, &message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    if (message.message == WM_QUIT) {
        quit = true;
    }
    if (owner != nullptr) {
        EnableWindow(owner, TRUE);
        SetForegroundWindow(owner);
    }
    CleanupDialog(state);
    if (quit) {
        PostQuitMessage(static_cast<int>(message.wParam));
    }
    return state.accepted;
}

}  // namespace segah