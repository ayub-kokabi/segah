#include "native_calendar.hpp"
#include <windows.h>

#include "jalali.hpp"

namespace segah {
namespace {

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

}

PopoverContent MakePopoverContent(const CalendarSnapshot& snapshot) {
    PopoverContent content;
    if (!snapshot.valid) {
        return content;
    }
    content.jalali = snapshot.jalali;
    content.gregorian = snapshot.gregorian;
    content.hijri = snapshot.hijri;
    content.jalaliMonthName = JalaliMonthName(snapshot.jalali.month);
    content.gregorianMonthName = GregorianMonthName(snapshot.gregorian.month);
    content.hasHijri = snapshot.hijri.year > 0;
    content.hijriMonthName = HijriMonthName(snapshot.hijri.month);
    content.weekday = WeekdayName(content.gregorian);
    content.occasions = snapshot.occasions;
    content.holiday = snapshot.holiday;
    content.hasData = true;
    return content;
}

}
