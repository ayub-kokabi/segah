#include <cstdlib>
#include <iostream>
#include <string>

#include "calendar/calendar_platform.hpp"
#include "calendar/calendar_service.hpp"
#include "calendar/jalali.hpp"
#include "calendar/native_calendar.hpp"

// Offline stubs so unit tests exercise the shared C++17 calendar core without
// touching the network or user cache directory.
namespace segah::platform {

bool HttpGetToday(std::string& /*body*/) {
    return false;
}

bool ReadCacheFile(std::string& /*body*/) {
    return false;
}

bool WriteCacheFile(const std::string& /*body*/) {
    return false;
}

}  // namespace segah::platform

namespace {

int gFailures = 0;

void Expect(bool condition, const char* message, int line) {
    if (!condition) {
        std::cerr << "FAIL (line " << line << "): " << message << "\n";
        ++gFailures;
    }
}

#define EXPECT(cond) Expect((cond), #cond, __LINE__)

void TestGregorianToJalali() {
    // Matches the demo screenshot date: Friday 2026/11/27 -> 1405/09/06 (Azar).
    const segah::Date d1 = segah::GregorianToJalali(2026, 11, 27);
    EXPECT(d1.year == 1405 && d1.month == 9 && d1.day == 6);

    // Nowruz & leap-year boundaries.
    const segah::Date d2 = segah::GregorianToJalali(2025, 3, 20);
    EXPECT(d2.year == 1403 && d2.month == 12 && d2.day == 30);

    const segah::Date d3 = segah::GregorianToJalali(2025, 3, 21);
    EXPECT(d3.year == 1404 && d3.month == 1 && d3.day == 1);

    const segah::Date d4 = segah::GregorianToJalali(2026, 3, 20);
    EXPECT(d4.year == 1404 && d4.month == 12 && d4.day == 29);

    const segah::Date d5 = segah::GregorianToJalali(2026, 3, 21);
    EXPECT(d5.year == 1405 && d5.month == 1 && d5.day == 1);

    // Invalid inputs return {0, 0, 0}.
    const segah::Date invalidLeap = segah::GregorianToJalali(2026, 2, 29);
    EXPECT(invalidLeap.year == 0 && invalidLeap.month == 0 && invalidLeap.day == 0);

    const segah::Date invalidYear = segah::GregorianToJalali(1500, 1, 1);
    EXPECT(invalidYear.year == 0);
}

void TestGregorianToHijri() {
    const segah::Date h = segah::GregorianToHijri(2026, 11, 27);
    EXPECT(h.year == 1448 && h.month == 6 && h.day >= 15 && h.day <= 19);

    const segah::Date invalid = segah::GregorianToHijri(2026, 13, 1);
    EXPECT(invalid.year == 0 && invalid.month == 0 && invalid.day == 0);
}

void TestFormatting() {
    const segah::Date date{1405, 9, 6};
    EXPECT(segah::FormatDate(date) == L"1405/09/06");
    EXPECT(segah::ToPersianDigits(L"1405/09/06") == L"۱۴۰۵/۰۹/۰۶");
    EXPECT(segah::ToPersianDigits(L"0123456789") == L"۰۱۲۳۴۵۶۷۸۹");
}

void TestLocalAndMergedPopoverContent() {
    const segah::PopoverContent local = segah::MakeLocalPopoverContent();
    EXPECT(local.jalali.year > 1300);
    EXPECT(local.gregorian.year >= 2020);
    EXPECT(local.hasHijri);
    EXPECT(!local.jalaliMonthName.empty());
    EXPECT(!local.gregorianMonthName.empty());
    EXPECT(!local.hijriMonthName.empty());
    EXPECT(!local.weekday.empty());
    EXPECT(!local.fromApi);

    // Stale snapshot from another day must be ignored.
    segah::CalendarSnapshot stale;
    stale.valid = true;
    stale.gregorian = segah::Date{2000, 1, 1};
    stale.jalali = segah::Date{1378, 10, 11};
    stale.holiday = true;
    const segah::PopoverContent mergedStale = segah::MakePopoverContent(stale);
    EXPECT(!mergedStale.fromApi);
    EXPECT(!mergedStale.holiday);

    // Matching snapshot merges dates, occasions, and falls back to local Hijri
    // when snapshot.hijri.year == 0.
    segah::CalendarSnapshot fresh;
    fresh.valid = true;
    fresh.gregorian = local.gregorian;
    fresh.jalali = local.jalali;
    fresh.hijri = segah::Date{0, 0, 0};
    fresh.holiday = true;
    fresh.occasions.push_back(segah::Occasion{L"مناسبت نمونه", L"https://www.time.ir/event/1", true});
    const segah::PopoverContent mergedFresh = segah::MakePopoverContent(fresh);
    EXPECT(mergedFresh.fromApi);
    EXPECT(mergedFresh.holiday);
    EXPECT(mergedFresh.holidayKnown);
    EXPECT(mergedFresh.hasHijri);
    EXPECT(mergedFresh.hijri.year == local.hijri.year);
    EXPECT(mergedFresh.occasions.size() == 1);
}

void TestParseTodayHtml() {
    const std::string html = R"(
<!DOCTYPE html>
<html lang="fa">
<body>
  <section>
    <div>
      <p>تاریخ خورشیدی</p>
      <p>1405/09/06</p>
      <p>جمعه - 06 آذر 1405</p>
    </div>
    <div>
      <p>تاریخ میلادی</p>
      <p>2026-11-27</p>
      <p>Friday - November 27, 2026</p>
    </div>
    <div>
      <p>تاریخ قمری</p>
      <p>١٤٤٨/٠٦/١٧</p>
      <p>الجمعة - ١٧ جمادی الثانیه ١٤٤٨</p>
    </div>
  </section>
  <section>
    <h2>مناسبت‌های امروز</h2>
    <div>
      <a class="EventItem_root__abc" href="/fa/event/100">
        <div>درگذشت ایدا لاولیس<span>[ November 27 1852 ]</span></div>
      </a>
      <div class="EventItem_root__xyz EventItem__holiday">
        <div><span>روز تعطیل رسمی &amp; جشن [ ۶ آذر ]</span></div>
      </div>
      <div class="EventItem_root__plain">
        <div>مناسبت بدون لینک<span>[ ۶ آذر ]</span></div>
      </div>
    </div>
  </section>
</body>
</html>
)";

    segah::CalendarSnapshot snapshot;
    const bool parsed = segah::ParseTodayHtml(html, segah::Date{1405, 9, 6}, snapshot);
    EXPECT(parsed);
    EXPECT(snapshot.valid);
    EXPECT(snapshot.jalali.year == 1405 && snapshot.jalali.month == 9 && snapshot.jalali.day == 6);
    EXPECT(snapshot.gregorian.year == 2026 && snapshot.gregorian.month == 11 &&
           snapshot.gregorian.day == 27);
    EXPECT(snapshot.hijri.year == 1448 && snapshot.hijri.month == 6 && snapshot.hijri.day == 17);
    EXPECT(snapshot.jalaliMonthName == L"آذر");
    EXPECT(snapshot.hijriMonthName == L"جمادی الثانیه");
    EXPECT(snapshot.holiday);
    EXPECT(snapshot.occasions.size() == 3);

    // Holiday occasion must be stably partitioned to the front.
    if (snapshot.occasions.size() == 3) {
        EXPECT(snapshot.occasions[0].holiday);
        EXPECT(snapshot.occasions[0].text == L"روز تعطیل رسمی & جشن");
        EXPECT(snapshot.occasions[0].url.empty());

        EXPECT(!snapshot.occasions[1].holiday);
        EXPECT(snapshot.occasions[1].text == L"درگذشت ایدا لاولیس");
        EXPECT(snapshot.occasions[1].url == L"https://www.time.ir/fa/event/100");

        EXPECT(!snapshot.occasions[2].holiday);
        EXPECT(snapshot.occasions[2].text == L"مناسبت بدون لینک");
        EXPECT(snapshot.occasions[2].url.empty());
    }
}

void TestSnapshotJsonRoundTrip() {
    segah::CalendarSnapshot original;
    original.valid = true;
    original.jalali = segah::Date{1405, 9, 6};
    original.gregorian = segah::Date{2026, 11, 27};
    original.hijri = segah::Date{1448, 6, 17};
    original.jalaliMonthName = L"آذر";
    original.hijriMonthName = L"جمادی الثانیه";
    original.holiday = true;
    original.occasions.push_back(
        segah::Occasion{L"عید نوروز", L"https://www.time.ir/fa/event/1", true});
    original.occasions.push_back(segah::Occasion{L"مناسبت عادی", L"", false});

    const std::string encoded = segah::EncodeCalendarSnapshotJson(original);
    segah::CalendarSnapshot decoded;
    EXPECT(segah::DecodeCalendarSnapshotJson(encoded, decoded));
    EXPECT(decoded.valid);
    EXPECT(decoded.jalali.year == 1405 && decoded.jalali.month == 9 && decoded.jalali.day == 6);
    EXPECT(decoded.gregorian.year == 2026 && decoded.gregorian.month == 11 &&
           decoded.gregorian.day == 27);
    EXPECT(decoded.hijri.year == 1448 && decoded.hijri.month == 6 && decoded.hijri.day == 17);
    EXPECT(decoded.jalaliMonthName == L"آذر");
    EXPECT(decoded.hijriMonthName == L"جمادی الثانیه");
    EXPECT(decoded.holiday);
    EXPECT(decoded.occasions.size() == 2);
    if (decoded.occasions.size() == 2) {
        EXPECT(decoded.occasions[0].text == L"عید نوروز");
        EXPECT(decoded.occasions[0].url == L"https://www.time.ir/fa/event/1");
        EXPECT(decoded.occasions[0].holiday);
        EXPECT(decoded.occasions[1].text == L"مناسبت عادی");
        EXPECT(decoded.occasions[1].url.empty());
        EXPECT(!decoded.occasions[1].holiday);
    }

    // Legacy v1 cache files without per-occasion "holiday" must still decode.
    const std::string legacyJson = R"({
      "version": 1,
      "jalali": {"year": 1405, "month": 9, "day": 6},
      "gregorian": {"year": 2026, "month": 11, "day": 27},
      "hijri": {"year": 1448, "month": 6, "day": 17},
      "jalaliMonthName": "آذر",
      "hijriMonthName": "جمادی الثانیه",
      "holiday": false,
      "occasions": [{"text": "رویداد قدیمی", "url": ""}]
    })";
    segah::CalendarSnapshot legacyDecoded;
    EXPECT(segah::DecodeCalendarSnapshotJson(legacyJson, legacyDecoded));
    EXPECT(legacyDecoded.occasions.size() == 1);
    if (legacyDecoded.occasions.size() == 1) {
        EXPECT(!legacyDecoded.occasions[0].holiday);
    }
}

}  // namespace

int main() {
    TestGregorianToJalali();
    TestGregorianToHijri();
    TestFormatting();
    TestLocalAndMergedPopoverContent();
    TestParseTodayHtml();
    TestSnapshotJsonRoundTrip();

    if (gFailures > 0) {
        std::cerr << gFailures << " test(s) failed.\n";
        return EXIT_FAILURE;
    }
    std::cout << "All calendar tests passed.\n";
    return EXIT_SUCCESS;
}
