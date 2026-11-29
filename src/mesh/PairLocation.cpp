#include "configuration.h"
#if defined(TTGO_T_ECHO_PLUS)
#include "GPS.h"
#include "MeshService.h"
#include "NodeDB.h"
#include "PairLocation.h"
#include "PeerStatus.h"
#include "Router.h"
#include "Throttle.h"
#include "gps/RTC.h"
#include "graphics/Screen.h"
#include "input/MorseCode.h"
#include "input/QuickHeart.h"
#include "mesh-pb-constants.h"
#include "modules/PositionModule.h"
#include <ctime>

namespace PairLocation
{
static uint32_t lastAutoReplyMs = 0;
static bool autoReplied = false;

static void notify(const char *message)
{
#if HAS_SCREEN
    if (screen)
        screen->showSimpleBanner(message, 2500);
#endif
}

static void sendPin(uint32_t self, int32_t latitudeI, int32_t longitudeI, uint32_t fixTime, bool current, uint32_t age)
{
    meshtastic_Waypoint pin = meshtastic_Waypoint_init_default;
    pin.id = pinId(self);
    pin.has_latitude_i = pin.has_longitude_i = true;
    pin.latitude_i = latitudeI;
    pin.longitude_i = longitudeI;
    // Without a trusted clock an "expiry" would already be in the past for the receiver.
    const uint32_t now = getValidTime(RTCQuality::RTCQualityDevice);
    pin.expire = now ? now + PIN_LIFETIME_SECS : INT32_MAX;
    pin.icon = PIN_ICON;
    const uint32_t localNow = getValidTime(RTCQuality::RTCQualityDevice, true);
    const time_t local = localNow && fixTime && now >= fixTime ? localNow - (now - fixTime) : 0;
    struct tm fix {
    };
    if (local && gmtime_r(&local, &fix))
        snprintf(pin.name, sizeof(pin.name), "%s %02d:%02d", owner.short_name, fix.tm_hour, fix.tm_min);
    else
        snprintf(pin.name, sizeof(pin.name), "%s", owner.short_name);
    formatAge(pin.description, sizeof(pin.description), current, age);

    auto *packet = router->allocForSending();
    if (!packet)
        return;
    packet->to = NODENUM_BROADCAST;
    packet->channel = 0;
    packet->want_ack = false;
    packet->decoded.portnum = meshtastic_PortNum_WAYPOINT_APP;
    packet->decoded.payload.size =
        pb_encode_to_bytes(packet->decoded.payload.bytes, sizeof(packet->decoded.payload.bytes), &meshtastic_Waypoint_msg, &pin);
    if (!packet->decoded.payload.size) {
        packetPool.release(packet);
        return;
    }
    service->sendToMesh(packet, RX_SRC_LOCAL, true);
}

bool share(bool automatic)
{
    if (!nodeDB || !router || !service)
        return false;
    const uint32_t self = nodeDB->getNodeNum();
    if (!QuickHeart::targetFor(self, PeerStatus::NODE_A, PeerStatus::NODE_B))
        return false;
    const auto *me = nodeDB->getMeshNode(self);
    if (!me || !nodeDB->hasValidPosition(me)) {
        // The peer asked, so answer instead of staying silent.
        if (automatic)
            QuickHeart::sendText(u8"Місце невідоме: ще немає GPS");
        else
            notify(u8"Немає GPS");
        return false;
    }
    const bool current = gps && gps->hasLock() && nodeDB->hasLocalPositionSinceBoot();
    const uint32_t age = ageSeconds(getValidTime(RTCQuality::RTCQualityDevice), me->position.time);
    char text[96];
    formatText(text, sizeof(text), me->position.latitude_i, me->position.longitude_i, current, age);
    QuickHeart::sendText(text);
    sendPin(self, me->position.latitude_i, me->position.longitude_i, me->position.time, current, age);
    if (current && positionModule)
        positionModule->sendOurPosition();
    if (!automatic)
        notify(current ? u8"Місце надіслано" : u8"Надіслано останнє місце");
    return true;
}

void onPeerText(uint32_t from, const uint8_t *text, size_t size)
{
    if (!nodeDB || from != QuickHeart::targetFor(nodeDB->getNodeNum(), PeerStatus::NODE_A, PeerStatus::NODE_B))
        return;
    const size_t asked = sizeof(MorseCode::ASK_LOCATION_TEXT) - 1;
    if (size != asked || memcmp(text, MorseCode::ASK_LOCATION_TEXT, asked))
        return;
    if (autoReplied && Throttle::isWithinTimespanMs(lastAutoReplyMs, AUTO_REPLY_MIN_MS))
        return;
    autoReplied = true;
    lastAutoReplyMs = millis();
    share(true);
}
} // namespace PairLocation
#endif
