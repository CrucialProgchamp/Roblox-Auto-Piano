// gui.cpp - the window the user sees (plain Win32, no extra libraries)
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include "gui.h"

#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <vector>

#ifndef MOD_NOREPEAT
#define MOD_NOREPEAT 0x4000
#endif

// IDs shared by the buttons, Ctrl shortcuts and F-key hotkeys
enum {
    ID_PLAY = 101, ID_STOP, ID_QUIT, ID_SLOWER, ID_FASTER,
    ID_OPEN, ID_SAVE, ID_CLEAR, ID_SELECT_ALL, ID_LOOP, ID_ON_TOP
};

static const int DEFAULT_MS = 150;
static const int MIN_MS = 30;
static const int MAX_MS = 2000;
static const int SPEED_CHANGE_MS = 5;  // per press of F3 or F4

static const char *APP_NAME = "Auto Piano";
static const char *SAMPLE_SONG =
    "t t o o p p o |\r\n"
    "i i u u y y t |\r\n"
    "o o i i u u y |\r\n"
    "o o i i u u y |\r\n"
    "t t o o p p o |\r\n"
    "i i u u y y t";

static HWND mainWindow, sheetBox, speedBox, playButton, statusLabel;
static HWND loopBox, onTopBox;
static HACCEL shortcuts;
static Command pending = CMD_NONE;

// ---------- Sheet and files ----------

static std::string fileName(const std::string &path) {
    return path.substr(path.find_last_of("\\/") + 1);
}

static void showTitle(const std::string &song) {
    std::string title = APP_NAME;
    if (!song.empty()) {
        title += " - " + song;
    }
    SetWindowTextA(mainWindow, title.c_str());
}

// Replaces the whole sheet in a way that Ctrl+Z can undo
static void replaceSheet(const std::string &text) {
    SendMessageA(sheetBox, EM_SETSEL, 0, -1);
    SendMessageA(sheetBox, EM_REPLACESEL, TRUE,
                 reinterpret_cast<LPARAM>(text.c_str()));
    SetFocus(sheetBox);
}

static void loadSong(const char *path) {
    std::ifstream file(path);
    if (!file) {
        setStatus("Could not open that file.");
    } else {
        std::string text, line;
        while (std::getline(file, line)) {
            if (!line.empty() && line[line.size() - 1] == '\r') {
                line.erase(line.size() - 1);
            }
            text += line + "\r\n";  // edit boxes need \r\n
        }
        replaceSheet(text);
        showTitle(fileName(path));
        setStatus("Loaded " + fileName(path));
        pending = CMD_NEW_SONG;
    }
}

// Settings shared by the Open and Save dialogs
static OPENFILENAMEA fileDialog(char *path) {
    OPENFILENAMEA dialog = OPENFILENAMEA();
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = mainWindow;
    dialog.lpstrFilter = "Text files (*.txt)\0*.txt\0All files\0*.*\0";
    dialog.lpstrFile = path;
    dialog.nMaxFile = MAX_PATH;
    dialog.lpstrDefExt = "txt";
    return dialog;
}

static void openSong() {
    char path[MAX_PATH] = "";
    OPENFILENAMEA dialog = fileDialog(path);
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameA(&dialog)) {
        loadSong(path);
    }
}

static void saveSong() {
    char path[MAX_PATH] = "";
    OPENFILENAMEA dialog = fileDialog(path);
    dialog.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;
    if (GetSaveFileNameA(&dialog)) {
        // binary: the text already has \r\n line endings
        std::ofstream file(path, std::ios::binary);
        file << getSheetText();
        file.close();
        if (file) {
            showTitle(fileName(path));
            setStatus("Saved " + fileName(path));
        } else {
            setStatus("Could not save that file.");
        }
    }
}

static void clearSheet() {
    if (GetWindowTextLengthA(sheetBox) > 0) {  // keeps the undo copy
        replaceSheet("");
        showTitle("");
        setStatus("Cleared. Ctrl+Z brings it back.");
        pending = CMD_NEW_SONG;
    }
}

// ---------- Small controls ----------

static void selectAll() {
    HWND box = GetFocus() == speedBox ? speedBox : sheetBox;
    SetFocus(box);
    SendMessageA(box, EM_SETSEL, 0, -1);
}

static int limitSpeed(int ms) {
    if (ms < MIN_MS) {
        ms = MIN_MS;
    } else if (ms > MAX_MS) {
        ms = MAX_MS;
    }
    return ms;
}

static void changeSpeed(int change) {
    std::ostringstream text;
    text << limitSpeed(getStepMs() + change);
    SetWindowTextA(speedBox, text.str().c_str());
}

static bool isChecked(HWND box) {
    return SendMessageA(box, BM_GETCHECK, 0, 0) == BST_CHECKED;
}

static void toggleCheck(HWND box) {
    SendMessageA(box, BM_SETCHECK,
                 isChecked(box) ? BST_UNCHECKED : BST_CHECKED, 0);
}

static void applyOnTop() {
    SetWindowPos(mainWindow,
                 isChecked(onTopBox) ? HWND_TOPMOST : HWND_NOTOPMOST,
                 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
}

// ---------- Events ----------

// A clicked checkbox ticks itself; a shortcut has to tick it for the user
static void handleCommand(int id, bool fromShortcut) {
    switch (id) {
        case ID_PLAY:       pending = CMD_PLAY_PAUSE; break;
        case ID_STOP:       pending = CMD_STOP;       break;
        case ID_QUIT:       pending = CMD_QUIT;       break;
        case ID_SLOWER:     changeSpeed(SPEED_CHANGE_MS);  break;
        case ID_FASTER:     changeSpeed(-SPEED_CHANGE_MS); break;
        case ID_OPEN:       openSong();   break;
        case ID_SAVE:       saveSong();   break;
        case ID_CLEAR:      clearSheet(); break;
        case ID_SELECT_ALL: selectAll();  break;
        case ID_LOOP:
            if (fromShortcut) {
                toggleCheck(loopBox);
            }
            break;
        case ID_ON_TOP:
            if (fromShortcut) {
                toggleCheck(onTopBox);
            }
            applyOnTop();
            break;
    }
}

static LRESULT CALLBACK windowProc(HWND window, UINT message,
                                   WPARAM wParam, LPARAM lParam) {
    LRESULT result = 0;
    switch (message) {
        case WM_COMMAND:  // button clicked or Ctrl shortcut
            handleCommand(LOWORD(wParam), HIWORD(wParam) == 1);
            break;
        case WM_HOTKEY:   // F-keys, even while inside Roblox
            handleCommand(static_cast<int>(wParam), false);
            break;
        case WM_DROPFILES: {  // a file dragged onto the window
            HDROP drop = reinterpret_cast<HDROP>(wParam);
            char path[MAX_PATH] = "";
            if (DragQueryFileA(drop, 0, path, MAX_PATH) > 0) {
                loadSong(path);
            }
            DragFinish(drop);
            break;
        }
        case WM_DESTROY:
            PostQuitMessage(0);
            break;
        default:
            result = DefWindowProcA(window, message, wParam, lParam);
    }
    return result;
}

// ---------- Building the window ----------

static HWND addControl(const char *type, const char *text, DWORD style,
                       int x, int y, int width, int height, int id,
                       HFONT font) {
    HWND control = CreateWindowExA(
        0, type, text, WS_CHILD | WS_VISIBLE | style, x, y, width, height,
        mainWindow, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
        GetModuleHandleA(NULL), NULL);
    SendMessageA(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    return control;
}

static void buildControls() {
    HFONT normal = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    HFONT mono = CreateFontA(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                             FIXED_PITCH, "Consolas");

    addControl("STATIC", "Song sheet (type, paste, open or drop a .txt file):",
               0, 12, 10, 436, 18, 0, normal);
    sheetBox = addControl("EDIT", SAMPLE_SONG,
                          WS_BORDER | WS_VSCROLL | WS_TABSTOP | ES_MULTILINE |
                          ES_AUTOVSCROLL | ES_WANTRETURN,
                          12, 30, 436, 230, 0, mono);
    SendMessageA(sheetBox, EM_SETLIMITTEXT, 0, 0);  // allow long songs

    addControl("STATIC", "Speed (ms per step):", 0,
               12, 273, 130, 18, 0, normal);
    speedBox = addControl("EDIT", "150", WS_BORDER | WS_TABSTOP | ES_NUMBER,
                          145, 270, 60, 22, 0, normal);
    loopBox = addControl("BUTTON", "Loop (Ctrl+L)",
                         BS_AUTOCHECKBOX | WS_TABSTOP,
                         228, 271, 100, 20, ID_LOOP, normal);
    onTopBox = addControl("BUTTON", "On top (Ctrl+T)",
                          BS_AUTOCHECKBOX | WS_TABSTOP,
                          336, 271, 112, 20, ID_ON_TOP, normal);

    addControl("BUTTON", "Open (Ctrl+O)", WS_TABSTOP,
               12, 304, 140, 30, ID_OPEN, normal);
    addControl("BUTTON", "Save (Ctrl+S)", WS_TABSTOP,
               160, 304, 140, 30, ID_SAVE, normal);
    addControl("BUTTON", "Clear (Ctrl+N)", WS_TABSTOP,
               308, 304, 140, 30, ID_CLEAR, normal);
    playButton = addControl("BUTTON", "Play (F6)", WS_TABSTOP,
                            12, 342, 214, 34, ID_PLAY, normal);
    addControl("BUTTON", "Stop (F7)", WS_TABSTOP,
               234, 342, 214, 34, ID_STOP, normal);

    statusLabel = addControl("STATIC", "Ready.", 0,
                             12, 386, 436, 18, 0, normal);
    addControl("STATIC", "In game:  F6 play/pause   F7 stop   "
               "F3 slower   F4 faster   F8 quit", 0,
               12, 410, 436, 18, 0, normal);
    addControl("STATIC", "In this window:  Ctrl+A select all   Ctrl+Z undo", 0,
               12, 428, 436, 18, 0, normal);
}

static void createShortcuts() {
    ACCEL keys[] = {
        {FCONTROL | FVIRTKEY, 'O', ID_OPEN},
        {FCONTROL | FVIRTKEY, 'S', ID_SAVE},
        {FCONTROL | FVIRTKEY, 'N', ID_CLEAR},
        {FCONTROL | FVIRTKEY, 'A', ID_SELECT_ALL},
        {FCONTROL | FVIRTKEY, 'L', ID_LOOP},
        {FCONTROL | FVIRTKEY, 'T', ID_ON_TOP},
    };
    shortcuts = CreateAcceleratorTableA(keys, sizeof(keys) / sizeof(keys[0]));
}

static void registerHotkeys() {
    int failed = 0;
    failed += !RegisterHotKey(mainWindow, ID_PLAY, MOD_NOREPEAT, VK_F6);
    failed += !RegisterHotKey(mainWindow, ID_STOP, MOD_NOREPEAT, VK_F7);
    failed += !RegisterHotKey(mainWindow, ID_QUIT, MOD_NOREPEAT, VK_F8);
    // these two may repeat while held
    failed += !RegisterHotKey(mainWindow, ID_SLOWER, 0, VK_F3);
    failed += !RegisterHotKey(mainWindow, ID_FASTER, 0, VK_F4);
    if (failed > 0) {
        setStatus("Another app is using some F-keys. Use the buttons.");
    }
}

bool createMainWindow() {
    WNDCLASSA windowClass = WNDCLASSA();
    windowClass.lpfnWndProc = windowProc;
    windowClass.hInstance = GetModuleHandleA(NULL);
    // icon number 1 from app.rc, used on the title bar and taskbar
    windowClass.hIcon = LoadIconA(windowClass.hInstance, MAKEINTRESOURCEA(1));
    windowClass.hCursor = LoadCursor(NULL, IDC_ARROW);
    windowClass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    windowClass.lpszClassName = "AutoPianoWindow";
    RegisterClassA(&windowClass);

    // Size the outer window so the inside is exactly 460 x 456
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT area = {0, 0, 460, 456};
    AdjustWindowRect(&area, style, FALSE);

    mainWindow = CreateWindowExA(
        0, windowClass.lpszClassName, APP_NAME, style,
        CW_USEDEFAULT, CW_USEDEFAULT,
        area.right - area.left, area.bottom - area.top,
        NULL, NULL, windowClass.hInstance, NULL);

    if (mainWindow != NULL) {
        buildControls();
        createShortcuts();
        registerHotkeys();
        DragAcceptFiles(mainWindow, TRUE);
        ShowWindow(mainWindow, SW_SHOW);
        SetFocus(sheetBox);
    }
    return mainWindow != NULL;
}

// ---------- Used by main.cpp ----------

Command getCommand() {
    MSG message;
    while (pending == CMD_NONE &&
           PeekMessageA(&message, NULL, 0, 0, PM_REMOVE)) {
        if (message.message == WM_QUIT) {
            pending = CMD_QUIT;
        } else if (!TranslateAcceleratorA(mainWindow, shortcuts, &message)) {
            TranslateMessage(&message);
            DispatchMessageA(&message);
        }
    }
    Command result = pending;
    pending = CMD_NONE;
    return result;
}

std::string getSheetText() {
    std::vector<char> buffer(GetWindowTextLengthA(sheetBox) + 1, '\0');
    GetWindowTextA(sheetBox, &buffer[0], static_cast<int>(buffer.size()));
    return std::string(&buffer[0]);
}

int getStepMs() {
    char text[16] = "";
    GetWindowTextA(speedBox, text, sizeof(text));
    int ms = std::atoi(text);
    return ms == 0 ? DEFAULT_MS : limitSpeed(ms);
}

bool isLoopOn() {
    return isChecked(loopBox);
}

void showPlaying(bool playing) {
    SetWindowTextA(playButton, playing ? "Pause (F6)" : "Play (F6)");
}

void setStatus(const std::string &message) {
    static std::string shown;
    if (message != shown) {  // avoids flicker
        shown = message;
        SetWindowTextA(statusLabel, message.c_str());
    }
}