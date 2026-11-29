#pragma once

// Morse entry on the T-Echo Plus user button: a double press starts it, the keyed text or its
// shortcut is sent to the paired radio after a pause, and a long hold abandons it.
namespace MorseKeyer
{
void setup();
void start();
// True while keying and briefly afterwards; ordinary button actions are suppressed meanwhile.
bool active();
// For the home screen: true while keying, with the text typed so far and whether the last group was unknown.
bool progress(const char *&text, bool &unknown);
// Called from the button interrupt with the debounced-later raw level.
void edgeFromISR(bool pressed);
} // namespace MorseKeyer
