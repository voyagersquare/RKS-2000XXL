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

namespace
{
std::function<bool (int, bool)> keypadCallback;
HHOOK keypadHook = nullptr;

// the digit of a keypad key that Windows sent as a navigation key (no "extended" flag:
// the separate arrow / Home / End ... keys have it)
int keypadDigit (WPARAM vk, LPARAM lp)
{
    if ((lp & (1 << 24)) != 0)
        return -1;
    switch (vk)
    {
        case VK_INSERT: return 0;
        case VK_END:    return 1;
        case VK_DOWN:   return 2;
        case VK_NEXT:   return 3;
        case VK_LEFT:   return 4;
        case VK_CLEAR:  return 5;
        case VK_RIGHT:  return 6;
        case VK_HOME:   return 7;
        case VK_UP:     return 8;
        case VK_PRIOR:  return 9;
        default:        return -1;
    }
}

LRESULT CALLBACK keypadProc (int code, WPARAM wParam, LPARAM lParam)
{
    if (code == HC_ACTION && wParam == PM_REMOVE && keypadCallback)
    {
        auto* msg = reinterpret_cast<MSG*> (lParam);
        if (msg->message == WM_KEYDOWN || msg->message == WM_KEYUP)
        {
            const int digit = keypadDigit (msg->wParam, msg->lParam);
            if (digit >= 0)
            {
                // with NUM LOCK on, only SHIFT makes the keypad send these keys
                const bool numLock = (GetKeyState (VK_NUMLOCK) & 1) != 0;
                const bool shift = numLock || (GetKeyState (VK_SHIFT) & 0x8000) != 0;
                const bool repeat = (msg->lParam & (1 << 30)) != 0;
                bool used = false;
                if (msg->message == WM_KEYDOWN)
                    used = repeat ? keypadCallback (-1, shift) : keypadCallback (digit, shift);
                else
                    used = keypadCallback (-1, shift);
                if (used)
                    msg->message = WM_NULL;
            }
        }
    }
    return CallNextHookEx (keypadHook, code, wParam, lParam);
}
} // namespace

void watchNumericKeypad (std::function<bool (int, bool)> onDigit)
{
    keypadCallback = std::move (onDigit);
    if (keypadHook == nullptr)
        keypadHook = SetWindowsHookExW (WH_GETMESSAGE, keypadProc, nullptr, GetCurrentThreadId());
}

void stopWatchingNumericKeypad()
{
    if (keypadHook != nullptr)
        UnhookWindowsHookEx (keypadHook);
    keypadHook = nullptr;
    keypadCallback = nullptr;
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

void watchNumericKeypad (std::function<bool (int, bool)>) {}
void stopWatchingNumericKeypad() {}
} // namespace rks::physkeys

#endif
