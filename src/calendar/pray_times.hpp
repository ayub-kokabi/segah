#pragma once

namespace segah {

struct PrayerTimesMinutes {
    bool valid = false;
    int fajr = -1;
    int sunrise = -1;
    int dhuhr = -1;
    int sunset = -1;
    int maghrib = -1;
    int midnight = -1;
};

PrayerTimesMinutes ComputePrayerTimes(int year, int month, int day, double latitude,
                                      double longitude, double timezone);

}
