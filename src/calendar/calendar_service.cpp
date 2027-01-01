#include "calendar_service.hpp"

#include <windows.h>

#include "winsqlite.hpp"

#include "occasion_query.hpp"
#include "offline_db.hpp"
#include "pray_times.hpp"

namespace segah {
namespace {

constexpr double kPrayerTimeZone = 3.5;

void LoadOccasions(sqlite3* db, const Date& sh, std::vector<Occasion>& occasions) {
    QueryDayOccasions(db, sh, occasions);
    SortOccasions(occasions);
}

bool LoadCityCoordinates(sqlite3* db, const std::wstring& cityName, double& latitude,
                         double& longitude) {
    sqlite3_stmt* stmt = nullptr;
    bool found = false;
    if (sqlite3_prepare_v2(db, "SELECT latitude,longitude FROM cities WHERE name=?1",
                           -1, &stmt, nullptr) == SQLITE_OK) {
        char nameUtf8[512]{};
        WideCharToMultiByte(CP_UTF8, 0, cityName.c_str(), -1, nameUtf8,
                            static_cast<int>(sizeof(nameUtf8)), nullptr, nullptr);
        sqlite3_bind_text(stmt, 1, nameUtf8, -1, SQLITE_TRANSIENT);
        if (sqlite3_step(stmt) == SQLITE_ROW &&
            sqlite3_column_type(stmt, 0) != SQLITE_NULL &&
            sqlite3_column_type(stmt, 1) != SQLITE_NULL) {
            latitude = sqlite3_column_double(stmt, 0);
            longitude = sqlite3_column_double(stmt, 1);
            found = true;
        }
    }
    sqlite3_finalize(stmt);
    return found;
}

bool LoadDayByGregorian(sqlite3* db, const Date& gregorian, CalendarSnapshot& snapshot) {
    sqlite3_stmt* stmt = nullptr;
    bool found = false;
    if (sqlite3_prepare_v2(
            db,
            "SELECT solar_date,lunar_date FROM days WHERE gregorian_date=?1",
            -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, PackDate(gregorian));
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            found = true;
            snapshot.valid = true;
            snapshot.jalali = UnpackDate(sqlite3_column_int(stmt, 0));
            snapshot.gregorian = gregorian;
            snapshot.hijri = UnpackDate(sqlite3_column_int(stmt, 1));
        }
    }
    sqlite3_finalize(stmt);
    return found;
}

PrayerTimes ToPrayerTimes(const PrayerTimesMinutes& computed) {
    PrayerTimes times;
    times.valid = computed.valid;
    times.fajr = computed.fajr;
    times.sunrise = computed.sunrise;
    times.dhuhr = computed.dhuhr;
    times.sunset = computed.sunset;
    times.maghrib = computed.maghrib;
    times.midnight = computed.midnight;
    return times;
}

PrayerTimes ComputePrayerFor(sqlite3* db, const std::wstring& cityName, const Date& date) {
    double latitude = 0.0;
    double longitude = 0.0;
    if (!LoadCityCoordinates(db, cityName, latitude, longitude)) {
        return {};
    }
    return ToPrayerTimes(ComputePrayerTimes(date.year, date.month, date.day, latitude,
                                            longitude, kPrayerTimeZone));
}

bool SameDate(const Date& a, const Date& b) {
    return a.year == b.year && a.month == b.month && a.day == b.day;
}

}

CalendarService::CalendarService() = default;
CalendarService::~CalendarService() = default;

void CalendarService::RequestToday() {
    SYSTEMTIME local{};
    GetLocalTime(&local);
    const Date gregorian{static_cast<int>(local.wYear), static_cast<int>(local.wMonth),
                         static_cast<int>(local.wDay)};
    const ULONGLONG stamp = OfflineDbWriteTime();
    {
        std::lock_guard<std::mutex> const lock(mutex_);
        if (todayAttempted_ && todayStamp_ == stamp && SameDate(todayKey_, gregorian)) {
            return;
        }
    }

    CalendarSnapshot snapshot;
    sqlite3* const db = OpenOfflineDb();
    if (db != nullptr) {
        if (LoadDayByGregorian(db, gregorian, snapshot)) {
            LoadOccasions(db, snapshot.jalali, snapshot.occasions);
            snapshot.holiday = IsFriday(gregorian);
            for (const Occasion& occasion : snapshot.occasions) {
                if (occasion.holiday) {
                    snapshot.holiday = true;
                    break;
                }
            }
        }
        sqlite3_close(db);
    }

    std::lock_guard<std::mutex> const lock(mutex_);
    snapshot_ = std::move(snapshot);
    todayKey_ = gregorian;
    todayStamp_ = stamp;
    todayAttempted_ = true;
}

CalendarSnapshot CalendarService::Snapshot() const {
    std::lock_guard<std::mutex> const lock(mutex_);
    return snapshot_;
}

void CalendarService::RequestCities() {
    const ULONGLONG stamp = OfflineDbWriteTime();
    {
        std::lock_guard<std::mutex> const lock(mutex_);
        if (citiesRequested_ && citiesStamp_ == stamp) {
            return;
        }
    }

    std::vector<CityInfo> cities;
    sqlite3* const db = OpenOfflineDb();
    if (db != nullptr) {
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db, "SELECT id,name FROM cities ORDER BY id",
                               -1, &stmt, nullptr) == SQLITE_OK) {
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                CityInfo city;
                city.id = sqlite3_column_int(stmt, 0);
                city.name = Utf8ToWide(reinterpret_cast<const char*>(
                    sqlite3_column_text(stmt, 1)));
                if (!city.name.empty()) {
                    cities.push_back(std::move(city));
                }
            }
        }
        sqlite3_finalize(stmt);
        sqlite3_close(db);
    }

    std::lock_guard<std::mutex> const lock(mutex_);
    cities_ = std::move(cities);
    citiesStamp_ = stamp;
    citiesRequested_ = true;
}

std::vector<CityInfo> CalendarService::Cities() const {
    std::lock_guard<std::mutex> const lock(mutex_);
    return cities_;
}

void CalendarService::RequestPrayerTimes(const std::wstring& cityName,
                                         const Date& gToday,
                                         const Date& gNextDate) {
    if (cityName.empty() || gToday.year == 0 || gNextDate.year == 0) {
        return;
    }
    const ULONGLONG now = GetTickCount64();
    {
        std::lock_guard<std::mutex> const lock(mutex_);
        const bool sameKey = prayerSlug_ == cityName && SameDate(prayerDate_, gToday) &&
                             SameDate(prayerNextDate_, gNextDate);
        if (sameKey && ((prayer_.valid && prayerNext_.valid) || now - prayerTryTick_ < 5000)) {
            return;
        }
    }

    PrayerTimes today;
    PrayerTimes next;
    sqlite3* const db = OpenOfflineDb();
    if (db != nullptr) {
        today = ComputePrayerFor(db, cityName, gToday);
        next = ComputePrayerFor(db, cityName, gNextDate);
        sqlite3_close(db);
    }

    std::lock_guard<std::mutex> const lock(mutex_);
    prayerSlug_ = cityName;
    prayerDate_ = gToday;
    prayerNextDate_ = gNextDate;
    prayerTryTick_ = now;
    prayer_ = std::move(today);
    prayerNext_ = std::move(next);
}

PrayerTimes CalendarService::PrayerSnapshot() const {
    std::lock_guard<std::mutex> const lock(mutex_);
    return prayer_;
}

PrayerTimes CalendarService::PrayerNextSnapshot() const {
    std::lock_guard<std::mutex> const lock(mutex_);
    return prayerNext_;
}

}
