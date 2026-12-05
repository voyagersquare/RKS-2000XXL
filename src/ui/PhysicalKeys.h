#pragma once

#include <functional>

namespace rks::physkeys
{

// PC keyboard scan codes (set 1): they name the physical position of a key, whatever
// the Windows keyboard layout is. So the pads stay on the same keys on a Croatian
// (QWERTZ: Y and Z swapped, Š Đ Č Ć Ž) and on an English (QWERTY) keyboard.
enum ScanCode : int
{
    k1 = 0x02, k2 = 0x03, k3 = 0x04, k4 = 0x05,
    kQ = 0x10, kW = 0x11, kE = 0x12, kR = 0x13,
    kA = 0x1E, kS = 0x1F, kD = 0x20, kF = 0x21,
    kZ = 0x2C, kX = 0x2D, kC = 0x2E, kV = 0x2F,   // kZ: "Y" on a Croatian keyboard
    kN = 0x31,
    kLeftBracket = 0x1A,   // Š (hr)  [ (us)
    kRightBracket = 0x1B,  // Đ (hr)  ] (us)
    kSemicolon = 0x27,     // Č (hr)  ; (us)
    kApostrophe = 0x28,    // Ć (hr)  ' (us)
    kBackslash = 0x2B      // Ž (hr)  \ (us)
};

// true while the key at that physical position is held down
bool isDown (int scanCode);

// Windows turns SHIFT + numeric keypad into arrow keys (and lets SHIFT go for that key), so
// SHIFT + 5 on the keypad would arrive as a cursor key. This watches the program's key
// messages and reports keypad keys as digits: `onDigit (digit, shift)` returns true when it
// used the key (the message is then dropped). The real arrow keys stay arrow keys.
// Other systems: does nothing.
void watchNumericKeypad (std::function<bool (int digit, bool shift)> onDigit);
void stopWatchingNumericKeypad();

} // namespace rks::physkeys
