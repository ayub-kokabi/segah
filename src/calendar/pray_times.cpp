#include "pray_times.hpp"

#include <cmath>
#include <limits>

namespace segah {
namespace {

constexpr double kFajrAngle = 17.7;
constexpr double kIshaAngle = 14.0;
constexpr double kMaghribAngle = 4.5;

double DegToRad(double d) {
    return d * 3.14159265358979323846 / 180.0;
}

double RadToDeg(double r) {
    return r * 180.0 / 3.14159265358979323846;
}

double Sin(double d) {
    return std::sin(DegToRad(d));
}

double Cos(double d) {
    return std::cos(DegToRad(d));
}

double Tan(double d) {
    return std::tan(DegToRad(d));
}

double ArcSin(double x) {
    return RadToDeg(std::asin(x));
}

double ArcCos(double x) {
    return RadToDeg(std::acos(x));
}

double ArcTan2(double y, double x) {
    return RadToDeg(std::atan2(y, x));
}

double ArcCot(double x) {
    return RadToDeg(std::atan(1.0 / x));
}

double Fix(double a, double mode) {
    if (std::isnan(a)) {
        return a;
    }
    a -= mode * std::floor(a / mode);
    return a < 0.0 ? a + mode : a;
}

double FixHour(double hour) {
    return Fix(hour, 24.0);
}

double FixAngle(double angle) {
    return Fix(angle, 360.0);
}

double TimeDiff(double time1, double time2) {
    return FixHour(time2 - time1);
}

struct SunPosition {
    double declination = 0.0;
    double equationOfTime = 0.0;
};

struct CalcContext {
    double latitude = 0.0;
    double longitude = 0.0;
    double timeZone = 0.0;
    double jDate = 0.0;
};

double Julian(int year, int month, int day) {
    if (month <= 2) {
        --year;
        month += 12;
    }
    const double a = std::floor(year / 100.0);
    const double b = 2.0 - a + std::floor(a / 4.0);
    return std::floor(365.25 * (year + 4716)) + std::floor(30.6001 * (month + 1)) + day + b -
           1524.5;
}

SunPosition SunPositionAt(const CalcContext& ctx, double jd) {
    const double d = jd - 2451545.0;
    const double g = FixAngle(357.529 + 0.98560028 * d);
    const double q = FixAngle(280.459 + 0.98564736 * d);
    const double l = FixAngle(q + 1.915 * Sin(g) + 0.020 * Sin(2.0 * g));

    const double e = 23.439 - 0.00000036 * d;

    const double ra = ArcTan2(Cos(e) * Sin(l), Cos(l)) / 15.0;
    const double eqt = q / 15.0 - FixHour(ra);
    const double decl = ArcSin(Sin(e) * Sin(l));
    return {decl, eqt};
}

double MidDay(const CalcContext& ctx, double time) {
    const double eqt = SunPositionAt(ctx, ctx.jDate + time).equationOfTime;
    return FixHour(12.0 - eqt);
}

double SunAngleTime(const CalcContext& ctx, double angle, double time, bool counterClockwise) {
    const double decl = SunPositionAt(ctx, ctx.jDate + time).declination;
    const double noon = MidDay(ctx, time);
    const double arg =
        (-Sin(angle) - Sin(decl) * Sin(ctx.latitude)) / (Cos(decl) * Cos(ctx.latitude));
    if (arg < -1.0 || arg > 1.0) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    const double t = ArcCos(arg) / 15.0;
    return noon + (counterClockwise ? -t : t);
}

double AsrTime(const CalcContext& ctx, double factor, double time) {
    const double decl = SunPositionAt(ctx, ctx.jDate + time).declination;
    const double angle = -ArcCot(factor + Tan(std::fabs(ctx.latitude - decl)));
    return SunAngleTime(ctx, angle, time, false);
}

double RiseSetAngle() {
    return 0.833;
}

struct DayTimes {
    double fajr = 0.0;
    double sunrise = 0.0;
    double dhuhr = 0.0;
    double asr = 0.0;
    double sunset = 0.0;
    double maghrib = 0.0;
    double isha = 0.0;
};

DayTimes ComputePrayerTimesStep(const CalcContext& ctx, DayTimes times) {
    double* const fields[] = {&times.fajr, &times.sunrise, &times.dhuhr, &times.asr,
                              &times.sunset, &times.maghrib, &times.isha};
    for (double* field : fields) {
        *field /= 24.0;
    }

    DayTimes result;
    result.fajr = SunAngleTime(ctx, kFajrAngle, times.fajr, true);
    result.sunrise = SunAngleTime(ctx, RiseSetAngle(), times.sunrise, true);
    result.dhuhr = MidDay(ctx, times.dhuhr);
    result.asr = AsrTime(ctx, 1.0, times.asr);
    result.sunset = SunAngleTime(ctx, RiseSetAngle(), times.sunset, false);
    result.maghrib = SunAngleTime(ctx, kMaghribAngle, times.maghrib, false);
    result.isha = SunAngleTime(ctx, kIshaAngle, times.isha, false);
    return result;
}

double NightPortion(double night) {
    return 0.5 * night;
}

double AdjustHLTime(double time, double base, double night, bool counterClockwise) {
    const double portion = NightPortion(night);
    const double diff = counterClockwise ? TimeDiff(time, base) : TimeDiff(base, time);
    if (std::isnan(time) || diff > portion) {
        return base + (counterClockwise ? -portion : portion);
    }
    return time;
}

void AdjustTimes(const CalcContext& ctx, DayTimes& times) {
    const double tzAdjust = ctx.timeZone - ctx.longitude / 15.0;
    times.fajr += tzAdjust;
    times.sunrise += tzAdjust;
    times.dhuhr += tzAdjust;
    times.asr += tzAdjust;
    times.sunset += tzAdjust;
    times.maghrib += tzAdjust;
    times.isha += tzAdjust;

    const double nightTime = TimeDiff(times.sunset, times.sunrise);
    times.fajr = AdjustHLTime(times.fajr, times.sunrise, nightTime, true);
    times.isha = AdjustHLTime(times.isha, times.sunset, nightTime, false);
    times.maghrib = AdjustHLTime(times.maghrib, times.sunset, nightTime, false);
}

int ToMinutes(double hour) {
    const double t = FixHour(hour + 0.5 / 60.0);
    return static_cast<int>(std::floor(t * 60.0));
}

}

PrayerTimesMinutes ComputePrayerTimes(int year, int month, int day, double latitude,
                                      double longitude, double timezone) {
    PrayerTimesMinutes result;
    if (latitude < -90.0 || latitude > 90.0 || longitude < -180.0 || longitude > 180.0) {
        return result;
    }

    CalcContext ctx;
    ctx.latitude = latitude;
    ctx.longitude = longitude;
    ctx.timeZone = timezone;
    ctx.jDate = Julian(year, month, day) - longitude / (15.0 * 24.0);

    DayTimes times{5.0, 6.0, 12.0, 13.0, 18.0, 18.0, 18.0};
    times = ComputePrayerTimesStep(ctx, times);
    AdjustTimes(ctx, times);

    const double midnight = times.sunset + TimeDiff(times.sunset, times.fajr) / 2.0;

    if (std::isnan(times.fajr) || std::isnan(times.sunrise) || std::isnan(times.dhuhr) ||
        std::isnan(times.sunset) || std::isnan(times.maghrib) || std::isnan(midnight)) {
        return result;
    }

    result.valid = true;
    result.fajr = ToMinutes(times.fajr);
    result.sunrise = ToMinutes(times.sunrise);
    result.dhuhr = ToMinutes(times.dhuhr);
    result.sunset = ToMinutes(times.sunset);
    result.maghrib = ToMinutes(times.maghrib);
    result.midnight = ToMinutes(midnight);
    return result;
}

}
