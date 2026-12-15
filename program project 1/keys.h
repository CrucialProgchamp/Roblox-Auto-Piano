// keys.h - sending key presses to Roblox
#ifndef KEYS_H
#define KEYS_H

#include <string>

// Presses all the keys together, holds them briefly, then releases them.
void playKeys(const std::string &keys);

// True when Roblox is the window receiving keyboard input.
bool isRobloxFocused();

#endif