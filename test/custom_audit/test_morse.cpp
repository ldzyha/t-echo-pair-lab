#include "input/MorseCode.h"
#include "mesh/PairLocation.h"
#include <cassert>
#include <cstdio>
#include <set>
#include <string>

using MorseCode::Decoder;
static uint32_t now = 0;

// Keys one group of dots and dashes with ordinary human timing, then leaves the given pause.
static void key(Decoder &decoder, const char *pattern, uint32_t pauseAfter = MorseCode::LETTER_GAP_MS + 50)
{
    for (const char *symbol = pattern; *symbol; ++symbol) {
        decoder.press(now);
        now += *symbol == '-' ? 450 : 120;
        decoder.release(now);
        if (symbol[1])
            now += 150;
    }
    for (uint32_t waited = 0; waited < pauseAfter; waited += 20) {
        now += 20;
        decoder.poll(now);
    }
}

static std::string typed(std::initializer_list<const char *> letters)
{
    Decoder decoder;
    decoder.reset(now);
    for (const char *letter : letters)
        key(decoder, letter);
    key(decoder, "", MorseCode::MESSAGE_GAP_MS);
    assert(decoder.getState() == Decoder::State::DONE);
    return decoder.getText();
}

int main()
{
    std::set<std::string> patterns;
    for (const auto &entry : MorseCode::ALPHABET) {
        assert(strlen(entry.pattern) <= MorseCode::MAX_SYMBOLS && patterns.insert(entry.pattern).second);
        assert(strcmp(entry.pattern, MorseCode::ERASE_PATTERN));
    }
    assert(std::string(MorseCode::letterFor(".-")) == u8"А" && std::string(MorseCode::letterFor(".---.")) == u8"Ї");
    assert(!MorseCode::letterFor(".-.-.-.-"));

    assert(typed({"-"}) == u8"Т");
    assert(typed({".---.", "-..", "..-"}) == u8"ЇДУ");
    assert(typed({"...", "---", "..."}) == u8"СОС" && typed({"...---..."}) == "SOS");
    assert(typed({".-", "-...", "........", ".--"}) == u8"АВ"); // Eight dots erase the last letter.
    assert(typed({".-", "-.-.-.-"}) == u8"А");                  // An unknown group adds nothing.

    // A longer pause separates words; the trailing space is dropped.
    Decoder words;
    words.reset(now);
    key(words, "-", MorseCode::WORD_GAP_MS + 50);
    assert(std::string(words.getText()) == u8"Т ");
    key(words, "-.");
    key(words, "", MorseCode::MESSAGE_GAP_MS);
    assert(words.getState() == Decoder::State::DONE && std::string(words.getText()) == u8"Т Н");

    // Contact bounce around both edges produces one symbol.
    Decoder bounce;
    bounce.reset(now);
    bounce.press(now);
    bounce.release(now + 4);
    bounce.press(now + 8);
    now += 120;
    bounce.release(now);
    bounce.press(now + 5);
    bounce.release(now + 9);
    assert(std::string(bounce.getSymbols()) == ".");

    // A long hold abandons the message, with or without a release edge.
    Decoder cancel;
    cancel.reset(now);
    key(cancel, ".-");
    cancel.press(now);
    now += MorseCode::CANCEL_HOLD_MS;
    assert(cancel.poll(now) && cancel.getState() == Decoder::State::CANCELLED);
    cancel.reset(now);
    cancel.press(now);
    now += MorseCode::CANCEL_HOLD_MS + 10;
    cancel.release(now);
    assert(cancel.getState() == Decoder::State::CANCELLED);

    // Nothing keyed at all closes the mode; so does a message that erased itself.
    Decoder idle;
    idle.reset(now);
    now += MorseCode::IDLE_EXIT_MS - 1;
    assert(!idle.poll(now) && idle.getState() == Decoder::State::KEYING);
    now += 1;
    assert(idle.poll(now) && idle.getState() == Decoder::State::CANCELLED);
    idle.reset(now);
    key(idle, ".-");
    key(idle, MorseCode::ERASE_PATTERN, MorseCode::MESSAGE_GAP_MS);
    assert(idle.getState() == Decoder::State::CANCELLED);

    // Timing survives the millisecond counter wrapping.
    now = UINT32_MAX - 300;
    assert(typed({".--."}) == u8"П");

    // More symbols than any letter has are discarded as one unknown group.
    Decoder flood;
    flood.reset(now);
    key(flood, "..........");
    assert(!flood.getText()[0] && flood.lastWasUnknown());

    // The text never outgrows its buffer.
    Decoder full;
    full.reset(now);
    for (int i = 0; i < 80; ++i)
        key(full, ".---.");
    assert(strlen(full.getText()) <= MorseCode::MAX_TEXT_BYTES && strlen(full.getText()) % 2 == 0);

    // The home-screen legend has twelve slots and draws each entry's code from the alphabet.
    size_t legendEntries = 0;
    for (const auto &shortcut : MorseCode::SHORTCUTS) {
        assert(strlen(shortcut.text) && strlen(shortcut.text) <= 187);
        assert(MorseCode::shortcutFor(shortcut.typed) == &shortcut);
        if (!shortcut.hint)
            continue;
        ++legendEntries;
        const char *pattern = MorseCode::patternFor(shortcut.typed);
        assert(pattern && std::string(MorseCode::letterFor(pattern)) == shortcut.typed);
        assert(typed({pattern}) == shortcut.typed);
    }
    assert(legendEntries == 12);
    assert(!MorseCode::patternFor(u8"СОС") && !MorseCode::shortcutFor(u8"СОС")->hint);
    assert(MorseCode::shortcutFor(u8"П")->action == MorseCode::Action::TEXT);
    assert(MorseCode::shortcutFor(u8"М")->action == MorseCode::Action::SHARE_LOCATION);
    assert(MorseCode::shortcutFor(u8"Д")->action == MorseCode::Action::ASK_LOCATION);
    assert(MorseCode::shortcutFor("SOS")->action == MorseCode::Action::SOS);
    assert(MorseCode::shortcutFor(u8"СОС")->action == MorseCode::Action::SOS);
    assert(!MorseCode::shortcutFor(u8"ЇДУ") && !MorseCode::shortcutFor(""));

    char text[96];
    PairLocation::formatText(text, sizeof(text), 492024060, 283740620, true, 0);
    assert(std::string(text) == u8"Моє місце 49.20241,28.37406 (зараз)");
    PairLocation::formatText(text, sizeof(text), -123456789, -1800000000, false, 35 * 60);
    assert(std::string(text) == u8"Моє місце -12.34568,-180.00000 (35 хв тому)");
    PairLocation::formatText(text, sizeof(text), 0, 0, false, UINT32_MAX);
    assert(std::string(text) == u8"Моє місце 0.00000,0.00000 (давнє)");
    PairLocation::formatAge(text, sizeof(text), false, 5 * 3600);
    assert(std::string(text) == u8"5 год тому");
    PairLocation::formatAge(text, sizeof(text), false, 3 * 86400);
    assert(std::string(text) == u8"3 дн тому");
    assert(PairLocation::ageSeconds(1000, 400) == 600 && PairLocation::ageSeconds(0, 400) == UINT32_MAX);
    assert(PairLocation::ageSeconds(400, 1000) == UINT32_MAX && PairLocation::ageSeconds(1000, 0) == UINT32_MAX);
    assert(PairLocation::pinId(0x50494e31u) == 1 && PairLocation::pinId(1) != PairLocation::pinId(2));
    puts("Morse: Ukrainian alphabet, timing, words, erase, cancel, bounce, rollover, shortcuts; location text: OK");
}
