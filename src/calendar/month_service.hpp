#pragma once

#include <atomic>
#include <map>
#include <mutex>
#include <set>
#include <vector>

#include "calendar_service.hpp"

namespace segah {

struct DayCell {
    Date sh{};
    Date gregorian{};
    Date hijri{};
    bool inMonth = false;
    bool holiday = false;
    std::vector<Occasion> occasions;
};

struct MonthData {
    bool hasData = false;
    std::vector<DayCell> cells;
};

struct YearEvent {
    int month = 0;
    int day = 0;
    std::wstring text;
    bool holiday = false;
};

class MonthService {
public:
    ~MonthService();
    MonthData Get(int year, int month);
    unsigned Version() const { return version_; }

    void RequestYear(int year);
    std::vector<YearEvent> YearEvents(int year);
    bool YearReady(int year);

private:
    std::mutex mutex_;
    ULONGLONG dbStamp_ = 0;
    std::map<int, MonthData> cache_;
    std::set<int> yearsReady_;
    std::map<int, std::vector<YearEvent>> yearCache_;
    std::atomic<unsigned> version_{0};
};

}
