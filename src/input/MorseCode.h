#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

// Single-button Morse entry: timing classifier, Ukrainian alphabet and prepared-text shortcuts.
// Pure logic with caller-supplied timestamps, so it runs unchanged in host tests.
namespace MorseCode
{
constexpr uint16_t DEBOUNCE_MS = 30;
constexpr uint16_t DASH_MIN_MS = 250;     // Shorter press is a dot.
constexpr uint16_t CANCEL_HOLD_MS = 1500; // Holding this long abandons the message.
constexpr uint16_t LETTER_GAP_MS = 700;
constexpr uint16_t WORD_GAP_MS = 1800;
constexpr uint16_t MESSAGE_GAP_MS = 3500;
constexpr uint32_t IDLE_EXIT_MS = 20000; // Nothing keyed at all.
constexpr size_t MAX_SYMBOLS = 9;        // SOS keyed as one group.
constexpr size_t MAX_TEXT_BYTES = 96;

struct Entry {
    const char *pattern;
    const char *text;
};

constexpr char ERASE_PATTERN[] = "........";
constexpr char SOS_PATTERN[] = "...---...";

constexpr Entry ALPHABET[] = {
    {".-", u8"А"},     {"-...", u8"Б"},   {".--", u8"В"},    {"--.", u8"Г"},   {"-..", u8"Д"},   {".", u8"Е"},
    {"...-", u8"Ж"},   {"--..", u8"З"},   {"-.--", u8"И"},   {".---", u8"Й"},  {"-.-", u8"К"},   {".-..", u8"Л"},
    {"--", u8"М"},     {"-.", u8"Н"},     {"---", u8"О"},    {".--.", u8"П"},  {".-.", u8"Р"},   {"...", u8"С"},
    {"-", u8"Т"},      {"..-", u8"У"},    {"..-.", u8"Ф"},   {"....", u8"Х"},  {"-.-.", u8"Ц"},  {"---.", u8"Ч"},
    {"----", u8"Ш"},   {"--.-", u8"Щ"},   {"-..-", u8"Ь"},   {"..--", u8"Ю"},  {".-.-", u8"Я"},  {"..-..", u8"Є"},
    {"..", u8"І"},     {".---.", u8"Ї"},  {".----", "1"},    {"..---", "2"},   {"...--", "3"},   {"....-", "4"},
    {".....", "5"},    {"-....", "6"},    {"--...", "7"},    {"---..", "8"},   {"----.", "9"},   {"-----", "0"},
    {"..--..", "?"},   {"--..--", "!"},   {".-.-.-", ","},   {"......", "."},  {SOS_PATTERN, "SOS"},
};

enum class Action : uint8_t { TEXT, SHARE_LOCATION, ASK_LOCATION, SOS };

struct Shortcut {
    const char *typed; // The whole keyed message must equal this.
    const char *text;
    Action action;
    const char *hint; // On-screen legend label; nullptr keeps the entry off the legend.
};

constexpr char ASK_LOCATION_TEXT[] = u8"Де ти?";
constexpr char SOS_TEXT[] = u8"SOS! Потрібна допомога";

constexpr Shortcut SHORTCUTS[] = {
    {u8"Т", u8"Так", Action::TEXT, u8"Так"},
    {u8"Н", u8"Ні", Action::TEXT, u8"Ні"},
    {u8"О", u8"Ок", Action::TEXT, u8"Ок"},
    {u8"П", u8"На місці", Action::TEXT, u8"На місці"},
    {u8"Ї", u8"Їду", Action::TEXT, u8"Їду"},
    {u8"Ч", u8"Чекаю", Action::TEXT, u8"Чекаю"},
    {u8"З", u8"Затримуюсь", Action::TEXT, u8"Затримуюсь"},
    {u8"А", u8"Подзвони мені", Action::TEXT, u8"Подзвони"},
    {u8"Х", u8"❤️", Action::TEXT, u8"Серце"},
    {u8"М", u8"Моє місце", Action::SHARE_LOCATION, u8"Моє місце"},
    {u8"Д", ASK_LOCATION_TEXT, Action::ASK_LOCATION, ASK_LOCATION_TEXT},
    {"SOS", SOS_TEXT, Action::SOS, ""},
    {u8"СОС", SOS_TEXT, Action::SOS, nullptr},
};

inline const char *letterFor(const char *pattern)
{
    for (const auto &entry : ALPHABET)
        if (!strcmp(entry.pattern, pattern))
            return entry.text;
    return nullptr;
}

inline const char *patternFor(const char *text)
{
    for (const auto &entry : ALPHABET)
        if (!strcmp(entry.text, text))
            return entry.pattern;
    return nullptr;
}

inline const Shortcut *shortcutFor(const char *typed)
{
    for (const auto &shortcut : SHORTCUTS)
        if (!strcmp(shortcut.typed, typed))
            return &shortcut;
    return nullptr;
}

class Decoder
{
  public:
    enum class State : uint8_t { KEYING, DONE, CANCELLED };

    void reset(uint32_t now)
    {
        symbols[0] = text[0] = '\0';
        symbolCount = textSize = 0;
        down = unknown = overflow = false;
        haveEdge = haveRelease = false;
        state = State::KEYING;
        lastEdge = started = now;
    }

    // Each call returns true when the visible state changed.
    bool press(uint32_t now)
    {
        if (state != State::KEYING || down || (haveEdge && now - lastEdge < DEBOUNCE_MS))
            return false;
        const bool changed = closeGap(now);
        down = haveEdge = true;
        lastEdge = now;
        return changed;
    }

    bool release(uint32_t now)
    {
        if (state != State::KEYING || !down || now - lastEdge < DEBOUNCE_MS)
            return false;
        const uint32_t held = now - lastEdge;
        down = false;
        haveRelease = true;
        lastEdge = now;
        if (held >= CANCEL_HOLD_MS) {
            state = State::CANCELLED;
            return true;
        }
        unknown = false;
        if (symbolCount < MAX_SYMBOLS) {
            symbols[symbolCount++] = held >= DASH_MIN_MS ? '-' : '.';
            symbols[symbolCount] = '\0';
        } else {
            overflow = true;
        }
        return true;
    }

    bool poll(uint32_t now)
    {
        if (state != State::KEYING)
            return false;
        if (down) {
            if (now - lastEdge < CANCEL_HOLD_MS)
                return false;
            state = State::CANCELLED;
            return true;
        }
        if (!haveRelease) {
            if (now - started < IDLE_EXIT_MS)
                return false;
            state = State::CANCELLED;
            return true;
        }
        bool changed = closeGap(now);
        if (now - lastEdge >= MESSAGE_GAP_MS) {
            while (textSize && text[textSize - 1] == ' ')
                text[--textSize] = '\0';
            state = textSize ? State::DONE : State::CANCELLED;
            changed = true;
        }
        return changed;
    }

    State getState() const { return state; }
    const char *getText() const { return text; }
    const char *getSymbols() const { return symbols; }
    bool lastWasUnknown() const { return unknown; }
    bool isDown() const { return down; }

  private:
    bool closeGap(uint32_t now)
    {
        if (!haveRelease)
            return false;
        const uint32_t gap = now - lastEdge;
        bool changed = false;
        if (symbolCount && gap >= LETTER_GAP_MS) {
            commitLetter();
            changed = true;
        }
        if (!symbolCount && gap >= WORD_GAP_MS && textSize && text[textSize - 1] != ' ' && textSize + 1 < sizeof(text)) {
            text[textSize++] = ' ';
            text[textSize] = '\0';
            changed = true;
        }
        return changed;
    }

    void commitLetter()
    {
        const bool erase = !overflow && !strcmp(symbols, ERASE_PATTERN);
        const char *letter = overflow || erase ? nullptr : letterFor(symbols);
        symbols[0] = '\0';
        symbolCount = 0;
        overflow = false;
        if (erase) {
            while (textSize && text[textSize - 1] == ' ')
                --textSize;
            while (textSize && (static_cast<uint8_t>(text[textSize - 1]) & 0xc0) == 0x80)
                --textSize;
            if (textSize)
                --textSize;
            text[textSize] = '\0';
            return;
        }
        if (!letter) {
            unknown = true;
            return;
        }
        const size_t size = strlen(letter);
        if (textSize + size >= sizeof(text))
            return;
        memcpy(text + textSize, letter, size + 1);
        textSize += size;
    }

    char symbols[MAX_SYMBOLS + 1] = "";
    char text[MAX_TEXT_BYTES + 1] = "";
    size_t symbolCount = 0, textSize = 0;
    uint32_t lastEdge = 0, started = 0;
    bool down = false, haveEdge = false, haveRelease = false, unknown = false, overflow = false;
    State state = State::CANCELLED;
};
} // namespace MorseCode
