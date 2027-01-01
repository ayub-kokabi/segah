#pragma once

#include <vector>

#include "winsqlite.hpp"

#include "calendar_service.hpp"

namespace segah {

void QueryDayOccasions(sqlite3* db, const Date& sh, std::vector<Occasion>& occasions);

}
