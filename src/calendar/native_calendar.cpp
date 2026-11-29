#include "native_calendar.hpp"
#include <windows.h>

#include "jalali.hpp"

namespace segah {
namespace {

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

bool SameDate(const Date& a, const Date& b) {
    return a.year == b.year && a.month == b.month && a.day == b.day;
}

// Sakamoto's day-of-week; 0 is Sunday.
int DayOfWeek(const Date& date) {
    if (date.month < 1 || date.month > 12 || date.day < 1 || date.day > 31) {
        return -1;
    }
    static const int kMonthOffsets[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    int year = date.year;
    if (date.month < 3) {
        --year;
    }
    return (year + (year / 4) - (year / 100) + (year / 400) + kMonthOffsets[date.month - 1] +
            date.day) %
           7;
}

std::wstring WeekdayName(const Date& date) {
    static const wchar_t* const kNames[] = {
        L"یک‌شنبه",
        L"دوشنبه",
        L"سه‌شنبه",
        L"چهارشنبه",
        L"پنج‌شنبه",
        L"جمعه",
        L"شنبه",
    };
    const int index = DayOfWeek(date);
    if (index < 0 || index > 6) {
        return {};
    }
    return kNames[index];
}

Date LocalGregorian() {
    SYSTEMTIME localTime{};
    GetLocalTime(&localTime);
    return Date{
        static_cast<int>(localTime.wYear),
        static_cast<int>(localTime.wMonth),
        static_cast<int>(localTime.wDay),
    };
}

}  // namespace

PopoverContent MakeLocalPopoverContent() {
    PopoverContent content;
    content.gregorian = LocalGregorian();
    content.jalali =
        GregorianToJalali(content.gregorian.year, content.gregorian.month, content.gregorian.day);
    content.jalaliMonthName = JalaliMonthName(content.jalali.month);
    content.gregorianMonthName = GregorianMonthName(content.gregorian.month);
    content.weekday = WeekdayName(content.gregorian);
    content.hijri =
        GregorianToHijri(content.gregorian.year, content.gregorian.month, content.gregorian.day);
    content.hasHijri = content.hijri.year > 0;
    content.hijriMonthName = HijriMonthName(content.hijri.month);
    return content;
}

PopoverContent MakePopoverContent(const CalendarSnapshot& snapshot) {
    PopoverContent content = MakeLocalPopoverContent();
    // Trust the snapshot only when it describes today's physical day. The
    // Gregorian date is the reliable anchor; the Jalali conversion is local.
    if (!snapshot.valid || !SameDate(snapshot.gregorian, content.gregorian)) {
        return content;
    }
    content.jalali = snapshot.jalali;
    content.gregorian = snapshot.gregorian;
    content.jalaliMonthName = snapshot.jalaliMonthName.empty()
                                  ? JalaliMonthName(snapshot.jalali.month)
                                  : snapshot.jalaliMonthName;
    content.gregorianMonthName = GregorianMonthName(snapshot.gregorian.month);
    // The API sometimes has no moon block for a day; keep the locally
    // calculated Hijri date in that case instead of hiding the row.
    if (snapshot.hijri.year > 0) {
        content.hijri = snapshot.hijri;
        content.hasHijri = true;
        content.hijriMonthName = snapshot.hijriMonthName.empty()
                                     ? HijriMonthName(snapshot.hijri.month)
                                     : snapshot.hijriMonthName;
    }
    content.weekday = WeekdayName(content.gregorian);
    content.occasions = snapshot.occasions;
    content.holiday = snapshot.holiday;
    content.holidayKnown = true;
    content.fromApi = true;
    return content;
}

void ApplyLanguage(PopoverContent& content, bool english) {
    if (!english) {
        return;
    }
    static const wchar_t* const kWeekdays[] = {L"Sunday",   L"Monday", L"Tuesday", L"Wednesday",
                                               L"Thursday", L"Friday", L"Saturday"};
    static const wchar_t* const kGregorianMonths[] = {
        L"January", L"February", L"March",     L"April",   L"May",      L"June",
        L"July",    L"August",   L"September", L"October", L"November", L"December"};
    static const wchar_t* const kJalaliMonths[] = {
        L"Farvardin", L"Ordibehesht", L"Khordad", L"Tir",     L"Mordad", L"Shahrivar",
        L"Mehr",      L"Aban",        L"Azar",    L"Dey",     L"Bahman", L"Esfand"};
    static const wchar_t* const kHijriMonths[] = {
        L"Muharram",         L"Safar",          L"Rabi al-awwal", L"Rabi al-thani",
        L"Jumada al-awwal",  L"Jumada al-thani", L"Rajab",         L"Sha'ban",
        L"Ramadan",          L"Shawwal",        L"Dhu al-Qi'dah", L"Dhu al-Hijjah"};

    const int weekday = DayOfWeek(content.gregorian);
    if (weekday >= 0 && weekday <= 6) {
        content.weekday = kWeekdays[weekday];
    }
    if (content.gregorian.month >= 1 && content.gregorian.month <= 12) {
        content.gregorianMonthName = kGregorianMonths[content.gregorian.month - 1];
    }
    if (content.jalali.month >= 1 && content.jalali.month <= 12) {
        content.jalaliMonthName = kJalaliMonths[content.jalali.month - 1];
    }
    if (content.hijri.month >= 1 && content.hijri.month <= 12) {
        content.hijriMonthName = kHijriMonths[content.hijri.month - 1];
    }
}

}  // namespace segah
