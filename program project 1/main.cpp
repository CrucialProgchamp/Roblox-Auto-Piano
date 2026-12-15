// main.cpp - the algorithm: turn a sheet into timed steps and play them
//
// Dev-C++ (Project > Project Options > Parameters):
//   C++ compiler:  -std=c++11
//   Linker:        -mwindows -lwinmm
#include <windows.h>
#include <mmsystem.h>

#include <cctype>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

#include "gui.h"
#include "keys.h"

// Further behind schedule than this means we were waiting, not just slow
static const DWORD CATCH_UP_LIMIT_MS = 50;

struct Step {
    std::string keys;  // empty = silence, several = chord
    int units;         // time until the next step
};

struct Player {
    std::vector<Step> song;
    std::size_t position;  // next step to play
    bool playing;
    DWORD nextTime;        // when that step is due
};

// ---------- Sheet parsing ----------

static bool isNote(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) ||
           (c != '\0' && std::strchr("!@#$%^&*(", c) != NULL);
}

static void addStep(std::vector<Step> &song, const std::string &keys,
                    int units) {
    Step step = {keys, units};
    song.push_back(step);
}

// A rest makes the previous step last longer
static void addRest(std::vector<Step> &song, int units) {
    if (song.empty()) {
        addStep(song, "", 0);
    }
    song.back().units += units;
}

// Starts at '[' and leaves i on the matching ']'
static std::string readChord(const std::string &sheet, std::size_t &i) {
    std::string chord;
    for (++i; i < sheet.size() && sheet[i] != ']'; ++i) {
        if (isNote(sheet[i])) {
            chord += sheet[i];
        }
    }
    return chord;
}

// abc = notes, [abc] = chord, space or - = short rest, | = long rest
static std::vector<Step> parseSheet(const std::string &sheet) {
    std::vector<Step> song;
    for (std::size_t i = 0; i < sheet.size(); ++i) {
        char c = sheet[i];
        if (c == '[') {
            std::string chord = readChord(sheet, i);
            if (!chord.empty()) {
                addStep(song, chord, 1);
            }
        } else if (isNote(c)) {
            addStep(song, std::string(1, c), 1);
        } else if (c == ' ' || c == '-') {
            addRest(song, 1);
        } else if (c == '|') {
            addRest(song, 2);
        }
    }
    return song;
}

// ---------- Playback ----------

static void stopPlaying(Player &player, const std::string &status) {
    player.playing = false;
    showPlaying(false);
    setStatus(status);
}

static void togglePlay(Player &player) {
    if (player.playing) {
        stopPlaying(player, "Paused.");
    } else {
        player.song = parseSheet(getSheetText());  // picks up any edits
        if (player.song.empty()) {
            setStatus("No notes found.");
        } else {
            if (player.position >= player.song.size()) {
                player.position = 0;
            }
            player.playing = true;
            player.nextTime = timeGetTime();
            showPlaying(true);
        }
    }
}

// For example: Playing 40 / 120   (0:08 left)
static std::string progressText(const Player &player) {
    int units = 0;
    for (std::size_t i = player.position; i < player.song.size(); ++i) {
        units += player.song[i].units;
    }
    int seconds = units * getStepMs() / 1000;

    std::ostringstream text;
    text << "Playing " << player.position << " / " << player.song.size()
         << "   (" << seconds / 60 << ":" << std::setw(2)
         << std::setfill('0') << seconds % 60 << " left)";
    return text.str();
}

static void playNextStep(Player &player) {
    const Step &step = player.song[player.position];

    // Each step is timed from when the last one was due, so no drift.
    // After a wait, start again from now instead of rushing to catch up.
    DWORD now = timeGetTime();
    if (now - player.nextTime > CATCH_UP_LIMIT_MS) {
        player.nextTime = now;
    }
    player.nextTime += step.units * getStepMs();

    playKeys(step.keys);
    ++player.position;
    setStatus(progressText(player));

    if (player.position >= player.song.size()) {
        player.position = 0;
        if (!isLoopOn()) {
            stopPlaying(player, "Song finished.");
        }
    }
}

// Called over and over
static void updatePlayer(Player &player) {
    if (player.playing) {
        if (!isRobloxFocused()) {
            setStatus("Waiting: click on the Roblox window.");
        } else if (static_cast<int>(timeGetTime() - player.nextTime) >= 0) {
            playNextStep(player);
        }
    }
}

// ---------- Program ----------

int main() {
    bool running = createMainWindow();
    Player player = {std::vector<Step>(), 0, false, 0};

    timeBeginPeriod(1);  // 1 ms timer resolution
    while (running) {
        switch (getCommand()) {
            case CMD_PLAY_PAUSE:
                togglePlay(player);
                break;
            case CMD_STOP:
                player.position = 0;
                stopPlaying(player, "Stopped. Press F6 to start again.");
                break;
            case CMD_NEW_SONG:  // opened, dropped or cleared
                player.position = 0;
                player.playing = false;
                showPlaying(false);
                break;
            case CMD_QUIT:
                running = false;
                break;
            case CMD_NONE:
                break;
        }
        updatePlayer(player);
        Sleep(1);
    }
    timeEndPeriod(1);
    return 0;
}