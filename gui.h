// gui.h - the window the user sees
#ifndef GUI_H
#define GUI_H

#include <string>

// Requests that the player in main.cpp has to act on. Everything else
// (open, save, clear, speed...) is handled inside gui.cpp.
enum Command { CMD_NONE, CMD_PLAY_PAUSE, CMD_STOP, CMD_NEW_SONG, CMD_QUIT };

bool createMainWindow();
Command getCommand();         // handles window events, returns one request
std::string getSheetText();
int getStepMs();              // speed box value, kept within safe limits
bool isLoopOn();
void showPlaying(bool playing);
void setStatus(const std::string &message);

#endif