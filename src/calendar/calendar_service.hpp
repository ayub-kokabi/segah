#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "jalali.hpp"

namespace segah {

// One of the day's events exactly as time.ir lists it, together with the
// address of its own page on the site.
struct Occasion {
    std::wstring text;
    std::wstring url;
    // True when the site's item carries the "__holiday" class, i.e. the day is
    // an official holiday and this occasion is the reason.
    bool holiday = false;
};

struct CalendarSnapshot {
    bool valid = false;
    Date jalali{};
    Date gregorian{};
    Date hijri{};
    std::wstring jalaliMonthName;
    std::wstring hijriMonthName;
    std::vector<Occasion> occasions;
    bool holiday = false;
};

// One day's occasions and official holiday flag scraped from time.ir/event-year.
struct DaySiteData {
    bool holiday = false;
    std::vector<Occasion> occasions;
};

// Full 12-month calendar data for one Jalali year scraped from time.ir/event-year.
struct YearCalendarData {
    bool valid = false;
    int year = 0;
    // Indexed by (month - 1) * 31 + (day - 1), total 372 slots.
    std::vector<DaySiteData> days;

    const DaySiteData* FindDay(int month, int day) const {
        if (!valid || month < 1 || month > 12 || day < 1 || day > 31) {
            return nullptr;
        }
        const size_t idx = static_cast<size_t>((month - 1) * 31 + (day - 1));
        if (idx >= days.size()) {
            return nullptr;
        }
        return &days[idx];
    }
};

// Scrapes https://www.time.ir/today and https://www.time.ir/event-year on a
// worker thread for the dates, official holidays, and events. The UI always
// stays responsive and falls back to local data if offline.
class CalendarService {
public:
    CalendarService();
    ~CalendarService();

    CalendarService(const CalendarService&) = delete;
    CalendarService& operator=(const CalendarService&) = delete;

    void Start();
    void Stop();
    void RequestToday();
    CalendarSnapshot Snapshot() const;

    // Requests full-year occasions and holidays for the given Jalali year from
    // time.ir/event-year (cached on disk per year).
    void RequestYear(int jalaliYear);
    YearCalendarData YearData(int jalaliYear) const;
    uint64_t YearDataRevision() const;

    // True while a request is queued or in flight, i.e. the UI may receive a
    // snapshot change at any moment.
    bool IsPending() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace segah
