#include "jalali.hpp"

#include <windows.h>

#include <cstdio>

namespace segah {
namespace {

constexpr wchar_t kPersianDigits[] = L"۰۱۲۳۴۵۶۷۸۹";

}

int PackDate(const Date& date) {
    return date.year * 10000 + date.month * 100 + date.day;
}

Date UnpackDate(int packed) {
    return {packed / 10000, (packed / 100) % 100, packed % 100};
}

int DayOfWeek(const Date& g) {
    if (g.month < 1 || g.month > 12 || g.day < 1 || g.day > 31) {
        return -1;
    }
    static const int kMonthOffsets[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    int year = g.year;
    if (g.month < 3) {
        --year;
    }
    return (year + (year / 4) - (year / 100) + (year / 400) + kMonthOffsets[g.month - 1] +
            g.day) %
           7;
}

bool IsFriday(const Date& g) {
    return DayOfWeek(g) == 5;
}

Date AddDays(const Date& date, int days) {
    SYSTEMTIME time{};
    time.wYear = static_cast<WORD>(date.year);
    time.wMonth = static_cast<WORD>(date.month);
    time.wDay = static_cast<WORD>(date.day);
    time.wHour = 12;
    FILETIME file{};
    SystemTimeToFileTime(&time, &file);
    ULARGE_INTEGER ticks{};
    ticks.LowPart = file.dwLowDateTime;
    ticks.HighPart = file.dwHighDateTime;
    ticks.QuadPart += static_cast<LONGLONG>(days) * 864000000000LL;
    file.dwLowDateTime = ticks.LowPart;
    file.dwHighDateTime = ticks.HighPart;
    FileTimeToSystemTime(&file, &time);
    return {time.wYear, time.wMonth, time.wDay};
}

std::wstring FormatDate(const Date& date) {
    wchar_t buffer[32] = {};
    swprintf_s(buffer, L"%04d/%02d/%02d", date.year, date.month, date.day);
    return buffer;
}

std::wstring ToPersianDigits(std::wstring_view text) {
    std::wstring result;
    result.reserve(text.size());
    for (wchar_t const ch : text) {
        if (ch >= L'0' && ch <= L'9') {
            result.push_back(kPersianDigits[ch - L'0']);
        } else {
            result.push_back(ch);
        }
    }
    return result;
}

std::wstring JalaliMonthName(int month) {
    static const wchar_t* const kNames[] = {
        L"فروردین", L"اردیبهشت", L"خرداد", L"تیر", L"مرداد", L"شهریور",
        L"مهر",     L"آبان",     L"آذر",   L"دی",  L"بهمن",  L"اسفند",
    };
    if (month < 1 || month > 12) {
        return {};
    }
    return kNames[month - 1];
}

}
