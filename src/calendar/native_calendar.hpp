#pragma once

#include <string>
#include <vector>

#include "calendar_service.hpp"
#include "jalali.hpp"

namespace segah {

struct PrayerAnnouncement {
    bool visible = false;
    bool alert = false;
    std::wstring text;
    int icon = -1;
};

struct PopoverContent {
    Date jalali{};
    Date gregorian{};
    Date hijri{};
    bool hasHijri = false;
    bool showHijri = false;
    std::wstring jalaliMonthName;
    std::wstring gregorianMonthName;
    std::wstring hijriMonthName;

    std::wstring weekday;

    std::vector<Occasion> occasions;
    bool holiday = false;
    bool hasData = false;
    bool holidaysOnly = false;
    PrayerAnnouncement prayer;
    PrayerTimes prayerTimes{};
    std::wstring prayerCity;
};

PopoverContent MakePopoverContent(const CalendarSnapshot& snapshot);

}
