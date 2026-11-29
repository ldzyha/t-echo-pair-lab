#include "configuration.h"
#if HAS_SCREEN
#include "ClockRenderer.h"
#include "gps/RTC.h"
#include "gps/TimeFormatUtils.h"
#include "graphics/ScreenFonts.h"
#include "graphics/SharedUIDisplay.h"
#include "graphics/draw/UIRenderer.h"
#include "graphics/images.h"
#include "main.h"
#if defined(TTGO_T_ECHO_PLUS)
#include "graphics/draw/MessageRenderer.h"
#include "graphics/draw/PeerRenderer.h"
#include "mesh/DeliveryQueue.h"
#include "mesh/PeerStatus.h"
#endif
#if defined(TTGO_T_ECHO_PLUS) && !MESHTASTIC_EXCLUDE_ENVIRONMENTAL_SENSOR
#include "modules/Telemetry/EnvironmentTelemetry.h"
#elif defined(TTGO_T_ECHO_PLUS)
#define PAIR_HOME_HINTS 1
#include "GPS.h"
#include "input/MorseCode.h"
#include "input/MorseKeyer.h"
#include <algorithm>
#endif

#if !MESHTASTIC_EXCLUDE_BLUETOOTH
#include "nimble/NimbleBluetooth.h"
#endif

namespace graphics
{

namespace ClockRenderer
{

// Segment bitmaps for numerals 0-9 stored in flash to save RAM.
// Each row is a digit, each column is a segment state (1 = on, 0 = off).
// Segment layout reference:
//
//             ___1___
//           6 |     | 2
//             |_7___|
//           5 |     | 3
//             |___4_|
//
// Segment order: [1, 2, 3, 4, 5, 6, 7]
//
static const uint8_t PROGMEM digitSegments[10][7] = {
    {1, 1, 1, 1, 1, 1, 0}, // 0
    {0, 1, 1, 0, 0, 0, 0}, // 1
    {1, 1, 0, 1, 1, 0, 1}, // 2
    {1, 1, 1, 1, 0, 0, 1}, // 3
    {0, 1, 1, 0, 0, 1, 1}, // 4
    {1, 0, 1, 1, 0, 1, 1}, // 5
    {1, 0, 1, 1, 1, 1, 1}, // 6
    {1, 1, 1, 0, 0, 1, 0}, // 7
    {1, 1, 1, 1, 1, 1, 1}, // 8
    {1, 1, 1, 1, 0, 1, 1}  // 9
};

void drawSegmentedDisplayColon(OLEDDisplay *display, int x, int y, float scale)
{
    uint16_t segmentWidth = SEGMENT_WIDTH * scale;
    uint16_t segmentHeight = SEGMENT_HEIGHT * scale;

    uint16_t cellHeight = (segmentWidth * 2) + (segmentHeight * 3) + 8;

    uint16_t topAndBottomX = x + static_cast<uint16_t>(4 * scale);

    uint16_t quarterCellHeight = cellHeight / 4;

    uint16_t topY = y + quarterCellHeight;
    uint16_t bottomY = y + (quarterCellHeight * 3);

    display->fillRect(topAndBottomX, topY, segmentHeight, segmentHeight);
    display->fillRect(topAndBottomX, bottomY, segmentHeight, segmentHeight);
}

void drawSegmentedDisplayCharacter(OLEDDisplay *display, int x, int y, uint8_t number, float scale)
{
    // Read 7-segment pattern for the digit from flash
    uint8_t seg[7];
    for (uint8_t i = 0; i < 7; i++) {
        seg[i] = pgm_read_byte(&digitSegments[number][i]);
    }

    uint16_t segmentWidth = SEGMENT_WIDTH * scale;
    uint16_t segmentHeight = SEGMENT_HEIGHT * scale;

    // Precompute segment positions
    uint16_t segmentOneX = x + segmentHeight + 2;
    uint16_t segmentOneY = y;

    uint16_t segmentTwoX = segmentOneX + segmentWidth + 2;
    uint16_t segmentTwoY = segmentOneY + segmentHeight + 2;

    uint16_t segmentThreeX = segmentTwoX;
    uint16_t segmentThreeY = segmentTwoY + segmentWidth + 2 + segmentHeight + 2;

    uint16_t segmentFourX = segmentOneX;
    uint16_t segmentFourY = segmentThreeY + segmentWidth + 2;

    uint16_t segmentFiveX = x;
    uint16_t segmentFiveY = segmentThreeY;

    uint16_t segmentSixX = x;
    uint16_t segmentSixY = segmentTwoY;

    uint16_t segmentSevenX = segmentOneX;
    uint16_t segmentSevenY = segmentTwoY + segmentWidth + 2;

    // Draw only the active segments
    if (seg[0])
        drawHorizontalSegment(display, segmentOneX, segmentOneY, segmentWidth, segmentHeight);
    if (seg[1])
        drawVerticalSegment(display, segmentTwoX, segmentTwoY, segmentWidth, segmentHeight);
    if (seg[2])
        drawVerticalSegment(display, segmentThreeX, segmentThreeY, segmentWidth, segmentHeight);
    if (seg[3])
        drawHorizontalSegment(display, segmentFourX, segmentFourY, segmentWidth, segmentHeight);
    if (seg[4])
        drawVerticalSegment(display, segmentFiveX, segmentFiveY, segmentWidth, segmentHeight);
    if (seg[5])
        drawVerticalSegment(display, segmentSixX, segmentSixY, segmentWidth, segmentHeight);
    if (seg[6])
        drawHorizontalSegment(display, segmentSevenX, segmentSevenY, segmentWidth, segmentHeight);
}

void drawHorizontalSegment(OLEDDisplay *display, int x, int y, int width, int height)
{
    int halfHeight = height / 2;

    // draw central rectangle
    display->fillRect(x, y, width, height);

    // draw end triangles
    display->fillTriangle(x, y, x, y + height - 1, x - halfHeight, y + halfHeight);

    display->fillTriangle(x + width, y, x + width + halfHeight, y + halfHeight, x + width, y + height - 1);
}

void drawVerticalSegment(OLEDDisplay *display, int x, int y, int width, int height)
{
    int halfHeight = height / 2;

    // draw central rectangle
    display->fillRect(x, y, height, width);

    // draw end triangles
    display->fillTriangle(x + halfHeight, y - halfHeight, x + height - 1, y, x, y);

    display->fillTriangle(x, y + width, x + height - 1, y + width, x + halfHeight, y + width + halfHeight);
}

#ifdef PAIR_HOME_HINTS
namespace
{
constexpr int16_t CLOCK_TOP = 45, PEER_LINE_TOP = 87, LEGEND_TOP = 108, LEGEND_ROW = 13, LEGEND_ROWS = 6;
constexpr int16_t CODE_LEFT = 12, DOT_WIDTH = 3, DASH_WIDTH = 7, MARK_HEIGHT = 3, MARK_GAP = 2;

int16_t textWidth(OLEDDisplay *display, const char *text)
{
    return display->getStringWidth(text, strlen(text), true);
}

int16_t codeWidth(const char *pattern)
{
    int16_t width = 0;
    for (; *pattern; ++pattern)
        width += (*pattern == '.' ? DOT_WIDTH : DASH_WIDTH) + MARK_GAP;
    return width ? width - MARK_GAP : 0;
}

void drawCode(OLEDDisplay *display, int16_t x, int16_t y, const char *pattern)
{
    for (; *pattern; ++pattern) {
        const int16_t width = *pattern == '.' ? DOT_WIDTH : DASH_WIDTH;
        display->fillRect(x, y, width, MARK_HEIGHT);
        x += width + MARK_GAP;
    }
}

const char *legendPattern(const MorseCode::Shortcut &shortcut)
{
    return shortcut.hint ? MorseCode::patternFor(shortcut.typed) : nullptr;
}

// Every shortcut with its code and result, so nothing has to be memorised.
void drawShortcutLegend(OLEDDisplay *display, int16_t x, int16_t y)
{
    const int16_t column = display->getWidth() / 2;
    display->drawHorizontalLine(x, y + LEGEND_TOP - 3, display->getWidth());
    display->drawVerticalLine(x + column - 1, y + LEGEND_TOP, LEGEND_ROWS * LEGEND_ROW - 1);
    display->setFont(FONT_SMALL_LOCAL);
    display->setTextAlignment(TEXT_ALIGN_LEFT);
    // Labels line up after the longest code of their column.
    int16_t labelLeft[2] = {0, 0};
    uint8_t slot = 0;
    for (const auto &shortcut : MorseCode::SHORTCUTS) {
        const char *pattern = legendPattern(shortcut);
        if (!pattern || slot >= 2 * LEGEND_ROWS)
            continue;
        int16_t &left = labelLeft[slot++ / LEGEND_ROWS];
        if (shortcut.hint[0])
            left = std::max<int16_t>(left, CODE_LEFT + codeWidth(pattern) + 4);
    }
    slot = 0;
    for (const auto &shortcut : MorseCode::SHORTCUTS) {
        const char *pattern = legendPattern(shortcut);
        if (!pattern || slot >= 2 * LEGEND_ROWS)
            continue;
        const uint8_t side = slot / LEGEND_ROWS;
        const int16_t left = x + 2 + side * column, top = y + LEGEND_TOP + (slot % LEGEND_ROWS) * LEGEND_ROW;
        ++slot;
        display->drawString(left, top, shortcut.typed);
        drawCode(display, left + std::max<int16_t>(CODE_LEFT, textWidth(display, shortcut.typed) + 3), top + 6, pattern);
        if (shortcut.hint[0])
            display->drawString(left + labelLeft[side], top, shortcut.hint);
    }
}

// While keying, the clock area shows what has been typed so far.
bool drawMorseEntry(OLEDDisplay *display, int16_t x, int16_t y)
{
    const char *typed = nullptr;
    bool unknown = false;
    if (!MorseKeyer::progress(typed, unknown))
        return false;
    const int16_t width = display->getWidth(), center = x + width / 2;
    display->setTextAlignment(TEXT_ALIGN_LEFT);
    display->setFont(FONT_SMALL);
    display->drawString(x + 4, y + 23, u8"МОРЗЕ");
    if (unknown) {
        display->setFont(FONT_SMALL_LOCAL);
        display->setTextAlignment(TEXT_ALIGN_RIGHT);
        display->drawString(x + width - 4, y + 27, u8"знак не розпізнано");
    }
    char line[MorseCode::MAX_TEXT_BYTES + 2];
    snprintf(line, sizeof(line), "%s_", typed);
    const char *shown = line;
    display->setFont(FONT_MEDIUM);
    const bool large = textWidth(display, line) <= width - 8;
    if (!large)
        display->setFont(FONT_SMALL);
    // A long message keeps its tail in view; step over whole UTF-8 characters.
    while (*shown && textWidth(display, shown) > width - 8)
        for (++shown; (static_cast<uint8_t>(*shown) & 0xc0) == 0x80; ++shown)
            ;
    display->setTextAlignment(TEXT_ALIGN_CENTER);
    display->drawString(center, y + (large ? 44 : 48), shown);
    display->setFont(FONT_SMALL_LOCAL);
    char tip[64];
    const unsigned sendMs = MorseCode::MESSAGE_GAP_MS, cancelMs = MorseCode::CANCEL_HOLD_MS;
    snprintf(tip, sizeof(tip), u8"пауза %u,%u с: надіслати", sendMs / 1000, sendMs % 1000 / 100);
    display->drawString(center, y + 75, tip);
    snprintf(tip, sizeof(tip), u8"утримати %u,%u с: скасувати", cancelMs / 1000, cancelMs % 1000 / 100);
    display->drawString(center, y + 88, tip);
    return true;
}
} // namespace
#endif

void drawDigitalClockFrame(OLEDDisplay *display, OLEDDisplayUiState *state, int16_t x, int16_t y)
{
    display->clear();
    display->setTextAlignment(TEXT_ALIGN_LEFT);

    // === Set Title, Blank for Clock
    const char *titleStr = "";
    // === Header ===
    graphics::drawCommonHeader(display, x, y, titleStr, true, true);
#ifdef PAIR_HOME_HINTS
    if (drawMorseEntry(display, x, y)) {
        drawShortcutLegend(display, x, y);
        graphics::drawCommonFooter(display, x, y);
        return;
    }
#endif

    uint32_t rtc_sec = getValidTime(RTCQuality::RTCQualityDevice, true); // Display local timezone
    char timeString[16];
    const auto clockTime = TimeFormatUtils::formatClock(timeString, sizeof(timeString), rtc_sec, config.display.use_12h_clock);
    const int hour = clockTime.hour;
    const int second = clockTime.second;
    const bool isPM = clockTime.isPM;

    // Format seconds string
    char secondString[8];
    snprintf(secondString, sizeof(secondString), "%02d", second);

    static bool scaleInitialized = false;
    static float scale = 0.75f;
    static float segmentWidth = SEGMENT_WIDTH * 0.75f;
    static float segmentHeight = SEGMENT_HEIGHT * 0.75f;

    if (!scaleInitialized) {
#if defined(PAIR_HOME_HINTS)
        float screenwidth_target_ratio = 0.50f; // The lower half belongs to the shortcut legend.
#elif defined(TTGO_T_ECHO_PLUS)
        float screenwidth_target_ratio = 0.60f; // Reserve the lower third for readable sensor values.
#elif defined(DISPLAY_FORCE_SMALL_FONTS)
        float screenwidth_target_ratio = 0.70f; // Target 70% of display width (adjustable)
#else
        float screenwidth_target_ratio = 0.80f; // Target 80% of display width (adjustable)
#endif
        float max_scale = 3.5f; // Safety limit to avoid runaway scaling
        float step = 0.05f;     // Step increment per iteration

        float target_width = display->getWidth() * screenwidth_target_ratio;
        float target_height =
            display->getHeight() -
            ((currentResolution == ScreenResolution::High)
                 ? 46
                 : 33); // Be careful adjusting this number, we have to account for header and the text under the time

        float calculated_width_size = 0.0f;
        float calculated_height_size = 0.0f;

        while (true) {
            segmentWidth = SEGMENT_WIDTH * scale;
            segmentHeight = SEGMENT_HEIGHT * scale;

            calculated_width_size = segmentHeight + ((segmentWidth + (segmentHeight * 2) + 4) * 4);
            calculated_height_size = segmentHeight + ((segmentHeight + (segmentHeight * 2) + 4) * 2);

            if (calculated_width_size >= target_width || calculated_height_size >= target_height || scale >= max_scale) {
                break;
            }

            scale += step;
        }

        // If we overshot width, back off one step and recompute segment sizes
        if (calculated_width_size > target_width || calculated_height_size > target_height) {
            scale -= step;
            segmentWidth = SEGMENT_WIDTH * scale;
            segmentHeight = SEGMENT_HEIGHT * scale;
        }

        scaleInitialized = true;
    }

    // calculate hours:minutes string width
    size_t len = strlen(timeString);
    uint16_t timeStringWidth = len * 5;

    for (size_t i = 0; clockTime.valid && i < len; i++) {
        char character = timeString[i];

        if (character == ':') {
            timeStringWidth += segmentHeight;
        } else {
            timeStringWidth += segmentWidth + (segmentHeight * 2) + 4;
        }
    }

    uint16_t hourMinuteTextX = (display->getWidth() / 2) - (timeStringWidth / 2);
    uint16_t startingHourMinuteTextX = hourMinuteTextX;

    uint16_t hourMinuteTextY = (display->getHeight() / 2) - (((segmentWidth * 2) + (segmentHeight * 3) + 8) / 2) + 2;
#ifdef PAIR_HOME_HINTS
    hourMinuteTextY = CLOCK_TOP;
#endif

    if (!clockTime.valid) {
        display->setFont(FONT_LARGE);
        display->setTextAlignment(TEXT_ALIGN_CENTER);
#ifdef PAIR_HOME_HINTS
        display->drawString(x + display->getWidth() / 2, y + CLOCK_TOP, timeString);
        // Without a clock the radio also refuses GPS; a phone or PC connection sets both right.
        display->setFont(FONT_SMALL_LOCAL);
        display->drawString(x + display->getWidth() / 2, y + CLOCK_TOP + 28, u8"час: підключи телефон");
#else
        display->drawString(x + display->getWidth() / 2, y + display->getHeight() / 2 - FONT_HEIGHT_LARGE / 2, timeString);
#endif
        display->setTextAlignment(TEXT_ALIGN_LEFT);
    }

    // iterate over characters in hours:minutes string and draw segmented characters
    for (size_t i = 0; clockTime.valid && i < len; i++) {
        char character = timeString[i];

        if (character == ':') {
            drawSegmentedDisplayColon(display, hourMinuteTextX, hourMinuteTextY, scale);

            hourMinuteTextX += segmentHeight + 6;
            if (scale >= 2.0f) {
                hourMinuteTextX += (uint16_t)(4.5f * scale);
            }
        } else {
            drawSegmentedDisplayCharacter(display, hourMinuteTextX, hourMinuteTextY, character - '0', scale);

            hourMinuteTextX += segmentWidth + (segmentHeight * 2) + 4;
        }

        hourMinuteTextX += 5;
    }

    // draw seconds string + AM/PM
    display->setFont(FONT_SMALL);
    int xOffset = -1;
    if (currentResolution == ScreenResolution::High) {
        xOffset = 0;
    }
    if (hour >= 10) {
        if (currentResolution == ScreenResolution::High) {
            xOffset += 32;
        } else {
            xOffset += 18;
        }
    }

    if (clockTime.valid && config.display.use_12h_clock) {
#ifdef PAIR_HOME_HINTS
        display->drawString(startingHourMinuteTextX + timeStringWidth + 2, hourMinuteTextY + 22, isPM ? "pm" : "am");
#else
        display->drawString(startingHourMinuteTextX + xOffset, (display->getHeight() - hourMinuteTextY) - 1, isPM ? "pm" : "am");
#endif
    }

#ifndef USE_EINK
    xOffset = (currentResolution == ScreenResolution::High) ? 18 : 10;
    if (scale >= 2.0f) {
        xOffset -= (int)(4.5f * scale);
    }
    if (clockTime.valid)
        display->drawString(startingHourMinuteTextX + timeStringWidth - xOffset, (display->getHeight() - hourMinuteTextY) - 1,
                            secondString);
#endif

#if defined(TTGO_T_ECHO_PLUS)
    display->setFont(FONT_SMALL);
    auto *peer = PeerStatus::getPeer();
    char peerLink[18];
    const uint32_t heardAge = peer ? PeerStatus::rxAgeSeconds() : UINT32_MAX;
    if (heardAge == UINT32_MAX)
        snprintf(peerLink, sizeof(peerLink), "RX ?");
    else if (heardAge < 60)
        snprintf(peerLink, sizeof(peerLink), "RX <1m");
    else if (heardAge < 3600)
        snprintf(peerLink, sizeof(peerLink), "RX %lum", (unsigned long)(heardAge / 60));
    else if (heardAge < 24 * 3600)
        snprintf(peerLink, sizeof(peerLink), "RX %luh", (unsigned long)(heardAge / 3600));
    else
        snprintf(peerLink, sizeof(peerLink), "RX >1d");
    display->setTextAlignment(TEXT_ALIGN_LEFT);
    display->drawString(x + 4, y + 23, peerLink);
    display->setTextAlignment(TEXT_ALIGN_CENTER);
#ifdef PAIR_HOME_HINTS
    char middle[24];
    const bool gpsDoubted = gps && (gps->isPlaceRejected() || (gps->isTimeRejected() && hasTrustedLocalTime()));
    if (DeliveryQueue::pendingCount())
        snprintf(middle, sizeof(middle), u8"черга %u", (unsigned)DeliveryQueue::pendingCount());
    else if (gpsDoubted) // The fix contradicts what we know; places shown are the last believed ones.
        snprintf(middle, sizeof(middle), u8"GPS хибний");
    else
        snprintf(middle, sizeof(middle), "%s", owner.short_name);
    const bool narrow = textWidth(display, middle) <= 76;
    if (!narrow)
        display->setFont(FONT_SMALL_LOCAL);
    display->drawString(x + display->getWidth() / 2, y + (narrow ? 23 : 27), middle);
    display->setFont(FONT_SMALL);
#else
    display->drawString(x + display->getWidth() / 2, y + 23, owner.short_name);
#endif
    char newMessages[16];
    snprintf(newMessages, sizeof(newMessages), "MSG:%u", MessageRenderer::getNewMessageCount());
    display->setTextAlignment(TEXT_ALIGN_RIGHT);
    display->drawString(x + display->getWidth() - 4, y + 23, newMessages);
#endif

#if defined(TTGO_T_ECHO_PLUS) && !MESHTASTIC_EXCLUDE_ENVIRONMENTAL_SENSOR
    const auto environment = getLocalEnvironmentSnapshot();
    const bool fresh = environment.state == LocalEnvironmentState::FRESH && environment.hasSample &&
                       environment.metrics.has_temperature && environment.metrics.has_relative_humidity &&
                       environment.metrics.has_barometric_pressure;
    char conditions[40];
    display->setTextAlignment(TEXT_ALIGN_CENTER);
    display->setFont(FONT_MEDIUM);
    if (fresh)
        snprintf(conditions, sizeof(conditions), "BME ~%.1f C", environment.metrics.temperature);
    else if (environment.state == LocalEnvironmentState::READ_ERROR)
        snprintf(conditions, sizeof(conditions), "BME error");
    else if (environment.state == LocalEnvironmentState::STALE)
        snprintf(conditions, sizeof(conditions), "BME old");
    else
        snprintf(conditions, sizeof(conditions), "BME wait");
    display->drawString(x + display->getWidth() / 2, y + 45, conditions);
    if (fresh)
        snprintf(conditions, sizeof(conditions), "RH ~%.0f%%", environment.metrics.relative_humidity);
    else
        snprintf(conditions, sizeof(conditions), "RH --");
    display->drawString(x + display->getWidth() / 2, y + display->getHeight() - 68, conditions);
    display->setFont(FONT_SMALL);
    if (fresh)
        snprintf(conditions, sizeof(conditions), "%.0f hPa / %lus", environment.metrics.barometric_pressure,
                 (unsigned long)environment.ageSeconds);
    else if (environment.hasSample && environment.ageSeconds < 3600)
        snprintf(conditions, sizeof(conditions), "Last sample %lum", (unsigned long)(environment.ageSeconds / 60));
    else if (environment.hasSample)
        snprintf(conditions, sizeof(conditions), "Last sample >1h");
    else
        snprintf(conditions, sizeof(conditions), "No valid sample");
    display->drawString(x + display->getWidth() / 2, y + display->getHeight() - 37, conditions);

#elif defined(PAIR_HOME_HINTS)
    // One line says where the partner is and how fresh that is; the rest is the legend.
    char summary[64];
    const auto place = PeerRenderer::peerPlace();
    const char *peerName = peer && peer->has_user ? peer->user.short_name : "?";
    if (place.known) {
        char distance[20], age[16];
        PeerRenderer::formatDistance(distance, sizeof(distance), place);
        PeerRenderer::formatAge(age, sizeof(age), place.reportAge);
        snprintf(summary, sizeof(summary), u8"%s %s · %s · %s", peerName, distance, PeerRenderer::compassName(place.bearing),
                 age);
    } else {
        snprintf(summary, sizeof(summary), u8"%s · місце невідоме", peerName);
    }
    display->setTextAlignment(TEXT_ALIGN_CENTER);
    display->setFont(FONT_SMALL);
    const bool roomy = textWidth(display, summary) <= display->getWidth() - 8;
    if (!roomy)
        display->setFont(FONT_SMALL_LOCAL);
    display->drawString(x + display->getWidth() / 2, y + PEER_LINE_TOP + (roomy ? 0 : 4), summary);
    drawShortcutLegend(display, x, y);
#endif
    graphics::drawCommonFooter(display, x, y);
}

// Draw an analog clock
void drawAnalogClockFrame(OLEDDisplay *display, OLEDDisplayUiState *state, int16_t x, int16_t y)
{
    display->setTextAlignment(TEXT_ALIGN_LEFT);
    // === Set Title, Blank for Clock
    const char *titleStr = "";
    // === Header ===
    graphics::drawCommonHeader(display, x, y, titleStr, true, true);

    // clock face center coordinates
    int16_t centerX = display->getWidth() / 2;
    int16_t centerY = display->getHeight() / 2;

    // clock face radius
    int16_t radius = (std::min(display->getWidth(), display->getHeight()) / 2) * 0.9;
#ifdef T_WATCH_S3
    radius = (display->getWidth() / 2) * 0.8;
#endif

    // noon (0 deg) coordinates (outermost circle)
    int16_t noonX = centerX;
    int16_t noonY = centerY - radius;

    // second hand radius and y coordinate (outermost circle)
    int16_t secondHandNoonY = noonY + 1;

    // tick mark outer y coordinate; (first nested circle)
    int16_t tickMarkOuterNoonY = secondHandNoonY;

    double secondsTickMarkInnerNoonY = noonY + ((currentResolution == ScreenResolution::High) ? 8 : 4);
    double hoursTickMarkInnerNoonY = noonY + ((currentResolution == ScreenResolution::High) ? 16 : 6);

    // minute hand y coordinate
    int16_t minuteHandNoonY = secondsTickMarkInnerNoonY + 4;

    // hour string y coordinate
    int16_t hourStringNoonY = minuteHandNoonY + 18;

    // hour hand radius and y coordinate
    int16_t hourHandRadius = radius * 0.35;
    if (currentResolution == ScreenResolution::High) {
        hourHandRadius = radius * 0.55;
    }
    int16_t hourHandNoonY = centerY - hourHandRadius;

    display->setColor(OLEDDISPLAY_COLOR::WHITE);
    display->drawCircle(centerX, centerY, radius);

    uint32_t rtc_sec = getValidTime(RTCQuality::RTCQualityDevice, true); // Display local timezone
    if (rtc_sec > 0) {
        int hour, minute, second;
        decomposeTime(rtc_sec, hour, minute, second);

        if (config.display.use_12h_clock) {
            bool isPM = hour >= 12;
            display->setFont(FONT_SMALL);
            int yOffset = (currentResolution == ScreenResolution::High) ? 1 : 0;
#ifdef USE_EINK
            yOffset += 3;
#endif
            display->drawString(centerX - (display->getStringWidth(isPM ? "pm" : "am") / 2), centerY + yOffset,
                                isPM ? "pm" : "am");
        }
        hour %= 12;
        if (hour == 0)
            hour = 12;

        int16_t degreesPerHour = 30;
        int16_t degreesPerMinuteOrSecond = 6;

        double hourBaseAngle = hour * degreesPerHour;
        double hourAngleOffset = ((double)minute / 60) * degreesPerHour;
        double hourAngle = radians(hourBaseAngle + hourAngleOffset);

        double minuteBaseAngle = minute * degreesPerMinuteOrSecond;
        double minuteAngleOffset = ((double)second / 60) * degreesPerMinuteOrSecond;
        double minuteAngle = radians(minuteBaseAngle + minuteAngleOffset);

        double secondAngle = radians(second * degreesPerMinuteOrSecond);

        double hourX = sin(-hourAngle) * (hourHandNoonY - centerY) + noonX;
        double hourY = cos(-hourAngle) * (hourHandNoonY - centerY) + centerY;

        double minuteX = sin(-minuteAngle) * (minuteHandNoonY - centerY) + noonX;
        double minuteY = cos(-minuteAngle) * (minuteHandNoonY - centerY) + centerY;

        double secondX = sin(-secondAngle) * (secondHandNoonY - centerY) + noonX;
        double secondY = cos(-secondAngle) * (secondHandNoonY - centerY) + centerY;

        display->setFont(FONT_MEDIUM);

        // draw minute and hour tick marks and hour numbers
        for (uint16_t angle = 0; angle < 360; angle += 6) {
            double angleInRadians = radians(angle);

            double sineAngleInRadians = sin(-angleInRadians);
            double cosineAngleInRadians = cos(-angleInRadians);

            double endX = sineAngleInRadians * (tickMarkOuterNoonY - centerY) + noonX;
            double endY = cosineAngleInRadians * (tickMarkOuterNoonY - centerY) + centerY;

            if (angle % degreesPerHour == 0) {
                double startX = sineAngleInRadians * (hoursTickMarkInnerNoonY - centerY) + noonX;
                double startY = cosineAngleInRadians * (hoursTickMarkInnerNoonY - centerY) + centerY;

                // draw hour tick mark
                display->drawLine(startX, startY, endX, endY);

                static char buffer[2];

                uint8_t hourInt = (angle / 30);

                if (hourInt == 0) {
                    hourInt = 12;
                }

                // hour number x offset needs to be adjusted for some cases
                int8_t hourStringXOffset;
                int8_t hourStringYOffset = 13;

                switch (hourInt) {
                case 3:
                    hourStringXOffset = 5;
                    break;
                case 9:
                    hourStringXOffset = 7;
                    break;
                case 10:
                case 11:
                    hourStringXOffset = 8;
                    break;
                case 12:
                    hourStringXOffset = 13;
                    break;
                default:
                    hourStringXOffset = 6;
                    break;
                }

                double hourStringX = (sineAngleInRadians * (hourStringNoonY - centerY) + noonX) - hourStringXOffset;
                double hourStringY = (cosineAngleInRadians * (hourStringNoonY - centerY) + centerY) - hourStringYOffset;

#ifdef T_WATCH_S3
                // draw hour number
                display->drawStringf(hourStringX, hourStringY, buffer, "%d", hourInt);
#else
#ifdef USE_EINK
                if (currentResolution == ScreenResolution::High) {
                    // draw hour number
                    display->drawStringf(hourStringX, hourStringY, buffer, "%d", hourInt);
                }
#else
                if (currentResolution == ScreenResolution::High &&
                    (hourInt == 3 || hourInt == 6 || hourInt == 9 || hourInt == 12)) {
                    // draw hour number
                    display->drawStringf(hourStringX, hourStringY, buffer, "%d", hourInt);
                }
#endif
#endif
            }

            if (angle % degreesPerMinuteOrSecond == 0) {
                double startX = sineAngleInRadians * (secondsTickMarkInnerNoonY - centerY) + noonX;
                double startY = cosineAngleInRadians * (secondsTickMarkInnerNoonY - centerY) + centerY;

                if (currentResolution == ScreenResolution::High) {
                    // draw minute tick mark
                    display->drawLine(startX, startY, endX, endY);
                }
            }
        }

        // draw hour hand
        display->drawLine(centerX, centerY, hourX, hourY);

        // draw minute hand
        display->drawLine(centerX, centerY, minuteX, minuteY);
#ifndef USE_EINK
        // draw second hand
        display->drawLine(centerX, centerY, secondX, secondY);
#endif
    }
    graphics::drawCommonFooter(display, x, y);
}

} // namespace ClockRenderer

} // namespace graphics
#endif
