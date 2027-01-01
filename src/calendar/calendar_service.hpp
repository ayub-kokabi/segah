#pragma once

#include <windows.h>

#include <algorithm>

#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "jalali.hpp"

namespace segah {

struct Occasion {
    std::wstring text;

    bool holiday = false;
};

inline void SortOccasions(std::vector<Occasion>& occasions) {
    std::stable_sort(occasions.begin(), occasions.end(),
                     [](const Occasion& a, const Occasion& b) {
                         return a.holiday && !b.holiday;
                     });
}

struct CalendarSnapshot {
    bool valid = false;
    Date jalali{};
    Date gregorian{};
    Date hijri{};
    std::vector<Occasion> occasions;
    bool holiday = false;
};

struct CityInfo {
    int id = 0;
    std::wstring name;
};

struct PrayerTimes {
    bool valid = false;
    int fajr = -1;
    int sunrise = -1;
    int dhuhr = -1;
    int sunset = -1;
    int maghrib = -1;
    int midnight = -1;
};

class CalendarService {
public:
    CalendarService();
    ~CalendarService();

    CalendarService(const CalendarService&) = delete;
    CalendarService& operator=(const CalendarService&) = delete;

    void RequestToday();
    CalendarSnapshot Snapshot() const;

    void RequestCities();
    std::vector<CityInfo> Cities() const;

    void RequestPrayerTimes(const std::wstring& cityName, const Date& gToday,
                            const Date& gNextDate);

    PrayerTimes PrayerSnapshot() const;

    PrayerTimes PrayerNextSnapshot() const;

private:
    mutable std::mutex mutex_;
    CalendarSnapshot snapshot_;

    Date todayKey_{};
    ULONGLONG todayStamp_ = 0;
    bool todayAttempted_ = false;

    bool citiesRequested_ = false;
    ULONGLONG citiesStamp_ = 0;
    std::vector<CityInfo> cities_;

    std::wstring prayerSlug_;
    Date prayerDate_{};
    Date prayerNextDate_{};
    ULONGLONG prayerTryTick_ = 0;
    PrayerTimes prayer_;
    PrayerTimes prayerNext_;
};

}
