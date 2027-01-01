#include "month_service.hpp"

#include <windows.h>

#include "winsqlite.hpp"

#include "occasion_query.hpp"
#include "offline_db.hpp"

namespace segah {
namespace {

int SaturdayFirstWeekday(const Date& g) {
    return (DayOfWeek(g) + 1) % 7;
}

MonthData BuildMonth(sqlite3* db, int year, int month) {
    MonthData data;
    if (year < 1 || month < 1 || month > 12) {
        return data;
    }

    Date first{};
    {
        sqlite3_stmt* stmt = nullptr;
        bool found = false;
        if (sqlite3_prepare_v2(
                db,
                "SELECT gregorian_date FROM days WHERE solar_date=?1",
                -1, &stmt, nullptr) == SQLITE_OK) {
            sqlite3_bind_int(stmt, 1, PackDate({year, month, 1}));
            if (sqlite3_step(stmt) == SQLITE_ROW) {
                first = UnpackDate(sqlite3_column_int(stmt, 0));
                found = first.year > 0;
            }
        }
        sqlite3_finalize(stmt);
        if (!found) {
            return data;
        }
    }

    const Date start = AddDays(first, -SaturdayFirstWeekday(first));

    sqlite3_stmt* dayStmt = nullptr;
    const bool ok = sqlite3_prepare_v2(
                        db,
                        "SELECT solar_date,lunar_date FROM days WHERE gregorian_date=?1",
                        -1, &dayStmt, nullptr) == SQLITE_OK;
    if (!ok) {
        sqlite3_finalize(dayStmt);
        return data;
    }

    for (int i = 0; i < 42; ++i) {
        DayCell cell;
        cell.gregorian = AddDays(start, i);
        sqlite3_reset(dayStmt);
        sqlite3_bind_int(dayStmt, 1, PackDate(cell.gregorian));
        if (sqlite3_step(dayStmt) == SQLITE_ROW) {
            cell.sh = UnpackDate(sqlite3_column_int(dayStmt, 0));
            cell.hijri = UnpackDate(sqlite3_column_int(dayStmt, 1));
            cell.holiday = IsFriday(cell.gregorian);
            cell.inMonth = cell.sh.year == year && cell.sh.month == month;

            QueryDayOccasions(db, cell.sh, cell.occasions);
            SortOccasions(cell.occasions);
            for (const Occasion& occasion : cell.occasions) {
                if (occasion.holiday) {
                    cell.holiday = true;
                    break;
                }
            }
        }
        if (i % 7 == 0 && i >= 28 && !cell.inMonth) {
            break;
        }
        data.cells.push_back(std::move(cell));
    }
    sqlite3_finalize(dayStmt);
    data.hasData = true;
    return data;
}

}

MonthService::~MonthService() = default;

MonthData MonthService::Get(int year, int month) {
    const ULONGLONG stamp = OfflineDbWriteTime();
    {
        std::lock_guard<std::mutex> const lock(mutex_);
        if (stamp != dbStamp_) {
            dbStamp_ = stamp;
            cache_.clear();
            yearCache_.clear();
            yearsReady_.clear();
        }
        const auto found = cache_.find(year * 100 + month);
        if (found != cache_.end()) {
            return found->second;
        }
    }
    MonthData data;
    sqlite3* const db = OpenOfflineDb();
    if (db != nullptr) {
        data = BuildMonth(db, year, month);
        sqlite3_close(db);
    }
    std::lock_guard<std::mutex> const lock(mutex_);
    auto [it, inserted] = cache_.emplace(year * 100 + month, std::move(data));
    if (inserted) {
        ++version_;
    }
    return it->second;
}

void MonthService::RequestYear(int year) {
    const ULONGLONG stamp = OfflineDbWriteTime();
    {
        std::lock_guard<std::mutex> const lock(mutex_);
        if (stamp != dbStamp_) {
            dbStamp_ = stamp;
            cache_.clear();
            yearCache_.clear();
            yearsReady_.clear();
        }
        if (yearsReady_.count(year) != 0) {
            return;
        }
    }

    sqlite3* const db = OpenOfflineDb();
    if (db == nullptr) {
        return;
    }
    std::vector<YearEvent> events;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(
            db,
            "SELECT de.solar_date, e.name, e.is_holiday "
            "FROM day_events de JOIN events e ON e.id = de.event_id "
            "WHERE de.solar_date>=?1 AND de.solar_date<=?2 "
            "ORDER BY de.solar_date, de.rowid",
            -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, PackDate({year, 1, 1}));
        sqlite3_bind_int(stmt, 2, PackDate({year, 12, 31}));
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            const Date sh = UnpackDate(sqlite3_column_int(stmt, 0));
            YearEvent event;
            event.month = sh.month;
            event.day = sh.day;
            event.text = Utf8ToWide(reinterpret_cast<const char*>(
                sqlite3_column_text(stmt, 1)));
            event.holiday = sqlite3_column_int(stmt, 2) != 0;
            if (!event.text.empty()) {
                events.push_back(std::move(event));
            }
        }
    }
    sqlite3_finalize(stmt);
    sqlite3_close(db);

    std::lock_guard<std::mutex> const lock(mutex_);
    if (yearsReady_.count(year) == 0) {
        yearsReady_.insert(year);
        yearCache_[year] = std::move(events);
        ++version_;
    }
}

std::vector<YearEvent> MonthService::YearEvents(int year) {
    std::lock_guard<std::mutex> const lock(mutex_);
    const auto found = yearCache_.find(year);
    return found != yearCache_.end() ? found->second : std::vector<YearEvent>{};
}

bool MonthService::YearReady(int year) {
    std::lock_guard<std::mutex> const lock(mutex_);
    return yearsReady_.count(year) != 0;
}

}
