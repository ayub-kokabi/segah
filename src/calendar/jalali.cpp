#include "jalali.hpp"

#include <array>
#include <cstdio>

namespace segah {
namespace {

constexpr std::array<int, 12> kGregorianMonthDays = {
    31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31,
};
constexpr std::array<int, 12> kJalaliMonthDays = {31, 31, 31, 31, 31, 31, 30, 30, 30, 30, 30, 29};
constexpr wchar_t kPersianDigits[] = L"۰۱۲۳۴۵۶۷۸۹";

bool IsGregorianLeap(int year) {
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

bool IsValidGregorianDate(int year, int month, int day) {
    if (year < 1600 || year > 9999 || month < 1 || month > 12 || day < 1) {
        return false;
    }
    int maxDay = kGregorianMonthDays[static_cast<size_t>(month - 1)];
    if (month == 2 && IsGregorianLeap(year)) {
        maxDay = 29;
    }
    return day <= maxDay;
}

int JalaliDayNumber(int year, int month, int day) {
    const int jy = year - 979;
    const int jm = month - 1;
    const int jd = day - 1;
    int dayNo = (365 * jy) + ((jy / 33) * 8) + (((jy % 33) + 3) / 4);
    for (int i = 0; i < jm; ++i) {
        dayNo += kJalaliMonthDays[static_cast<size_t>(i)];
    }
    return dayNo + jd;
}

}  // namespace

Date GregorianToJalali(int year, int month, int day) {
    if (!IsValidGregorianDate(year, month, day)) {
        return {};
    }

    const int gy = year - 1600;
    const int gm = month - 1;
    const int gd = day - 1;

    int gregorianDayNumber = (365 * gy) + ((gy + 3) / 4) - ((gy + 99) / 100) + ((gy + 399) / 400);
    for (int i = 0; i < gm; ++i) {
        gregorianDayNumber += kGregorianMonthDays[static_cast<size_t>(i)];
    }
    if (gm > 1 && IsGregorianLeap(year)) {
        ++gregorianDayNumber;
    }
    gregorianDayNumber += gd;

    int jalaliDayNumber = gregorianDayNumber - 79;
    const int cycle = jalaliDayNumber / 12053;
    jalaliDayNumber %= 12053;

    int jalaliYear = 979 + (33 * cycle) + (4 * (jalaliDayNumber / 1461));
    jalaliDayNumber %= 1461;
    if (jalaliDayNumber >= 366) {
        jalaliYear += (jalaliDayNumber - 1) / 365;
        jalaliDayNumber = (jalaliDayNumber - 1) % 365;
    }

    int jalaliMonth = 0;
    while (jalaliMonth < 11 &&
           jalaliDayNumber >= kJalaliMonthDays[static_cast<size_t>(jalaliMonth)]) {
        jalaliDayNumber -= kJalaliMonthDays[static_cast<size_t>(jalaliMonth)];
        ++jalaliMonth;
    }

    return {jalaliYear, jalaliMonth + 1, jalaliDayNumber + 1};
}

bool IsJalaliLeapYear(int year) {
    if (year < 979 || year > 9377) {
        return false;
    }
    return (JalaliDayNumber(year + 1, 1, 1) - JalaliDayNumber(year, 1, 1)) == 366;
}

int JalaliDaysInMonth(int year, int month) {
    if (month < 1 || month > 12) {
        return 0;
    }
    if (month == 12 && IsJalaliLeapYear(year)) {
        return 30;
    }
    return kJalaliMonthDays[static_cast<size_t>(month - 1)];
}

Date JalaliToGregorian(int year, int month, int day) {
    if (year < 979 || year > 9377 || month < 1 || month > 12 || day < 1 ||
        day > JalaliDaysInMonth(year, month)) {
        return {};
    }

    int gdn = JalaliDayNumber(year, month, day) + 79;
    int gy = 1600 + (400 * (gdn / 146097));
    gdn %= 146097;

    bool leap = true;
    if (gdn >= 36525) {
        --gdn;
        gy += 100 * (gdn / 36524);
        gdn %= 36524;
        if (gdn >= 365) {
            ++gdn;
        } else {
            leap = false;
        }
    }

    gy += 4 * (gdn / 1461);
    gdn %= 1461;

    if (gdn >= 366) {
        leap = false;
        --gdn;
        gy += gdn / 365;
        gdn %= 365;
    }

    int gm = 0;
    while (gm < 12) {
        const int monthDays =
            kGregorianMonthDays[static_cast<size_t>(gm)] + ((gm == 1 && leap) ? 1 : 0);
        if (gdn < monthDays) {
            break;
        }
        gdn -= monthDays;
        ++gm;
    }

    return {gy, gm + 1, gdn + 1};
}

Date GregorianToHijri(int year, int month, int day) {
    if (!IsValidGregorianDate(year, month, day)) {
        return {};
    }

    const long long a = (14 - month) / 12;
    const long long y = year + 4800 - a;
    const long long m = month + (12 * a) - 3;
    const long long julianDay =
        day + (((153 * m) + 2) / 5) + (365 * y) + (y / 4) - (y / 100) + (y / 400) - 32045;

    long long l = julianDay - 1948440 + 10632;
    const long long n = (l - 1) / 10631;
    l = l - (10631 * n) + 354;
    const long long j =
        (((10985 - l) / 5316) * ((50 * l) / 17719)) + ((l / 5670) * ((43 * l) / 15238));
    l = l - (((30 - j) / 15) * ((17719 * j) / 50)) - ((j / 16) * ((15238 * j) / 43)) + 29;

    const long long hijriMonth = (24 * l) / 709;
    const long long hijriDay = l - ((709 * hijriMonth) / 24);
    const long long hijriYear = (30 * n) + j - 30;
    if (hijriYear <= 0 || hijriMonth < 1 || hijriMonth > 12 || hijriDay < 1 || hijriDay > 30) {
        return {};
    }
    return {static_cast<int>(hijriYear), static_cast<int>(hijriMonth), static_cast<int>(hijriDay)};
}

int GregorianDayOfWeek(const Date& date) {
    if (date.month < 1 || date.month > 12 || date.day < 1 || date.day > 31) {
        return -1;
    }
    static constexpr int kMonthOffsets[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    int year = date.year;
    if (date.month < 3) {
        --year;
    }
    return (year + (year / 4) - (year / 100) + (year / 400) + kMonthOffsets[date.month - 1] +
            date.day) %
           7;
}

int JalaliWeekdayIndex(const Date& gregorian) {
    const int dow = GregorianDayOfWeek(gregorian);
    if (dow < 0) {
        return -1;
    }
    // Gregorian: 0=Sun..5=Fri, 6=Sat -> Persian: 0=Sat, 1=Sun..6=Fri
    return (dow + 1) % 7;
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

std::wstring GregorianMonthName(int month) {
    static const wchar_t* const kNames[] = {
        L"ژانویه", L"فوریه", L"مارس",    L"آوریل", L"مه",     L"ژوئن",
        L"ژوئیه",  L"اوت",   L"سپتامبر", L"اکتبر", L"نوامبر", L"دسامبر",
    };
    if (month < 1 || month > 12) {
        return {};
    }
    return kNames[month - 1];
}

std::wstring HijriMonthName(int month) {
    static const wchar_t* const kNames[] = {
        L"محرم",
        L"صفر",
        L"ربیع‌الاول",
        L"ربیع‌الثانی",
        L"جمادی‌الاول",
        L"جمادی‌الثانی",
        L"رجب",
        L"شعبان",
        L"رمضان",
        L"شوال",
        L"ذی‌القعده",
        L"ذی‌الحجه",
    };
    if (month < 1 || month > 12) {
        return {};
    }
    return kNames[month - 1];
}

std::wstring PersianWeekdayName(const Date& gregorian) {
    static const wchar_t* const kNames[] = {
        L"یک‌شنبه",
        L"دوشنبه",
        L"سه‌شنبه",
        L"چهارشنبه",
        L"پنج‌شنبه",
        L"جمعه",
        L"شنبه",
    };
    const int index = GregorianDayOfWeek(gregorian);
    if (index < 0 || index > 6) {
        return {};
    }
    return kNames[index];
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

}  // namespace segah
