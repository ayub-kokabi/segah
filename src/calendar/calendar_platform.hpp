#pragma once

#include <string>

namespace segah::platform {

// Downloads https://www.time.ir/today into a UTF-8 HTML body.
bool HttpGetToday(std::string& body);

// Reads and atomically writes the daily cached snapshot ("today.json").
bool ReadCacheFile(std::string& body);
bool WriteCacheFile(const std::string& body);

}  // namespace segah::platform
