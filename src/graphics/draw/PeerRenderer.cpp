#include "configuration.h"
#if HAS_SCREEN && defined(TTGO_T_ECHO_PLUS)
#include "GPS.h"
#include "NodeDB.h"
#include "PeerRenderer.h"
#include "gps/GeoCoord.h"
#include "graphics/ScreenFonts.h"
#include "graphics/SharedUIDisplay.h"
#include "mesh/DeliveryQueue.h"
#include "mesh/PeerStatus.h"
#include <cmath>

namespace graphics::PeerRenderer
{
void formatAge(char *out, size_t length, uint32_t seconds)
{
    if (seconds == UINT32_MAX)
        snprintf(out, length, "?");
    else if (seconds < 60)
        snprintf(out, length, u8"%lu с", (unsigned long)seconds);
    else if (seconds < 3600)
        snprintf(out, length, u8"%lu хв", (unsigned long)(seconds / 60));
    else if (seconds < 86400)
        snprintf(out, length, u8"%lu год", (unsigned long)(seconds / 3600));
    else
        snprintf(out, length, u8"%lu дн", (unsigned long)(seconds / 86400));
}

PeerPlace peerPlace()
{
    PeerPlace place;
    const auto *peer = PeerStatus::getPeer();
    const auto *self = nodeDB ? nodeDB->getMeshNode(nodeDB->getNodeNum()) : nullptr;
    if (!peer || !self || !nodeDB->hasValidPosition(peer) || !nodeDB->hasValidPosition(self))
        return place;
    const double ownLat = self->position.latitude_i * 1e-7, ownLon = self->position.longitude_i * 1e-7;
    const double peerLat = peer->position.latitude_i * 1e-7, peerLon = peer->position.longitude_i * 1e-7;
    place.known = true;
    place.ownCurrent = gps && gps->hasLock() && nodeDB->hasLocalPositionSinceBoot();
    place.meters = GeoCoord::latLongToMeter(ownLat, ownLon, peerLat, peerLon);
    place.bearing = ((int)lround(GeoCoord::toDegrees(GeoCoord::bearing(ownLat, ownLon, peerLat, peerLon))) + 360) % 360;
    place.reportAge = PeerStatus::ageSeconds(peer->position.time);
    return place;
}

const char *compassName(int bearing)
{
    static const char *const names[] = {u8"Пн", u8"ПнСх", u8"Сх", u8"ПдСх", u8"Пд", u8"ПдЗх", u8"Зх", u8"ПнЗх"};
    return names[((bearing % 360 + 360) % 360 + 22) / 45 % 8];
}

void formatDistance(char *out, size_t length, const PeerPlace &place)
{
    // "~" marks a distance measured from our own last known place rather than a live fix.
    const char *approximate = place.ownCurrent ? "" : "~";
    if (place.meters < 1000)
        snprintf(out, length, u8"%s%.0f м", approximate, place.meters);
    else
        snprintf(out, length, u8"%s%.1f км", approximate, place.meters / 1000.0f);
}

static void drawLine(OLEDDisplay *display, int16_t center, int16_t y, const char *line, const uint8_t *font = FONT_SMALL)
{
    display->setFont(font);
    if (display->getStringWidth(line) > display->getWidth() - 8)
        display->setFont(FONT_SMALL_LOCAL);
    display->drawString(center, y, line);
}

// North-up sketch: we are the centre, the peer is the dot on the rim in its compass direction.
static void drawRadar(OLEDDisplay *display, int16_t cx, int16_t cy, int16_t radius, const PeerPlace &place)
{
    display->drawCircle(cx, cy, radius);
    display->fillCircle(cx, cy, 2);
    display->setFont(FONT_SMALL_LOCAL);
    display->setTextAlignment(TEXT_ALIGN_CENTER);
    display->drawString(cx, cy - radius - 13, u8"Пн");
    display->drawLine(cx, cy - radius, cx, cy - radius + 5);
    if (!place.known || place.meters < 1)
        return;
    const float angle = place.bearing * (float)M_PI / 180.0f;
    const int16_t px = cx + (int16_t)lroundf(sinf(angle) * radius), py = cy - (int16_t)lroundf(cosf(angle) * radius);
    display->drawLine(cx, cy, px, py);
    display->fillCircle(px, py, 5);
}

void drawPeerFrame(OLEDDisplay *display, OLEDDisplayUiState *, int16_t x, int16_t y)
{
    display->clear();
    drawCommonHeader(display, x, y, "Peer", true, true);
    display->setTextAlignment(TEXT_ALIGN_CENTER);
    const int16_t center = x + display->getWidth() / 2;
    const auto *peer = PeerStatus::getPeer();
    if (!peer) {
        drawLine(display, center, y + 60, u8"Пару не знайдено");
        drawCommonFooter(display, x, y);
        return;
    }

    char line[64], age[16];
    const PeerPlace place = peerPlace();
    const char *name = peer->has_user ? peer->user.short_name : "?";
    if (place.known) {
        char distance[20];
        formatDistance(distance, sizeof(distance), place);
        snprintf(line, sizeof(line), "%s %s", name, distance);
    } else {
        snprintf(line, sizeof(line), "%s", name);
    }
    drawLine(display, center, y + 24, line, FONT_MEDIUM);

    if (place.known) {
        formatAge(age, sizeof(age), place.reportAge);
        snprintf(line, sizeof(line), u8"%s · місце %s", compassName(place.bearing), age);
    } else {
        snprintf(line, sizeof(line), "%s",
                 gps && gps->isTimeRejected()    ? u8"Час GPS хибний"
                 : gps && gps->isPlaceRejected() ? u8"GPS: хибне місце"
                 : nodeDB->hasValidPosition(peer) ? u8"Свого місця ще немає"
                                                  : u8"Місце пари невідоме");
    }
    drawLine(display, center, y + 54, line);

    const uint32_t heardAge = PeerStatus::rxAgeSeconds();
    if (heardAge == UINT32_MAX) {
        snprintf(line, sizeof(line), u8"Ефір: ще не чути");
    } else {
        formatAge(age, sizeof(age), heardAge);
        snprintf(line, sizeof(line), u8"Ефір: %s тому", age);
    }
    if (DeliveryQueue::pendingCount())
        snprintf(line + strlen(line), sizeof(line) - strlen(line), u8" · черга %u", (unsigned)DeliveryQueue::pendingCount());
    drawLine(display, center, y + 75, line);

    drawRadar(display, center, y + 142, 34, place);
    drawCommonFooter(display, x, y);
}
} // namespace graphics::PeerRenderer
#endif
