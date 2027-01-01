#include "occasion_query.hpp"

#include "offline_db.hpp"

namespace segah {

void QueryDayOccasions(sqlite3* db, const Date& sh, std::vector<Occasion>& occasions) {
    if (db == nullptr) {
        return;
    }
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(
            db,
            "SELECT e.name, e.is_holiday FROM day_events de "
            "JOIN events e ON e.id = de.event_id "
            "WHERE de.solar_date=?1 ORDER BY de.rowid",
            -1, &stmt, nullptr) != SQLITE_OK) {
        return;
    }
    sqlite3_bind_int(stmt, 1, PackDate(sh));
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        Occasion occasion;
        occasion.text =
            Utf8ToWide(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0)));
        if (occasion.text.empty()) {
            continue;
        }
        occasion.holiday = sqlite3_column_int(stmt, 1) != 0;
        occasions.push_back(std::move(occasion));
    }
    sqlite3_finalize(stmt);
}

}
