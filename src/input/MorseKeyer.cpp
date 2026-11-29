#include "configuration.h"
#if defined(TTGO_T_ECHO_PLUS)
#include "MorseCode.h"
#include "MorseKeyer.h"
#include "PairHaptics.h"
#include "QuickHeart.h"
#include "Throttle.h"
#include "concurrency/OSThread.h"
#include "graphics/Screen.h"
#include "main.h"
#include "mesh/PairLocation.h"

namespace MorseKeyer
{
namespace
{
constexpr uint8_t EDGE_CAP = 32;
constexpr uint32_t SETTLE_MS = 800; // Button events still in flight after keying ends.
volatile uint32_t edgeAt[EDGE_CAP];
volatile bool edgeDown[EDGE_CAP];
volatile uint8_t edgeHead = 0, edgeTail = 0;
volatile bool keying = false;
bool settling = false;
uint32_t endedMs = 0;
MorseCode::Decoder decoder;

void show(const char *message, uint32_t durationMs)
{
#if HAS_SCREEN
    if (screen)
        screen->showSimpleBanner(message, durationMs);
#endif
}

void showProgress()
{
#if HAS_SCREEN
    // The home screen draws the typed text above the shortcut legend.
    if (screen && screen->showHomeNow())
        return;
#endif
    char banner[160];
    snprintf(banner, sizeof(banner), u8"МОРЗЕ\n%s_%s", decoder.getText(), decoder.lastWasUnknown() ? "\n?" : "");
    show(banner, MorseCode::IDLE_EXIT_MS + MorseCode::MESSAGE_GAP_MS);
}

void leave(const char *message)
{
    keying = false;
    settling = true;
    endedMs = millis();
    show(message, 2500);
}

void finish()
{
    const char *typed = decoder.getText();
    const auto *shortcut = MorseCode::shortcutFor(typed);
    const char *text = shortcut ? shortcut->text : typed;
    bool sent = true;
    if (!shortcut || shortcut->action != MorseCode::Action::SHARE_LOCATION)
        sent = QuickHeart::sendText(text);
    if (shortcut && (shortcut->action == MorseCode::Action::SHARE_LOCATION || shortcut->action == MorseCode::Action::SOS))
        sent = PairLocation::share(shortcut->action == MorseCode::Action::SOS) || sent;
    if (!sent) {
        // The failing step has already explained itself on screen.
        keying = false;
        settling = true;
        endedMs = millis();
        return;
    }
    PairHaptics::play(PairHaptics::SENT);
    char banner[160];
    snprintf(banner, sizeof(banner), u8"Надіслано:\n%s", text);
    leave(banner);
}

class Thread : public concurrency::OSThread
{
  public:
    Thread() : concurrency::OSThread("MorseKeyer") {}
    void wake()
    {
        enabled = true;
        setIntervalFromNow(0);
    }

  protected:
    int32_t runOnce() override
    {
        if (!keying)
            return disable();
        bool changed = false;
        while (edgeTail != edgeHead) {
            const uint32_t at = edgeAt[edgeTail];
            const bool down = edgeDown[edgeTail];
            edgeTail = (edgeTail + 1) % EDGE_CAP;
            if (down) {
                changed |= decoder.press(at);
            } else if (decoder.release(at)) {
                changed = true;
                if (decoder.getState() == MorseCode::Decoder::State::KEYING) {
                    const char *symbols = decoder.getSymbols();
                    const size_t count = strlen(symbols);
                    if (count && symbols[count - 1] == '-')
                        PairHaptics::play(PairHaptics::DASH);
                    else
                        PairHaptics::play(PairHaptics::DOT);
                }
            }
        }
        const uint32_t now = millis();
        // An interrupt lost during a display refresh must not leave the key stuck.
        const bool pinDown = digitalRead(PIN_BUTTON1) == LOW;
        if (pinDown != decoder.isDown())
            changed |= pinDown ? decoder.press(now) : decoder.release(now);
        changed |= decoder.poll(now);
        switch (decoder.getState()) {
        case MorseCode::Decoder::State::DONE:
            finish();
            break;
        case MorseCode::Decoder::State::CANCELLED:
            PairHaptics::play(PairHaptics::CANCELLED);
            leave(u8"Морзе: скасовано");
            break;
        default:
            // E-ink is slow: redraw per finished letter, not per dot.
            if (changed && !decoder.isDown() && !decoder.getSymbols()[0])
                showProgress();
            break;
        }
        return keying ? 40 : disable();
    }
};
Thread *thread = nullptr;
} // namespace

void setup()
{
    // Created at boot: a full thread table then fails visibly at start-up, not on the first use.
    if (!thread)
        thread = new Thread();
}

void start()
{
    if (keying || !thread)
        return;
    edgeTail = edgeHead;
    decoder.reset(millis());
    settling = false;
    keying = true;
    PairHaptics::play(PairHaptics::SENT);
    showProgress();
    thread->wake();
}

bool active()
{
    if (keying)
        return true;
    if (settling && !Throttle::isWithinTimespanMs(endedMs, SETTLE_MS))
        settling = false;
    return settling;
}

bool progress(const char *&text, bool &unknown)
{
    text = decoder.getText();
    unknown = decoder.lastWasUnknown();
    return keying;
}

void edgeFromISR(bool pressed)
{
    if (!keying)
        return;
    const uint8_t next = (edgeHead + 1) % EDGE_CAP;
    if (next == edgeTail)
        return;
    edgeAt[edgeHead] = millis();
    edgeDown[edgeHead] = pressed;
    edgeHead = next;
}
} // namespace MorseKeyer
#endif
