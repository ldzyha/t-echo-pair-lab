#pragma once
#include "configuration.h"
#include "main.h"
#include <cstddef>
#include <cstdint>

// Vibration patterns for the T-Echo Plus DRV2605 (effect library 1).
namespace PairHaptics
{
constexpr uint8_t CLICK = 1, DOUBLE_CLICK = 10, BUZZ = 14, LONG_ALERT = 16;
constexpr uint8_t PAUSE_150_MS = 0x80 | 15;
constexpr uint32_t SOS_NAG_MS = 30000;

constexpr uint8_t DOT[] = {CLICK};
constexpr uint8_t DASH[] = {BUZZ};
constexpr uint8_t SENT[] = {DOUBLE_CLICK};
constexpr uint8_t CANCELLED[] = {CLICK, PAUSE_150_MS, CLICK, PAUSE_150_MS, CLICK};
constexpr uint8_t MESSAGE[] = {BUZZ, PAUSE_150_MS, BUZZ};
constexpr uint8_t SOS[] = {LONG_ALERT, PAUSE_150_MS, LONG_ALERT, PAUSE_150_MS, LONG_ALERT};

template <size_t N> inline void load(const uint8_t (&effects)[N])
{
#ifdef HAS_DRV2605
    static_assert(N < 8, "The sequencer has eight slots including the terminator");
    for (size_t i = 0; i < N; ++i)
        drv.setWaveform(i, effects[i]);
    drv.setWaveform(N, 0);
#endif
}

template <size_t N> inline void play(const uint8_t (&effects)[N])
{
#ifdef HAS_DRV2605
    load(effects);
    drv.go();
#endif
}
} // namespace PairHaptics
