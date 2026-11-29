#include "gps/GPSFixValidity.h"
#include "gps/GPSPlausibility.h"
#include <cassert>
#include <cstdint>
#include <iostream>

int main()
{
    using GPSFixValidity::canTransmitPosition;
    using GPSFixValidity::reportTime;
    assert(!canTransmitPosition(false, false, true, false)); // boot with a saved coordinate
    assert(!canTransmitPosition(false, true, true, false));  // GPS lost after a good fix
    assert(canTransmitPosition(false, true, true, true));
    assert(canTransmitPosition(false, true, false, false)); // phone-sourced position
    assert(canTransmitPosition(true, false, true, false));  // explicit fixed location
    assert(reportTime(false, 2000, 1000) == 1000);          // sending is not a new fix
    assert(reportTime(false, 2000, 0) == 0);
    assert(reportTime(true, 2000, 1000) == 2000);
    using GPSFixValidity::calendar;
    using GPSFixValidity::expiredAlwaysOn;

    assert(calendar(2026, 9, 22, 23, 59, 59));
    assert(calendar(1970, 1, 1, 0, 0, 0));
    assert(calendar(2105, 12, 31, 23, 59, 59));
    assert(calendar(2000, 2, 29, 0, 0, 0));
    assert(calendar(2024, 2, 29, 0, 0, 0));
    assert(!calendar(2100, 2, 29, 0, 0, 0));
    assert(!calendar(2026, 2, 29, 0, 0, 0));
    assert(!calendar(2026, 4, 31, 0, 0, 0));
    assert(!calendar(2026, 0, 1, 0, 0, 0));
    assert(!calendar(2026, 13, 1, 0, 0, 0));
    assert(!calendar(2026, 1, 0, 0, 0, 0));
    assert(!calendar(2026, 1, 32, 0, 0, 0));
    assert(!calendar(1969, 12, 31, 0, 0, 0));
    assert(!calendar(2106, 1, 1, 0, 0, 0));
    assert(!calendar(2026, 1, 1, 24, 0, 0));
    assert(!calendar(2026, 1, 1, 0, 60, 0));
    assert(!calendar(2026, 1, 1, 0, 0, 60));
    assert(!calendar(UINT32_MAX, UINT32_MAX, UINT32_MAX, 0, 0, 0));

    // The current mobile configuration samples every 8 seconds. Only its
    // always-on fix expires at 30 seconds; sleeping/fixed modes retain theirs.
    assert(!expiredAlwaysOn(false, 8, true, 30999, 1000));
    assert(expiredAlwaysOn(false, 8, true, 31000, 1000));
    assert(expiredAlwaysOn(false, 10, true, 31000, 1000));
    assert(!expiredAlwaysOn(false, 11, true, 31000, 1000));
    assert(!expiredAlwaysOn(false, 0, true, 31000, 1000));
    assert(!expiredAlwaysOn(true, 8, true, 31000, 1000));
    assert(!expiredAlwaysOn(false, 8, false, 31000, 1000));

    // Real uptime rollover: fix just before millis wraps, expiration after it.
    const uint32_t last = UINT32_MAX - 9999;
    assert(!expiredAlwaysOn(false, 8, true, 19999, last));
    assert(expiredAlwaysOn(false, 8, true, 20000, last));
    // Jump filter: Agronomichne (Vinnytsia district) as home, 1e-7 degrees.
    using GPSPlausibility::JumpFilter;
    const int32_t homeLat = 492024000, homeLon = 283741000;
    const int32_t limaLat = -120417720, limaLon = -770584848;
    const double degree = GPSPlausibility::distanceMeters(0, 0, 10000000, 0);
    assert(degree > 111000 && degree < 111400);
    const double toLima = GPSPlausibility::distanceMeters(homeLat, homeLon, limaLat, limaLon);
    assert(toLima > 11500000 && toLima < 12500000);
    assert(GPSPlausibility::distanceMeters(homeLat, homeLon, homeLat, homeLon) == 0);

    JumpFilter filter;
    assert(!filter.hasReference() && filter.accepts(limaLat, limaLon, 0)); // nothing to compare with yet
    filter.setReference(homeLat, homeLon, 1000);
    assert(filter.accepts(homeLat + 3000, homeLon - 3000, 2000)); // ordinary wander
    assert(filter.accepts(homeLat + 400000, homeLon, 2000));      // 4.4 km: inside the free radius
    assert(!filter.accepts(homeLat + 500000, homeLon, 2000));     // 5.6 km within a second
    assert(!filter.accepts(limaLat, limaLon, 2000));
    assert(!filter.accepts(limaLat, limaLon, 1000 + 12 * 3600 * 1000)); // far longer than an air-raid alert
    assert(filter.accepts(limaLat, limaLon, 1000u + 60u * 3600u * 1000u));

    // 100 km away: impossible after ten minutes, a train ride after half an hour.
    const int32_t farLat = homeLat + 9000000;
    filter.setReference(homeLat, homeLon, 0);
    assert(!filter.accepts(farLat, homeLon, 10 * 60 * 1000));
    assert(filter.accepts(farLat, homeLon, 30 * 60 * 1000));

    // Each accepted fix becomes the new reference and restarts the clock.
    filter.setReference(farLat, homeLon, 30 * 60 * 1000);
    assert(!filter.accepts(homeLat, homeLon, 31 * 60 * 1000));

    // Power-off time vouched for by a trusted clock counts; a smaller credit never shortens what has passed.
    filter.setReference(homeLat, homeLon, 0);
    assert(!filter.accepts(farLat, homeLon, 1000));
    filter.allowElapsed(3600, 1000);
    assert(filter.accepts(farLat, homeLon, 2000));
    filter.allowElapsed(1, 3000);
    assert(filter.accepts(farLat, homeLon, 4000));

    // Uptime rollover between two looks must not lose or invent travel time.
    filter.setReference(homeLat, homeLon, UINT32_MAX - 999);
    assert(!filter.accepts(farLat, homeLon, 9000));
    assert(filter.accepts(homeLat + 400000, homeLon, 10000));

    filter.clear();
    assert(!filter.hasReference() && filter.accepts(limaLat, limaLon, 0));
    std::cout << "GPS fix validity: calendar, operating modes, expiry, rollover and jump filter passed\n";
}
