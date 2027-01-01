#pragma once

#include <string>
#include <string_view>

namespace segah {

struct Date {
    int year = 0;
    int month = 0;
    int day = 0;
};

int PackDate(const Date& date);
Date UnpackDate(int packed);
bool IsFriday(const Date& gregorian);
int DayOfWeek(const Date& gregorian);
Date AddDays(const Date& date, int days);
std::wstring FormatDate(const Date& date);
std::wstring ToPersianDigits(std::wstring_view text);
std::wstring JalaliMonthName(int month);

}
