#pragma once

#include <OLEDDisplay.h>
#include <OLEDDisplayUi.h>

namespace graphics::PeerRenderer
{
// Where the paired radio was last reported, relative to our own current or last known place.
struct PeerPlace {
    bool known = false;      // Both places are known.
    bool ownCurrent = false; // Our own place is a live GPS fix.
    float meters = 0;
    int bearing = 0; // Degrees clockwise from north.
    uint32_t reportAge = UINT32_MAX;
};
PeerPlace peerPlace();
const char *compassName(int bearing);
void formatDistance(char *out, size_t length, const PeerPlace &place);
void formatAge(char *out, size_t length, uint32_t seconds);

void drawPeerFrame(OLEDDisplay *display, OLEDDisplayUiState *state, int16_t x, int16_t y);
} // namespace graphics::PeerRenderer
