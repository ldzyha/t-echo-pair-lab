#pragma once
#include <cmath>
#include <cstdint>

// Rejects a GPS fix that could not have been reached from the last place we believed.
// A spoofed signal moves the receiver hundreds or thousands of kilometres at once.
namespace GPSPlausibility
{
constexpr uint32_t FREE_RADIUS_M = 5000; // Receiver wander and a rough first fix need no explanation.
constexpr uint32_t MAX_SPEED_MPS = 70;   // About 250 km/h: a car or a train, not an aircraft.

// Great-circle distance between two points given in 1e-7 degrees.
inline double distanceMeters(int32_t latA, int32_t lonA, int32_t latB, int32_t lonB)
{
    constexpr double RADIANS = 3.14159265358979323846 / 180.0 * 1e-7, EARTH_RADIUS_M = 6371000.0;
    const double a = latA * RADIANS, b = latB * RADIANS;
    const double halfLat = (b - a) / 2, halfLon = (static_cast<double>(lonB) - lonA) * RADIANS / 2;
    const double h = sin(halfLat) * sin(halfLat) + cos(a) * cos(b) * sin(halfLon) * sin(halfLon);
    return 2 * EARTH_RADIUS_M * asin(sqrt(h < 1 ? h : 1));
}

class JumpFilter
{
  public:
    void setReference(int32_t latitudeI, int32_t longitudeI, uint32_t nowMs)
    {
        valid = true;
        latitude = latitudeI;
        longitude = longitudeI;
        previousMs = nowMs;
        elapsedMs = 0;
    }

    void clear() { valid = false; }
    bool hasReference() const { return valid; }

    // Time the radio spent powered off also counts as travel time, once a trusted clock can vouch for it.
    void allowElapsed(uint32_t seconds, uint32_t nowMs)
    {
        advance(nowMs);
        const uint64_t credited = static_cast<uint64_t>(seconds) * 1000;
        if (credited > elapsedMs)
            elapsedMs = credited;
    }

    bool accepts(int32_t latitudeI, int32_t longitudeI, uint32_t nowMs)
    {
        if (!valid)
            return true;
        advance(nowMs);
        const double reachable = FREE_RADIUS_M + MAX_SPEED_MPS * (elapsedMs / 1000.0);
        return distanceMeters(latitude, longitude, latitudeI, longitudeI) <= reachable;
    }

  private:
    // Summed in 64 bits, so a millis() rollover between calls is harmless.
    void advance(uint32_t nowMs)
    {
        elapsedMs += static_cast<uint32_t>(nowMs - previousMs);
        previousMs = nowMs;
    }

    int32_t latitude = 0, longitude = 0;
    uint32_t previousMs = 0;
    uint64_t elapsedMs = 0;
    bool valid = false;
};
} // namespace GPSPlausibility
