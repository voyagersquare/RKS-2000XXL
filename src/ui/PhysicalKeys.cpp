#include "PhysicalKeys.h"

#if defined(_WIN32)

 #define WIN32_LEAN_AND_MEAN
 #define NOMINMAX
 #include <windows.h>

namespace rks::physkeys
{
bool isDown (int scanCode)
{
    // Windows reports keys by "virtual key", which depends on the keyboard layout (on a
    // Croatian layout the key left of X is VK_Y, on an English one VK_Z). Translate the
    // physical key position (scan code) with the layout of the window being typed into,
    // so a pad always sits on the same physical key, whatever the layout.
    HWND fg = GetForegroundWindow();
    HKL layout = GetKeyboardLayout (fg != nullptr ? GetWindowThreadProcessId (fg, nullptr) : 0);
    UINT vk = MapVirtualKeyExW ((UINT) scanCode, MAPVK_VSC_TO_VK, layout);
    if (vk == 0)
        vk = MapVirtualKeyW ((UINT) scanCode, MAPVK_VSC_TO_VK);
    return vk != 0 && (GetAsyncKeyState ((int) vk) & 0x8000) != 0;
}
} // namespace rks::physkeys

#else

 #include <juce_gui_basics/juce_gui_basics.h>

namespace rks::physkeys
{
// Other systems: assume a US layout (the program is made for Windows).
bool isDown (int scanCode)
{
    char c = 0;
    switch (scanCode)
    {
        case k1: c = '1'; break; case k2: c = '2'; break; case k3: c = '3'; break; case k4: c = '4'; break;
        case kQ: c = 'q'; break; case kW: c = 'w'; break; case kE: c = 'e'; break; case kR: c = 'r'; break;
        case kA: c = 'a'; break; case kS: c = 's'; break; case kD: c = 'd'; break; case kF: c = 'f'; break;
        case kZ: c = 'z'; break; case kX: c = 'x'; break; case kC: c = 'c'; break; case kV: c = 'v'; break;
        case kN: c = 'n'; break;
        case kLeftBracket: c = '['; break; case kRightBracket: c = ']'; break;
        case kSemicolon: c = ';'; break; case kApostrophe: c = '\''; break; case kBackslash: c = '\\'; break;
        default: return false;
    }
    return juce::KeyPress::isKeyCurrentlyDown (c)
        || juce::KeyPress::isKeyCurrentlyDown (juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) c));
}
} // namespace rks::physkeys

#endif
