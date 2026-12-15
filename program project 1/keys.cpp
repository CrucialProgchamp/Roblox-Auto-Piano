// keys.cpp - sending key presses to Roblox
#include "keys.h"

#include <windows.h>

#include <cctype>
#include <cstring>
#include <vector>

static const int HOLD_MS = 20;        // how long a note is held down
static const int SHIFT_DELAY_MS = 2;  // gives the game time to see Shift

static void sendKey(WORD vk, bool down) {
    INPUT input = INPUT();
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = vk;
    input.ki.wScan = static_cast<WORD>(MapVirtualKeyA(vk, 0));  // 0 = to scan code
    input.ki.dwFlags = KEYEVENTF_SCANCODE;
    if (!down) {
        input.ki.dwFlags |= KEYEVENTF_KEYUP;
    }
    SendInput(1, &input, sizeof(INPUT));
}

// The symbols on Shift+1 to Shift+9. A fixed list, so that the result does
// not depend on which keyboard layout Windows is using.
static const char *SHIFTED_DIGITS = "!@#$%^&*(";

// Pushes one key down (with Shift if needed) and remembers it for release.
static void pressKey(char key, std::vector<WORD> &held) {
    if (std::isalnum(static_cast<unsigned char>(key)) ||
        (key != '\0' && std::strchr(SHIFTED_DIGITS, key) != NULL)) {
        bool needsShift = std::isupper(static_cast<unsigned char>(key)) != 0;
        const char *symbol = std::strchr(SHIFTED_DIGITS, key);
        if (symbol != NULL) {
            needsShift = true;
            key = static_cast<char>('1' + (symbol - SHIFTED_DIGITS));
        }
        // for 0-9 and A-Z the virtual key code is the character itself
        WORD vk = static_cast<WORD>(
            std::toupper(static_cast<unsigned char>(key)));

        if (needsShift) {
            sendKey(VK_SHIFT, true);
            Sleep(SHIFT_DELAY_MS);
        }
        sendKey(vk, true);
        if (needsShift) {
            Sleep(SHIFT_DELAY_MS);
            sendKey(VK_SHIFT, false);
        }
        held.push_back(vk);
    }
}

void playKeys(const std::string &keys) {
    if (!keys.empty()) {
        std::vector<WORD> held;
        for (std::size_t i = 0; i < keys.size(); ++i) {
            pressKey(keys[i], held);
        }
        Sleep(HOLD_MS);
        for (std::size_t i = 0; i < held.size(); ++i) {
            sendKey(held[i], false);
        }
    }
}

bool isRobloxFocused() {
    char title[64] = "";
    GetWindowTextA(GetForegroundWindow(), title, sizeof(title));
    return std::strcmp(title, "Roblox") == 0;
}