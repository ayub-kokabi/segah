#pragma once

#include <string>
#include <string_view>

namespace segah {

struct Date {
    int year = 0;
    int month = 0;
    int day = 0;
};

// Converts a Gregorian date to the arithmetic Jalali (Solar Hijri) calendar.
// Valid for the range used by Windows taskbar dates. Returns {0, 0, 0} for
// invalid input.
Date GregorianToJalali(int year, int month, int day);

// Converts a Jalali (Solar Hijri) date back to the Gregorian calendar.
// Exact inverse of GregorianToJalali. Returns {0, 0, 0} for invalid input.
Date JalaliToGregorian(int year, int month, int day);

// Returns true if the given Jalali year is a leap year (Esfand has 30 days).
bool IsJalaliLeapYear(int year);

// Returns the number of days in the given Jalali month (29, 30, or 31).
int JalaliDaysInMonth(int year, int month);

// Converts a Gregorian date to the tabular (arithmetic) Hijri calendar. This is
// only an approximation of the observed Umm al-Qura calendar that the API
// returns: it can be one day off, which is the best a local calculation can do
// without the moon-sighting tables. Returns {0, 0, 0} for invalid input.
Date GregorianToHijri(int year, int month, int day);

// Returns day of week for a Gregorian date: 0 = Sunday .. 6 = Saturday, or -1.
int GregorianDayOfWeek(const Date& date);

// Returns Persian week index for a Gregorian date: 0 = Saturday (شنبه) ..
// 6 = Friday (جمعه), or -1 on invalid input.
int JalaliWeekdayIndex(const Date& gregorian);

std::wstring JalaliMonthName(int month);
std::wstring GregorianMonthName(int month);
std::wstring HijriMonthName(int month);
std::wstring PersianWeekdayName(const Date& gregorian);

// Formats a date as yyyy/MM/dd with ASCII digits.
std::wstring FormatDate(const Date& date);

// Replaces ASCII digits with Persian digits. Other characters are unchanged.
std::wstring ToPersianDigits(std::wstring_view text);

}  // namespace segah
