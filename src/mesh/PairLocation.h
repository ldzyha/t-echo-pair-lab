#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>

// Location exchange between the two paired radios: a map pin (waypoint), a readable text and,
// when the fix is current, an ordinary position update.
namespace PairLocation
{
constexpr uint32_t PIN_LIFETIME_SECS = 12 * 60 * 60;
constexpr uint32_t AUTO_REPLY_MIN_MS = 30000;
constexpr uint32_t PIN_ICON = 0x1F4CD;

// A fixed ID per sender makes each new pin replace the previous one in the phone app.
inline uint32_t pinId(uint32_t self)
{
    const uint32_t id = self ^ 0x50494e31u;
    return id ? id : 1;
}

inline uint32_t ageSeconds(uint32_t now, uint32_t fixTime)
{
    return now && fixTime && now >= fixTime ? now - fixTime : UINT32_MAX;
}

inline void formatAge(char *out, size_t length, bool current, uint32_t age)
{
    if (current)
        snprintf(out, length, u8"зараз");
    else if (age == UINT32_MAX)
        snprintf(out, length, u8"давнє");
    else if (age < 3600)
        snprintf(out, length, u8"%lu хв тому", (unsigned long)(age / 60));
    else if (age < 48 * 3600)
        snprintf(out, length, u8"%lu год тому", (unsigned long)(age / 3600));
    else
        snprintf(out, length, u8"%lu дн тому", (unsigned long)(age / 86400));
}

// Coordinates as plain text survive the delivery queue and can be pasted into any map.
inline void formatText(char *out, size_t length, int32_t latitudeI, int32_t longitudeI, bool current, uint32_t age)
{
    char when[32];
    formatAge(when, sizeof(when), current, age);
    snprintf(out, length, u8"Моє місце %.5f,%.5f (%s)", latitudeI * 1e-7, longitudeI * 1e-7, when);
}

// Sends our current or last known place to the paired radio. Returns false when no place is known.
bool share(bool automatic);
// Answers the peer's "where are you" text without any action on this radio.
void onPeerText(uint32_t from, const uint8_t *text, size_t size);
} // namespace PairLocation
