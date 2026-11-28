#pragma once

#include <functional>
#include <memory>
#include <string>
#include <string_view>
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

// Scrapes https://www.time.ir/today on a worker thread for the three dates and
// the day's events. The UI always stays responsive; when the request fails the
// popover simply keeps the locally calculated Jalali and Gregorian dates.
class CalendarService {
public:
    CalendarService();
    ~CalendarService();

    CalendarService(const CalendarService&) = delete;
    CalendarService& operator=(const CalendarService&) = delete;

    void Start();
    void Stop();
    void RequestToday();
    void ForceRefresh();
    CalendarSnapshot Snapshot() const;

    // Optional notification invoked on the worker thread (or inside Start()
    // when a cached day is restored) whenever Snapshot() is updated.
    void SetOnUpdate(std::function<void()> callback);

    // True while a request is queued or in flight, i.e. the UI may receive a
    // snapshot change at any moment.
    bool IsPending() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Parses a UTF-8 HTML response from https://www.time.ir/today into a snapshot.
bool ParseTodayHtml(std::string_view utf8Html, const Date& requested, CalendarSnapshot& out);

// Serializes and deserializes the daily JSON cache format.
std::string EncodeCalendarSnapshotJson(const CalendarSnapshot& snapshot);
bool DecodeCalendarSnapshotJson(std::string_view jsonText, CalendarSnapshot& out);

}  // namespace segah
