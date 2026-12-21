#include "cipherngp/cipherngp.h"
#include "sdl2_minimal.h"
#include "DataPaths.hpp"
#include "HostFeatures.hpp"
#include "ui/DesktopStyle.hpp"
#include "NativeChooser.hpp"

#ifndef SDL_WINDOWPOS_CENTERED
#define SDL_WINDOWPOS_CENTERED SDL_WINDOWPOS_CENTERED_MASK
#endif
#ifndef AUDIO_S16SYS
#define AUDIO_S16SYS SDL_AUDIO_S16SYS
#endif
#ifndef SDL_BUTTON_LEFT
#define SDL_BUTTON_LEFT 1
#endif
#ifndef SDL_SCANCODE_MASK
#define SDL_SCANCODE_MASK (1 << 30)
#endif
enum {
    SDLK_RETURN = '\r', SDLK_ESCAPE = 27, SDLK_BACKSPACE = '\b',
    SDLK_a = 'a', SDLK_d = 'd', SDLK_j = 'j', SDLK_k = 'k', SDLK_o = 'o',
    SDLK_p = 'p', SDLK_r = 'r', SDLK_s = 's', SDLK_t = 't', SDLK_w = 'w',
    SDLK_x = 'x', SDLK_z = 'z',
    SDLK_F5 = (62 | SDL_SCANCODE_MASK),
    SDLK_F6 = (63 | SDL_SCANCODE_MASK),
    SDLK_F8 = (65 | SDL_SCANCODE_MASK),
    SDLK_F9 = (66 | SDL_SCANCODE_MASK),
    SDLK_F11 = (68 | SDL_SCANCODE_MASK),
    SDLK_RIGHT = (79 | SDL_SCANCODE_MASK),
    SDLK_LEFT  = (80 | SDL_SCANCODE_MASK),
    SDLK_DOWN  = (81 | SDL_SCANCODE_MASK),
    SDLK_UP    = (82 | SDL_SCANCODE_MASK)
};

struct Sdl2Api {
    void* lib = nullptr;
    int (*Init)(uint32_t) = nullptr;
    void (*Quit)(void) = nullptr;
    const char* (*GetError)(void) = nullptr;
    SDL_Window* (*CreateWindow)(const char*, int, int, int, int, uint32_t) = nullptr;
    void (*DestroyWindow)(SDL_Window*) = nullptr;
    void (*SetWindowTitle)(SDL_Window*, const char*) = nullptr;
    int (*SetWindowFullscreen)(SDL_Window*, uint32_t) = nullptr;
    void (*GetWindowSize)(SDL_Window*, int*, int*) = nullptr;
    SDL_Renderer* (*CreateRenderer)(SDL_Window*, int, uint32_t) = nullptr;
    void (*DestroyRenderer)(SDL_Renderer*) = nullptr;
    int (*GetRendererOutputSize)(SDL_Renderer*, int*, int*) = nullptr;
    int (*SetRenderDrawColor)(SDL_Renderer*, uint8_t, uint8_t, uint8_t, uint8_t) = nullptr;
    int (*RenderClear)(SDL_Renderer*) = nullptr;
    int (*RenderFillRect)(SDL_Renderer*, const SDL_Rect*) = nullptr;
    int (*RenderDrawRect)(SDL_Renderer*, const SDL_Rect*) = nullptr;
    int (*RenderDrawLine)(SDL_Renderer*, int, int, int, int) = nullptr;
    int (*RenderCopy)(SDL_Renderer*, SDL_Texture*, const SDL_Rect*, const SDL_Rect*) = nullptr;
    void (*RenderPresent)(SDL_Renderer*) = nullptr;
    SDL_Texture* (*CreateTexture)(SDL_Renderer*, uint32_t, int, int, int) = nullptr;
    void (*DestroyTexture)(SDL_Texture*) = nullptr;
    int (*UpdateTexture)(SDL_Texture*, const SDL_Rect*, const void*, int) = nullptr;
    int (*SetHint)(const char*, const char*) = nullptr;
    int (*PollEvent)(SDL_Event*) = nullptr;
    uint32_t (*GetTicks)(void) = nullptr;
    void (*Delay)(uint32_t) = nullptr;
    SDL_AudioDeviceID (*OpenAudioDevice)(const char*, int, const SDL_AudioSpec*, SDL_AudioSpec*, int) = nullptr;
    void (*CloseAudioDevice)(SDL_AudioDeviceID) = nullptr;
    void (*PauseAudioDevice)(SDL_AudioDeviceID, int) = nullptr;
    int (*QueueAudio)(SDL_AudioDeviceID, const void*, uint32_t) = nullptr;
    uint32_t (*GetQueuedAudioSize)(SDL_AudioDeviceID) = nullptr;
    void (*ClearQueuedAudio)(SDL_AudioDeviceID) = nullptr;
    int (*SetTextureBlendMode)(SDL_Texture*, int) = nullptr;
    int (*SetRenderDrawBlendMode)(SDL_Renderer*, int) = nullptr;
    const char* (*GetKeyName)(SDL_Keycode) = nullptr;
    void (*StartTextInput)(void) = nullptr;
    void (*StopTextInput)(void) = nullptr;
    void (*free)(void*) = nullptr;
    void (*SetWindowSize)(SDL_Window*, int, int) = nullptr;
    uint64_t (*GetPerformanceCounter)(void) = nullptr;
    uint64_t (*GetPerformanceFrequency)(void) = nullptr;
};


#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr int kNgpW = CIPHERNGP_WIDTH;
constexpr int kNgpH = CIPHERNGP_HEIGHT;
constexpr int kMenuBarH = 28;
constexpr int kStatusBarH = 24;

// Minimal 5x7 fallback bitmap font when Cairo is unavailable
namespace fallback_font {
inline uint8_t glyph_row(char c, int r) {
    c = char(std::toupper(static_cast<unsigned char>(c)));
    if (c == ' ') return 0;
    // Compact hash-free ASCII subset for crisp fallback rendering
    switch (c) {
        case 'A': { static const uint8_t g[7]={14,17,17,31,17,17,17}; return g[r]; }
        case 'B': { static const uint8_t g[7]={30,17,17,30,17,17,30}; return g[r]; }
        case 'C': { static const uint8_t g[7]={14,17,16,16,16,17,14}; return g[r]; }
        case 'D': { static const uint8_t g[7]={28,18,17,17,17,18,28}; return g[r]; }
        case 'E': { static const uint8_t g[7]={31,16,16,30,16,16,31}; return g[r]; }
        case 'F': { static const uint8_t g[7]={31,16,16,30,16,16,16}; return g[r]; }
        case 'G': { static const uint8_t g[7]={14,17,16,23,17,17,14}; return g[r]; }
        case 'H': { static const uint8_t g[7]={17,17,17,31,17,17,17}; return g[r]; }
        case 'I': { static const uint8_t g[7]={14,4,4,4,4,4,14}; return g[r]; }
        case 'J': { static const uint8_t g[7]={7,2,2,2,18,18,12}; return g[r]; }
        case 'K': { static const uint8_t g[7]={17,18,20,24,20,18,17}; return g[r]; }
        case 'L': { static const uint8_t g[7]={16,16,16,16,16,16,31}; return g[r]; }
        case 'M': { static const uint8_t g[7]={17,27,21,21,17,17,17}; return g[r]; }
        case 'N': { static const uint8_t g[7]={17,25,21,19,17,17,17}; return g[r]; }
        case 'O': { static const uint8_t g[7]={14,17,17,17,17,17,14}; return g[r]; }
        case 'P': { static const uint8_t g[7]={30,17,17,30,16,16,16}; return g[r]; }
        case 'Q': { static const uint8_t g[7]={14,17,17,17,21,18,13}; return g[r]; }
        case 'R': { static const uint8_t g[7]={30,17,17,30,20,18,17}; return g[r]; }
        case 'S': { static const uint8_t g[7]={15,16,16,14,1,1,30}; return g[r]; }
        case 'T': { static const uint8_t g[7]={31,4,4,4,4,4,4}; return g[r]; }
        case 'U': { static const uint8_t g[7]={17,17,17,17,17,17,14}; return g[r]; }
        case 'V': { static const uint8_t g[7]={17,17,17,17,17,10,4}; return g[r]; }
        case 'W': { static const uint8_t g[7]={17,17,17,21,21,27,17}; return g[r]; }
        case 'X': { static const uint8_t g[7]={17,17,10,4,10,17,17}; return g[r]; }
        case 'Y': { static const uint8_t g[7]={17,17,10,4,4,4,4}; return g[r]; }
        case 'Z': { static const uint8_t g[7]={31,1,2,4,8,16,31}; return g[r]; }
        case '0': { static const uint8_t g[7]={14,17,19,21,25,17,14}; return g[r]; }
        case '1': { static const uint8_t g[7]={4,12,4,4,4,4,14}; return g[r]; }
        case '2': { static const uint8_t g[7]={14,17,1,6,8,16,31}; return g[r]; }
        case '3': { static const uint8_t g[7]={30,1,1,14,1,1,30}; return g[r]; }
        case '4': { static const uint8_t g[7]={2,6,10,18,31,2,2}; return g[r]; }
        case '5': { static const uint8_t g[7]={31,16,30,1,1,17,14}; return g[r]; }
        case '6': { static const uint8_t g[7]={14,16,16,30,17,17,14}; return g[r]; }
        case '7': { static const uint8_t g[7]={31,1,2,4,8,8,8}; return g[r]; }
        case '8': { static const uint8_t g[7]={14,17,17,14,17,17,14}; return g[r]; }
        case '9': { static const uint8_t g[7]={14,17,17,15,1,1,14}; return g[r]; }
        case ':': { static const uint8_t g[7]={0,4,4,0,4,4,0}; return g[r]; }
        case '.': { static const uint8_t g[7]={0,0,0,0,0,0,4}; return g[r]; }
        case '-': { static const uint8_t g[7]={0,0,0,14,0,0,0}; return g[r]; }
        case '/': { static const uint8_t g[7]={1,1,2,4,8,16,16}; return g[r]; }
        case '(': { static const uint8_t g[7]={2,4,8,8,8,4,2}; return g[r]; }
        case ')': { static const uint8_t g[7]={8,4,2,2,2,4,8}; return g[r]; }
        case '+': { static const uint8_t g[7]={0,4,4,31,4,4,0}; return g[r]; }
        case '_': { static const uint8_t g[7]={0,0,0,0,0,0,31}; return g[r]; }
        case '%': { static const uint8_t g[7]={24,25,2,4,8,19,3}; return g[r]; }
        case '>': { static const uint8_t g[7]={16,8,4,2,4,8,16}; return g[r]; }
        default: return 0;
    }
}
void drawText(Sdl2Api& s, SDL_Renderer* ren, int x, int y, const std::string& t, int scale, uint8_t r, uint8_t g, uint8_t b) {
    s.SetRenderDrawColor(ren, r, g, b, 255);
    int cx = x;
    const int p = std::max(1, scale);
    for (char ch : t) {
        for (int row = 0; row < 7; ++row) {
            uint8_t bits = glyph_row(ch, row);
            for (int col = 0; col < 5; ++col) {
                if (bits & (1u << (4 - col))) {
                    SDL_Rect rc{cx + col * p, y + row * p, p, p};
                    s.RenderFillRect(ren, &rc);
                }
            }
        }
        cx += 6 * p;
    }
}
} // namespace fallback_font

// Minimal runtime SDL2 function table loader (exact pattern of CipherSMS)
bool loadSdl(Sdl2Api& s) {
    s.lib = dlopen("libSDL2-2.0.so.0", RTLD_LAZY | RTLD_LOCAL);
    if (!s.lib) return false;
#define REQ(fn) s.fn = reinterpret_cast<decltype(s.fn)>(dlsym(s.lib, "SDL_" #fn)); if (!s.fn) return false
#define OPT(fn) s.fn = reinterpret_cast<decltype(s.fn)>(dlsym(s.lib, "SDL_" #fn))
    REQ(Init); REQ(Quit); REQ(GetError); REQ(CreateWindow); REQ(DestroyWindow);
    REQ(SetWindowTitle); REQ(SetWindowFullscreen); REQ(GetWindowSize);
    REQ(CreateRenderer); REQ(DestroyRenderer); REQ(GetRendererOutputSize);
    REQ(SetRenderDrawColor); REQ(RenderClear); REQ(RenderFillRect);
    REQ(RenderDrawRect); REQ(RenderDrawLine); REQ(RenderCopy); REQ(RenderPresent);
    REQ(CreateTexture); REQ(DestroyTexture); REQ(UpdateTexture);
    REQ(SetHint); REQ(PollEvent); REQ(GetTicks); REQ(Delay);
    REQ(OpenAudioDevice); REQ(CloseAudioDevice); REQ(PauseAudioDevice);
    REQ(QueueAudio); REQ(GetQueuedAudioSize); REQ(ClearQueuedAudio);
    OPT(SetTextureBlendMode); OPT(SetRenderDrawBlendMode);
    OPT(GetKeyName); OPT(StartTextInput); OPT(StopTextInput);
    OPT(free); OPT(SetWindowSize); OPT(GetPerformanceCounter); OPT(GetPerformanceFrequency);
#undef REQ
#undef OPT
    return true;
}

inline bool pointInRect(int x, int y, const SDL_Rect& r) {
    return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}

enum Cmd {
    CmdNone = 0,
    CmdOpen = 1, CmdBios, CmdExportSram, CmdImportSram, CmdQuit,
    CmdPause, CmdReset, CmdSave, CmdLoad,
    CmdSlot1, CmdSlot2, CmdSlot3, CmdSlot4, CmdSlot5,
    CmdSpeed100, CmdSpeed50, CmdSpeed25,
    CmdWindow, CmdFull, CmdStretch, CmdStatusToggle, CmdShot,
    CmdPrefs, CmdInput, CmdMute,
    CmdAudioT1, CmdAudioT2, CmdAudioT3, CmdAudioNoise, CmdAudioDac,
    CmdModeAuto, CmdModeMono, CmdModeColor,
    CmdAppearanceSystem, CmdAppearanceLight, CmdAppearanceDark,
    CmdTasStart, CmdTasStop, CmdTasPlay, CmdTasStopPlay, CmdTasReset,
    CmdCheats, CmdEnableCheats,
    CmdShortcuts, CmdAbout, CmdBack,
    GroupSlot = 400, GroupSpeed, GroupAudio, GroupMode, GroupTas, GroupCheats,
    CmdPrefTabBase = 500,
    CmdCheatAdd = 600, CmdCheatClear = 601, CmdCheatToggleBase = 700,
    CmdBrowserSelectBase = 1000
};

enum class Screen {
    Play,
    Prefs,
    Shortcuts,
    About,
    Cheats,
    Browser
};

struct HitRect { SDL_Rect r; int id; };
struct MenuDef { std::string title; std::vector<std::pair<int, std::string>> items; };
struct BrowserEntry { std::string name; fs::path path; bool isDir = false; };

struct App {
    Sdl2Api s;
    SDL_Window* win = nullptr;
    SDL_Renderer* ren = nullptr;
    SDL_Texture* tex = nullptr;
    SDL_AudioDeviceID audioDev = 0;
    cipherngp_handle* core = nullptr;

    fs::path root;
    fs::path romPath;
    std::string romId = "NGP";
    std::string romTitle;

    int w = 960, h = 760;
    int mx = -1, my = -1;
    int openMenu = -1;
    int openSub = 0;
    SDL_Rect lastSubAnchor{0, 0, 0, 0};
    ngpui::NativeChooser nativeChooser;
    int activeField = -1;
    int prefTab = 0;
    int prefScroll = 0;
    int displayMode = 0; // 0=Window, 1=Full, 2=Stretch
    int speedMode = 0;   // 0=100%, 1=50%, 2=25%
    int saveSlot = 1;
    bool paused = false;
    bool running = true;
    bool enableCheats = false;
    bool tasResetBeforeRec = true;
    bool tasRecording = false;
    bool tasPlaying = false;
    size_t tasCursor = 0;
    ngpui::Movie movie;
    ngpui::History rewindHist;
    std::vector<ngpui::Cheat> cheats;
    std::string cheatInput;

    Screen screen = Screen::Play;
    std::vector<MenuDef> menus;
    std::vector<HitRect> hits;

    fs::path browserDir = fs::current_path();
    std::vector<BrowserEntry> browserEntries;
    int browserScroll = 0;

    std::string toast;
    uint32_t toastUntil = 0;
    double fps = 0.0;
    int fpsFrames = 0;
    uint64_t fpsTimer = 0;
    int speedTick = 0;

    std::vector<int16_t> audioScratch;

    void notify(const std::string& msg, uint32_t ms = 2200) {
        toast = msg;
        toastUntil = s.GetTicks() + ms;
    }

    int textWidth(const std::string& t, int scale = 2) {
        return modern::textCache.width(t, scale);
    }

    void fill(SDL_Rect r, modern::Color c) {
        s.SetRenderDrawColor(ren, c.r, c.g, c.b, 255);
        s.RenderFillRect(ren, &r);
    }

    void outline(SDL_Rect r, modern::Color c) {
        s.SetRenderDrawColor(ren, c.r, c.g, c.b, 255);
        s.RenderDrawRect(ren, &r);
    }

    void text(int x, int y, std::string t, int scale, modern::Color c, int maxW = 0) {
        if (maxW > 0 && textWidth(t, scale) > maxW) {
            while (!t.empty() && textWidth(t + "...", scale) > maxW) t.pop_back();
            t += "...";
        }
        if (!modern::textCache.draw(s, ren, x, y, t, scale, c)) {
            fallback_font::drawText(s, ren, x, y, t, scale, c.r, c.g, c.b);
        }
    }

    void mark(SDL_Rect r, bool on, bool radio = false) {
        auto& t = modern::theme();
        int cx = r.x + r.w - 18, cy = r.y + r.h / 2;
        if (radio) {
            for (int y = -7; y <= 7; ++y) {
                int x = int(std::sqrt(49 - y * y));
                s.SetRenderDrawColor(ren, t.secondary.r, t.secondary.g, t.secondary.b, 255);
                s.RenderDrawLine(ren, cx - x, cy + y, cx - x, cy + y);
                s.RenderDrawLine(ren, cx + x, cy + y, cx + x, cy + y);
                if (on && std::abs(y) <= 3) {
                    x = int(std::sqrt(9 - y * y));
                    s.SetRenderDrawColor(ren, t.accent.r, t.accent.g, t.accent.b, 255);
                    s.RenderDrawLine(ren, cx - x, cy + y, cx + x, cy + y);
                }
            }
        } else {
            SDL_Rect q{cx - 7, cy - 7, 15, 15};
            fill(q, on ? t.accent : t.field);
            outline(q, on ? t.accent : t.border);
            if (on) {
                s.SetRenderDrawColor(ren, 255, 255, 255, 255);
                s.RenderDrawLine(ren, cx - 4, cy, cx - 1, cy + 3);
                s.RenderDrawLine(ren, cx - 1, cy + 3, cx + 5, cy - 4);
            }
        }
    }

    void button(SDL_Rect r, std::string label, int id) {
        auto& th = modern::theme();
        fill(r, pointInRect(mx, my, r) ? th.hover : th.field);
        outline(r, pointInRect(mx, my, r) ? th.accent : th.border);
        int sc = textWidth(label, 2) <= r.w - 12 ? 2 : 1;
        text(r.x + std::max(6, (r.w - textWidth(label, sc)) / 2),
             r.y + (r.h - modern::fontSize(sc)) / 2, label, sc, th.text, r.w - 12);
        hits.push_back({r, id});
    }

    void heading(const std::string& t, const std::string& sub) {
        fill({0, kMenuBarH, w, h - kMenuBarH - (modern::statusBar ? kStatusBarH : 0)}, modern::theme().surface);
        text(24, kMenuBarH + 18, t, 3, modern::theme().accent);
        text(24, kMenuBarH + 48, sub, 2, modern::theme().secondary, w - 48);
    }

    void bottom(const std::vector<std::pair<int, std::string>>& b) {
        int sb = modern::statusBar ? kStatusBarH : 0;
        int bw = (w - 40 - int(b.size() - 1) * 10) / int(b.size());
        for (size_t i = 0; i < b.size(); ++i)
            button({20 + int(i) * (bw + 10), h - sb - 50, bw, 34}, b[i].second, b[i].first);
    }

    static bool isGroup(int id) {
        return id >= GroupSlot && id <= GroupCheats;
    }

    std::vector<std::pair<int, std::string>> subItems(int id) const {
        switch (id) {
            case GroupSlot: return {
                {CmdSlot1, "Slot 1"},
                {CmdSlot2, "Slot 2"},
                {CmdSlot3, "Slot 3"},
                {CmdSlot4, "Slot 4"},
                {CmdSlot5, "Slot 5"}
            };
            case GroupSpeed: return {
                {CmdSpeed100, "100%"},
                {CmdSpeed50, "50%"},
                {CmdSpeed25, "25%"}
            };
            case GroupAudio: return {
                {CmdAudioT1, "PSG tone 1"},
                {CmdAudioT2, "PSG tone 2"},
                {CmdAudioT3, "PSG tone 3"},
                {CmdAudioNoise, "PSG noise"},
                {CmdAudioDac, "Stereo DACs"}
            };
            case GroupMode: return {
                {CmdModeAuto, "Auto detect"},
                {CmdModeMono, "NGP Monochrome"},
                {CmdModeColor, "NGPC Color"}
            };
            case GroupTas: return {
                {CmdTasStart, "Record inputs"},
                {CmdTasStop, "Stop recording inputs"},
                {CmdTasPlay, "Replay recorded inputs"},
                {CmdTasStopPlay, "Stop playback"},
                {CmdTasReset, "Reset before recording"}
            };
            case GroupCheats: return {
                {CmdCheats, "Configure cheat codes..."},
                {CmdEnableCheats, "Enable cheats"}
            };
            default: return {};
        }
    }

    void buildMenus() {
        menus = {
            {"File", {
                {CmdOpen, "Open ROM..."},
                {CmdBios, "Import NGP BIOS..."},
                {CmdExportSram, "Export Flash SRAM..."},
                {CmdImportSram, "Import Flash SRAM..."},
                {CmdQuit, "Quit"}
            }},
            {"Emulation", {
                {CmdPause, "Pause / resume"},
                {CmdReset, "Reset"},
                {CmdSave, "Save state"},
                {CmdLoad, "Load state"},
                {GroupSlot, "Save state slot"},
                {GroupSpeed, "Speed"}
            }},
            {"View", {
                {CmdWindow, "Windowed"},
                {CmdFull, "Fullscreen"},
                {CmdStretch, "Fullscreen (stretched)"},
                {CmdStatusToggle, "Show status bar"},
                {CmdShot, "Screenshot"}
            }},
            {"Settings", {
                {CmdPrefs, "Preferences..."},
                {CmdInput, "Controller configuration..."},
                {GroupMode, "Console mode"},
                {CmdMute, "Mute"},
                {GroupAudio, "PSG / DAC channels"}
            }},
            {"Tools", {
                {GroupTas, "TAS recording / playback"},
                {GroupCheats, "Cheats"}
            }},
            {"Help", {
                {CmdShortcuts, "Keyboard shortcuts"},
                {CmdAbout, "About CipherNGP"}
            }}
        };
    }

    bool isRadio(int id) const {
        return (id >= CmdAppearanceSystem && id <= CmdAppearanceDark) ||
               (id >= CmdWindow && id <= CmdStretch) ||
               (id >= CmdSpeed100 && id <= CmdSpeed25) ||
               (id >= CmdSlot1 && id <= CmdSlot5) ||
               (id >= CmdModeAuto && id <= CmdModeColor);
    }

    bool isChecked(int id) const {
        unsigned mask = cipherngp_get_audio_mask(core);
        switch (id) {
            case CmdAppearanceSystem: return modern::appearance == 0;
            case CmdAppearanceLight:  return modern::appearance == 1;
            case CmdAppearanceDark:   return modern::appearance == 2;
            case CmdStatusToggle:     return modern::statusBar;
            case CmdWindow:           return displayMode == 0;
            case CmdFull:             return displayMode == 1;
            case CmdStretch:          return displayMode == 2;
            case CmdSpeed100:         return speedMode == 0;
            case CmdSpeed50:          return speedMode == 1;
            case CmdSpeed25:          return speedMode == 2;
            case CmdSlot1:            return saveSlot == 1;
            case CmdSlot2:            return saveSlot == 2;
            case CmdSlot3:            return saveSlot == 3;
            case CmdSlot4:            return saveSlot == 4;
            case CmdSlot5:            return saveSlot == 5;
            case CmdMute:             return cipherngp_is_audio_muted(core) != 0;
            case CmdPause:            return paused;
            case CmdAudioT1:          return (mask & 1u) != 0;
            case CmdAudioT2:          return (mask & 2u) != 0;
            case CmdAudioT3:          return (mask & 4u) != 0;
            case CmdAudioNoise:       return (mask & 8u) != 0;
            case CmdAudioDac:         return (mask & 16u) != 0;
            case CmdModeAuto:         return cipherngp_get_console_mode(core) == CIPHERNGP_MODE_AUTO;
            case CmdModeMono:         return cipherngp_get_console_mode(core) == CIPHERNGP_MODE_MONO;
            case CmdModeColor:        return cipherngp_get_console_mode(core) == CIPHERNGP_MODE_COLOR;
            case CmdEnableCheats:     return enableCheats;
            case CmdTasReset:         return tasResetBeforeRec;
            default: return false;
        }
    }

    bool isCheckable(int id) const {
        return isRadio(id) || id == CmdStatusToggle || id == CmdMute || id == CmdPause ||
               (id >= CmdAudioT1 && id <= CmdAudioDac) || id == CmdEnableCheats || id == CmdTasReset;
    }

    void saveConfig() {
        std::ostringstream o;
        o << "appearance=" << modern::appearance << "\n"
          << "statusBar=" << (modern::statusBar ? 1 : 0) << "\n"
          << "displayMode=" << displayMode << "\n"
          << "speedMode=" << speedMode << "\n"
          << "saveSlot=" << saveSlot << "\n"
          << "mute=" << cipherngp_is_audio_muted(core) << "\n"
          << "audioMask=" << cipherngp_get_audio_mask(core) << "\n"
          << "consoleMode=" << cipherngp_get_console_mode(core) << "\n";
        ngpui::atomicText(root / "config/cipherngp.cfg", o.str());
    }

    void loadConfig() {
        std::ifstream f(root / "config/cipherngp.cfg");
        if (!f) return;
        std::string line;
        while (std::getline(f, line)) {
            auto eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string k = line.substr(0, eq), v = line.substr(eq + 1);
            int iv = std::atoi(v.c_str());
            if (k == "appearance") modern::appearance = std::clamp(iv, 0, 2);
            else if (k == "statusBar") modern::statusBar = (iv != 0);
            else if (k == "displayMode") displayMode = std::clamp(iv, 0, 2);
            else if (k == "speedMode") speedMode = std::clamp(iv, 0, 2);
            else if (k == "saveSlot") saveSlot = std::clamp(iv, 1, 5);
            else if (k == "mute") cipherngp_set_audio_muted(core, iv != 0);
            else if (k == "audioMask") cipherngp_set_audio_mask(core, unsigned(iv) & 0x1Fu);
            else if (k == "consoleMode") cipherngp_set_console_mode(core, iv);
        }
    }

    void applyCheats() {
        if (!enableCheats) {
            cipherngp_set_rom_patches(core, nullptr, 0);
            return;
        }
        std::vector<cipherngp_rom_patch> romPatches;
        for (const auto& c : cheats) {
            if (c.ram) {
                cipherngp_write_memory(core, c.address, c.value);
            } else {
                romPatches.push_back({c.address, c.value, static_cast<int16_t>(c.compare)});
            }
        }
        cipherngp_set_rom_patches(core, romPatches.data(), romPatches.size());
    }

    fs::path stateFilePath() const {
        return root / "SaveState" / (romId + ".slot" + std::to_string(saveSlot) + ".cngps");
    }

    void refreshBrowser() {
        browserEntries.clear();
        if (browserDir.has_parent_path()) {
            browserEntries.push_back({"..", browserDir.parent_path(), true});
        }
        std::error_code ec;
        std::vector<BrowserEntry> dirs, files;
        for (const auto& ent : fs::directory_iterator(browserDir, ec)) {
            if (ec) break;
            std::string name = ent.path().filename().string();
            if (name.empty() || name[0] == '.') continue;
            if (ent.is_directory(ec)) {
                dirs.push_back({name + "/", ent.path(), true});
            } else if (ent.is_regular_file(ec)) {
                std::string ext = ent.path().extension().string();
                std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });
                if (ext == ".ngp" || ext == ".ngc" || ext == ".npc" || ext == ".zip") {
                    files.push_back({name, ent.path(), false});
                }
            }
        }
        auto cmp = [](const BrowserEntry& a, const BrowserEntry& b) { return a.name < b.name; };
        std::sort(dirs.begin(), dirs.end(), cmp);
        std::sort(files.begin(), files.end(), cmp);
        browserEntries.insert(browserEntries.end(), dirs.begin(), dirs.end());
        browserEntries.insert(browserEntries.end(), files.begin(), files.end());
        browserScroll = 0;
    }

    bool loadRomFile(const fs::path& p) {
        std::string ext = p.extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        char err[256]{};
        int ok = 0;
        if (ext == ".zip") {
            ngpui::Bytes bytes;
            std::string innerName;
            if (ngpui::readRomFromZip(p, bytes, innerName)) {
                ok = cipherngp_load_rom_memory(core, bytes.data(), bytes.size(), innerName.c_str(), err, sizeof(err));
            } else {
                notify("No NGP/NGPC ROM in ZIP");
                return false;
            }
        } else {
            ok = cipherngp_load_rom(core, p.c_str(), err, sizeof(err));
        }
        if (!ok) {
            notify(*err ? err : "Failed to load ROM");
            return false;
        }
        romPath = p;
        romId = ngpui::romIdentity(p);
        romTitle = cipherngp_get_rom_title(core);
        rewindHist.clear();
        tasRecording = false;
        tasPlaying = false;
        paused = false;
        screen = Screen::Play;
        s.SetWindowTitle(win, ("CipherNGP - " + (romTitle.empty() ? p.stem().string() : romTitle)).c_str());
        notify("Loaded " + (romTitle.empty() ? p.filename().string() : romTitle));
        return true;
    }

    void saveScreenshotPpm() {
        uint32_t fw = 0, fh = 0;
        const uint32_t* fb = cipherngp_framebuffer(core, &fw, &fh);
        if (!fb) return;
        fs::path out = root / "Screenshots" / (romId + "_" + std::to_string(cipherngp_frame_count(core)) + ".ppm");
        std::ofstream f(out, std::ios::binary | std::ios::trunc);
        if (!f) { notify("Screenshot failed"); return; }
        f << "P6\n" << fw << " " << fh << "\n255\n";
        for (uint32_t i = 0; i < fw * fh; ++i) {
            uint32_t px = fb[i];
            char rgb[3] = { char((px >> 16) & 0xFF), char((px >> 8) & 0xFF), char(px & 0xFF) };
            f.write(rgb, 3);
        }
        notify("Saved " + out.filename().string());
    }

    void setDisplay(int mode) {
        displayMode = std::clamp(mode, 0, 2);
        uint32_t flags = (displayMode == 0) ? 0u : static_cast<uint32_t>(SDL_WINDOW_FULLSCREEN_DESKTOP);
        s.SetWindowFullscreen(win, flags);
        saveConfig();
    }

    void toggleAudioBit(unsigned bit) {
        unsigned mask = cipherngp_get_audio_mask(core);
        mask ^= bit;
        cipherngp_set_audio_mask(core, mask);
        saveConfig();
    }

    void execCommand(int id) {
        if (isGroup(id)) {
            openSub = (openSub == id) ? 0 : id;
            return;
        }
        openMenu = -1;
        openSub = 0;
        switch (id) {
            case CmdOpen: {
                auto ch = nativeChooser.choose("Open Neo Geo Pocket ROM", browserDir, false,
                                               {"*.ngp", "*.ngc", "*.npc", "*.zip", "*.NGP", "*.NGC", "*.NPC", "*.ZIP"});
                if (ch.result == ngpui::NativeChoice::Selected) {
                    browserDir = ch.path.parent_path();
                    loadRomFile(ch.path);
                } else if (ch.result == ngpui::NativeChoice::Unavailable) {
                    screen = Screen::Browser;
                    refreshBrowser();
                }
                break;
            }
            case CmdBios: {
                auto ch = nativeChooser.choose("Import NGP / NGPC BIOS", root / "BIOS", false,
                                               {"*.bin", "*.rom", "*.ngp", "*.BIN", "*.ROM"});
                fs::path bp = (ch.result == ngpui::NativeChoice::Selected) ? ch.path : (root / "BIOS/bios.bin");
                if (ch.result == ngpui::NativeChoice::Cancelled) break;
                char err[256]{};
                if (cipherngp_load_bios(core, bp.c_str(), err, sizeof(err))) {
                    notify("Loaded BIOS from " + bp.filename().string());
                } else {
                    notify(ch.result == ngpui::NativeChoice::Unavailable
                           ? "Place 64 KiB BIOS at BIOS/bios.bin"
                           : (*err ? err : "Invalid BIOS image"));
                }
                break;
            }
            case CmdExportSram: {
                size_t sz = cipherngp_sram_size(core);
                if (!sz) { notify("No ROM loaded"); break; }
                auto ch = nativeChooser.choose("Export Flash SRAM", root / "Saves", false, {"*.ngf", "*.sav"}, true);
                if (ch.result == ngpui::NativeChoice::Cancelled) break;
                fs::path out = (ch.result == ngpui::NativeChoice::Selected) ? ch.path : (root / "Saves" / (romId + ".ngf"));
                ngpui::Bytes buf(sz);
                if (cipherngp_copy_sram(core, buf.data(), buf.size()) == sz && ngpui::atomicWrite(out, buf))
                    notify("Exported " + out.filename().string());
                else notify("SRAM export failed");
                break;
            }
            case CmdImportSram: {
                auto ch = nativeChooser.choose("Import Flash SRAM", root / "Saves", false, {"*.ngf", "*.sav"});
                if (ch.result == ngpui::NativeChoice::Cancelled) break;
                fs::path in = (ch.result == ngpui::NativeChoice::Selected) ? ch.path : (root / "Saves" / (romId + ".ngf"));
                auto buf = ngpui::readFile(in);
                if (!buf.empty() && cipherngp_import_sram(core, buf.data(), buf.size()))
                    notify("Imported " + in.filename().string());
                else notify("No matching .ngf save found");
                break;
            }
            case CmdQuit: running = false; break;
            case CmdPause: paused = !paused; notify(paused ? "Paused" : "Resumed"); break;
            case CmdReset: cipherngp_reset(core); rewindHist.clear(); notify("Reset"); break;
            case CmdSave: {
                auto st = ngpui::snapshot(core);
                if (!st.empty() && ngpui::atomicWrite(stateFilePath(), st))
                    notify("Saved slot " + std::to_string(saveSlot));
                else notify("Save state failed");
                break;
            }
            case CmdLoad: {
                auto st = ngpui::readFile(stateFilePath());
                std::string err;
                if (ngpui::restore(core, st, err)) notify("Loaded slot " + std::to_string(saveSlot));
                else notify(err);
                break;
            }
            case CmdSlot1: case CmdSlot2: case CmdSlot3: case CmdSlot4: case CmdSlot5:
                saveSlot = id - CmdSlot1 + 1; saveConfig(); notify("Slot " + std::to_string(saveSlot)); break;
            case CmdSpeed100: speedMode = 0; saveConfig(); break;
            case CmdSpeed50:  speedMode = 1; saveConfig(); break;
            case CmdSpeed25:  speedMode = 2; saveConfig(); break;
            case CmdWindow:   setDisplay(0); break;
            case CmdFull:     setDisplay(1); break;
            case CmdStretch:  setDisplay(2); break;
            case CmdStatusToggle: modern::statusBar = !modern::statusBar; saveConfig(); break;
            case CmdShot:     saveScreenshotPpm(); break;
            case CmdPrefs:    screen = Screen::Prefs; break;
            case CmdInput:    screen = Screen::Prefs; prefTab = 3; break;
            case CmdMute:     cipherngp_set_audio_muted(core, !cipherngp_is_audio_muted(core)); saveConfig(); break;
            case CmdAudioT1:  toggleAudioBit(1u); break;
            case CmdAudioT2:  toggleAudioBit(2u); break;
            case CmdAudioT3:  toggleAudioBit(4u); break;
            case CmdAudioNoise: toggleAudioBit(8u); break;
            case CmdAudioDac: toggleAudioBit(16u); break;
            case CmdModeAuto:  cipherngp_set_console_mode(core, CIPHERNGP_MODE_AUTO); saveConfig(); notify("Mode: Auto"); break;
            case CmdModeMono:  cipherngp_set_console_mode(core, CIPHERNGP_MODE_MONO); saveConfig(); notify("Mode: NGP Mono"); break;
            case CmdModeColor: cipherngp_set_console_mode(core, CIPHERNGP_MODE_COLOR); saveConfig(); notify("Mode: NGPC Color"); break;
            case CmdAppearanceSystem: modern::appearance = 0; saveConfig(); break;
            case CmdAppearanceLight:  modern::appearance = 1; saveConfig(); break;
            case CmdAppearanceDark:   modern::appearance = 2; saveConfig(); break;
            case CmdTasStart:
                if (!cipherngp_has_rom(core)) { notify("Load a ROM first"); break; }
                if (tasResetBeforeRec) cipherngp_reset(core);
                movie = {ngpui::snapshot(core), {}};
                tasRecording = true; tasPlaying = false;
                notify("TAS recording started");
                break;
            case CmdTasStop:
                if (tasRecording) {
                    tasRecording = false;
                    auto blob = ngpui::encodeMovie(movie);
                    ngpui::atomicWrite(root / "TAS" / (romId + ".cngptas"), blob);
                    notify("TAS saved (" + std::to_string(movie.frames.size()) + " frames)");
                }
                break;
            case CmdTasPlay: {
                auto blob = ngpui::readFile(root / "TAS" / (romId + ".cngptas"));
                std::string err;
                if (ngpui::decodeMovie(blob, movie) && ngpui::restore(core, movie.start, err)) {
                    tasPlaying = true; tasRecording = false; tasCursor = 0;
                    notify("Playing TAS movie");
                } else notify("No valid TAS movie found");
                break;
            }
            case CmdTasStopPlay: tasPlaying = false; notify("TAS playback stopped"); break;
            case CmdTasReset: tasResetBeforeRec = !tasResetBeforeRec; break;
            case CmdCheats: screen = Screen::Cheats; activeField = 0; break;
            case CmdEnableCheats: enableCheats = !enableCheats; applyCheats(); notify(enableCheats ? "Cheats enabled" : "Cheats disabled"); break;
            case CmdShortcuts: screen = Screen::Shortcuts; break;
            case CmdAbout: screen = Screen::About; break;
            case CmdBack: screen = Screen::Play; activeField = -1; break;
            case CmdCheatAdd: {
                ngpui::Cheat c;
                if (ngpui::parseCheat(cheatInput, c)) {
                    cheats.push_back(c);
                    cheatInput.clear();
                    enableCheats = true;
                    applyCheats();
                    notify("Cheat added");
                } else notify("Format: AAAAAA:VV or AAAAAA:VV:CC");
                break;
            }
            case CmdCheatClear: cheats.clear(); applyCheats(); notify("Cheats cleared"); break;
            default:
                if (id >= CmdPrefTabBase && id < CmdPrefTabBase + 7) {
                    prefTab = id - CmdPrefTabBase;
                    prefScroll = 0;
                } else if (id >= CmdBrowserSelectBase) {
                    int idx = id - CmdBrowserSelectBase;
                    if (idx >= 0 && idx < int(browserEntries.size())) {
                        auto ent = browserEntries[idx];
                        if (ent.isDir) { browserDir = ent.path; refreshBrowser(); }
                        else loadRomFile(ent.path);
                    }
                }
                break;
        }
    }

    std::vector<std::pair<int, std::string>> preferenceItems() const {
        switch (prefTab) {
            case 0: return {{CmdAppearanceSystem, "System appearance"}, {CmdAppearanceLight, "Light appearance"}, {CmdAppearanceDark, "Dark appearance"}, {CmdStatusToggle, "Show status bar"}};
            case 1: return {{CmdWindow, "Windowed"}, {CmdFull, "Fullscreen"}, {CmdStretch, "Fullscreen (stretched)"}};
            case 2: return {{CmdMute, "Mute"}, {CmdAudioT1, "PSG tone 1"}, {CmdAudioT2, "PSG tone 2"}, {CmdAudioT3, "PSG tone 3"}, {CmdAudioNoise, "PSG noise"}, {CmdAudioDac, "Stereo DACs"}};
            case 3: return {{CmdShortcuts, "View keyboard shortcuts..."}};
            case 4: return {{CmdModeAuto, "Mode: Auto detect"}, {CmdModeMono, "Mode: NGP Monochrome"}, {CmdModeColor, "Mode: NGPC Color"}, {CmdSpeed100, "100% speed"}, {CmdSpeed50, "50% speed"}, {CmdSpeed25, "25% speed"}, {CmdSlot1, "Save slot 1"}, {CmdSlot2, "Save slot 2"}, {CmdSlot3, "Save slot 3"}, {CmdSlot4, "Save slot 4"}, {CmdSlot5, "Save slot 5"}};
            case 5: return {{CmdTasReset, "Reset before TAS recording"}, {CmdShot, "Capture screenshot (PPM)"}};
            default: return {{CmdBios, "Import NGP BIOS (BIOS/bios.bin)"}, {CmdExportSram, "Export Flash SRAM (.ngf)"}, {CmdImportSram, "Import Flash SRAM (.ngf)"}};
        }
    }

    void drawMenuBar() {
        auto& t = modern::theme();
        fill({0, 0, w, kMenuBarH}, t.panel);
        s.SetRenderDrawColor(ren, t.border.r, t.border.g, t.border.b, 255);
        s.RenderDrawLine(ren, 0, kMenuBarH - 1, w, kMenuBarH - 1);
        int x = 8;
        for (int i = 0; i < int(menus.size()); ++i) {
            int mw = textWidth(menus[i].title, 2) + 20;
            SDL_Rect r{x, 2, mw, kMenuBarH - 4};
            if (openMenu == i || pointInRect(mx, my, r)) {
                fill(r, openMenu == i ? t.selected : t.hover);
            }
            text(r.x + 10, r.y + 5, menus[i].title, 2, t.text);
            hits.push_back({r, 100 + i});
            x += mw + 2;
        }
    }

    void drawOpenDropdown() {
        if (openMenu < 0 || openMenu >= int(menus.size())) { openSub = 0; return; }
        auto& t = modern::theme();
        int x = 8;
        for (int i = 0; i < openMenu; ++i) x += textWidth(menus[i].title, 2) + 22;
        const auto& items = menus[openMenu].items;
        int dw = 250;
        for (const auto& it : items) {
            dw = std::max(dw, textWidth(it.second, 2) + 52);
        }
        int dh = int(items.size()) * 28 + 8;
        if (x + dw > w - 4) x = std::max(4, w - dw - 4);
        SDL_Rect panel{x, kMenuBarH, dw, dh};
        fill(panel, t.panel);
        outline(panel, t.border);

        SDL_Rect subAnchor{0, 0, 0, 0};
        for (int i = 0; i < int(items.size()); ++i) {
            int id = items[i].first;
            SDL_Rect r{x + 4, kMenuBarH + 4 + i * 28, dw - 8, 26};
            bool hoverRow = pointInRect(mx, my, r);
            bool activeGroup = isGroup(id) && openSub == id;
            if (hoverRow) {
                fill(r, t.hover);
                if (isGroup(id)) openSub = id;
                else openSub = 0;
            } else if (activeGroup) {
                fill(r, t.selected);
            }
            text(r.x + 10, r.y + 5, items[i].second, 2, t.text, dw - 44);
            if (isGroup(id)) {
                text(r.x + r.w - 18, r.y + 5, ">", 2, t.secondary);
                if (openSub == id) subAnchor = r;
            } else if (isCheckable(id)) {
                mark(r, isChecked(id), isRadio(id));
            }
            hits.push_back({r, id});
        }

        if (openSub != 0 && subAnchor.w > 0) {
            auto children = subItems(openSub);
            if (!children.empty()) {
                int sw = 210;
                for (const auto& c : children) {
                    sw = std::max(sw, textWidth(c.second, 2) + 48);
                }
                int sh = int(children.size()) * 28 + 8;
                int sx = panel.x + panel.w - 2;
                if (sx + sw > w - 4) sx = std::max(4, panel.x - sw + 2);
                int sy = subAnchor.y - 4;
                if (sy + sh > h - 4) sy = std::max(kMenuBarH, h - sh - 4);
                SDL_Rect sp{sx, sy, sw, sh};
                fill(sp, t.panel);
                outline(sp, t.border);
                for (int i = 0; i < int(children.size()); ++i) {
                    SDL_Rect r{sx + 4, sy + 4 + i * 28, sw - 8, 26};
                    if (pointInRect(mx, my, r)) fill(r, t.hover);
                    text(r.x + 10, r.y + 5, children[i].second, 2, t.text, sw - 40);
                    if (isCheckable(children[i].first)) mark(r, isChecked(children[i].first), isRadio(children[i].first));
                    hits.push_back({r, children[i].first});
                }
            }
        }
    }

    void drawStatusBar() {
        if (!modern::statusBar) return;
        auto& t = modern::theme();
        int y = h - kStatusBarH;
        fill({0, y, w, kStatusBarH}, t.panel);
        s.SetRenderDrawColor(ren, t.border.r, t.border.g, t.border.b, 255);
        s.RenderDrawLine(ren, 0, y, w, y);

        std::string left;
        if (!toast.empty() && s.GetTicks() < toastUntil) {
            left = toast;
        } else if (cipherngp_has_rom(core)) {
            left = (romTitle.empty() ? romPath.filename().string() : romTitle) +
                   "  |  " + (cipherngp_get_active_mode(core) == CIPHERNGP_MODE_COLOR ? "NGPC" : "NGP") +
                   "  |  Slot " + std::to_string(saveSlot);
            if (tasRecording) left += "  |  REC";
            if (tasPlaying) left += "  |  PLAY";
            if (paused) left += "  |  Paused";
        } else {
            left = "CipherNGP ready — File > Open ROM or drop a .ngp/.ngc/.zip";
        }
        text(10, y + 5, left, 1, t.secondary, w - 120);

        char rhs[32];
        std::snprintf(rhs, sizeof(rhs), "%.1f FPS", fps);
        text(w - textWidth(rhs, 1) - 10, y + 5, rhs, 1, t.success);
    }

    void drawPlayArea() {
        auto& t = modern::theme();
        int sb = modern::statusBar ? kStatusBarH : 0;
        int availH = std::max(1, h - kMenuBarH - sb);
        fill({0, kMenuBarH, w, availH}, t.surface);

        if (!cipherngp_has_rom(core)) {
            int cw = std::min(560, w - 48), ch = 220;
            SDL_Rect card{(w - cw) / 2, kMenuBarH + (availH - ch) / 2, cw, ch};
            fill(card, t.panel);
            outline(card, t.border);
            text(card.x + 28, card.y + 34, "CipherNGP", 4, t.accent);
            text(card.x + 28, card.y + 78, "Neo Geo Pocket & Neo Geo Pocket Color emulator", 2, t.text, cw - 56);
            text(card.x + 28, card.y + 108, "Drop a .ngp, .ngc, .npc, or .zip ROM onto this window.", 2, t.secondary, cw - 56);
            button({card.x + 28, card.y + 152, 180, 38}, "Open ROM / ZIP...", CmdOpen);
            button({card.x + 220, card.y + 152, 150, 38}, "Preferences...", CmdPrefs);
            return;
        }

        uint32_t fw = 0, fh = 0;
        const uint32_t* fb = cipherngp_framebuffer(core, &fw, &fh);
        if (fb) s.UpdateTexture(tex, nullptr, fb, int(fw) * 4);

        SDL_Rect dst;
        if (displayMode == 2) {
            dst = {0, kMenuBarH, w, availH};
        } else {
            float aspect = float(kNgpW) / float(kNgpH);
            int dw = w, dh = int(dw / aspect);
            if (dh > availH) { dh = availH; dw = int(dh * aspect); }
            dst = {(w - dw) / 2, kMenuBarH + (availH - dh) / 2, dw, dh};
        }
        s.RenderCopy(ren, tex, nullptr, &dst);
    }

    void drawSettings() {
        auto& t = modern::theme();
        int sb = modern::statusBar ? kStatusBarH : 0;
        fill({0, kMenuBarH, w, h - kMenuBarH - sb}, t.surface);
        int ww = std::min(920, w - 48), x = (w - ww) / 2, y = 56, hh = h - sb - y - 20;
        SDL_Rect a{x, y, ww, hh};
        fill(a, t.panel);
        outline(a, t.border);
        text(x + 18, y + 18, "Preferences", 3, t.text);

        const char* tabs[] = {"General", "Video", "Audio", "Input", "Emulation", "Recording", "Advanced"};
        const char* desc[] = {
            "Appearance and application chrome. Changes save automatically.",
            "Display modes apply immediately.",
            "Control the T6W28 PSG and stereo DAC audio channels.",
            "Keyboard bindings and shortcuts.",
            "Hardware console mode, emulation speed, and save slots.",
            "TAS recording behavior and screenshot capture.",
            "BIOS import and cartridge Flash SRAM persistence."
        };
        fill({x + 9, y + 55, 160, hh - 68}, t.surface);
        for (int i = 0; i < 7; ++i) {
            SDL_Rect r{x + 12, y + 55 + i * 40, 152, 36};
            if (i == prefTab || pointInRect(mx, my, r)) fill(r, i == prefTab ? t.selected : t.hover);
            text(r.x + 12, r.y + 10, tabs[i], 2, t.text);
            hits.push_back({r, CmdPrefTabBase + i});
        }

        int rx = x + 186, rw = ww - 204;
        text(rx, y + 18, tabs[prefTab], 3, t.text);
        text(rx, y + 50, desc[prefTab], 2, t.secondary, rw);

        auto items = preferenceItems();
        int visible = std::max(1, (hh - 140) / 34);
        prefScroll = std::clamp(prefScroll, 0, std::max(0, int(items.size()) - visible));
        for (int i = 0; i < visible && i + prefScroll < int(items.size()); ++i) {
            auto item = items[i + prefScroll];
            SDL_Rect r{rx, y + 80 + i * 34, rw, 31};
            fill(r, pointInRect(mx, my, r) ? t.hover : (i % 2 == 0 ? t.field : t.panel));
            text(r.x + 10, r.y + 8, item.second, 2, t.text, r.w - 43);
            if (isCheckable(item.first)) mark(r, isChecked(item.first), isRadio(item.first));
            else text(r.x + r.w - 20, r.y + 8, ">", 2, t.secondary);
            hits.push_back({r, item.first});
        }
        button({x + ww - 150, y + hh - 45, 136, 32}, "Close", CmdBack);
    }

    void drawShortcuts() {
        heading("Keyboard shortcuts", "Default CipherNGP bindings modeled after CipherSMS.");
        const char* keys[] = {"Arrows / WASD", "Z / J, X / K", "Enter / Backspace", "P", "F5 / F8", "F6", "F9", "Hold R / T", "Esc / F11"};
        const char* acts[] = {"D-Pad", "Button A / B", "Option / Power", "Pause / resume", "Save / load state", "Next save slot", "Screenshot (PPM)", "Rewind / fast-forward", "Fullscreen / close dialog"};
        auto& t = modern::theme();
        int ww = std::min(850, w - 48), x = (w - ww) / 2;
        for (int i = 0; i < 9; ++i) {
            SDL_Rect r{x, kMenuBarH + 85 + i * 39, ww, 35};
            fill(r, i % 2 ? t.panel : t.field);
            text(x + 12, r.y + 10, keys[i], 2, t.text);
            text(x + 250, r.y + 10, acts[i], 2, t.secondary, ww - 260);
        }
        bottom({{CmdBack, "Close"}});
    }

    void drawAbout() {
        heading("About CipherNGP", "Neo Geo Pocket / NGPC emulator for Ubuntu.");
        auto& t = modern::theme();
        int ww = std::min(760, w - 48), x = (w - ww) / 2;
        SDL_Rect card{x, kMenuBarH + 92, ww, 240};
        fill(card, t.panel);
        outline(card, t.border);
        text(card.x + 24, card.y + 24, "CipherNGP 0.1.0", 3, t.text);
        text(card.x + 24, card.y + 66, "Core library: libcipherngp.so.1 (C ABI v" + std::to_string(cipherngp_abi_version()) + ")", 2, t.accent);
        text(card.x + 24, card.y + 98, "Frontend architecture & theme modeled after CipherSMS.", 2, t.secondary, ww - 48);
        text(card.x + 24, card.y + 130, "Data directory: " + root.string(), 2, t.secondary, ww - 48);
        text(card.x + 24, card.y + 162, "Supports .ngp, .ngc, .npc, and .zip ROM archives.", 2, t.secondary, ww - 48);
        bottom({{CmdBack, "Close"}});
    }

    void drawCheats() {
        heading("Cheats", "Enter AAAAAA:VV (or AAAAAA:VV:CC for compare-guarded ROM patches).");
        auto& t = modern::theme();
        int ww = std::min(820, w - 48), x = (w - ww) / 2;
        SDL_Rect inp{x, kMenuBarH + 100, ww - 150, 36};
        fill(inp, t.field);
        outline(inp, activeField == 0 ? t.accent : t.border);
        text(inp.x + 10, inp.y + 10, cheatInput + (activeField == 0 ? "_" : ""), 2, t.text, inp.w - 20);
        button({x + ww - 140, kMenuBarH + 100, 140, 36}, "Add Cheat", CmdCheatAdd);

        int listY = kMenuBarH + 156;
        for (size_t i = 0; i < cheats.size() && i < 10; ++i) {
            const auto& c = cheats[i];
            SDL_Rect r{x, listY + int(i) * 32, ww, 28};
            fill(r, i % 2 ? t.panel : t.field);
            std::string desc = (c.ram ? "RAM " : "ROM ") + ngpui::hex(c.address, 6) + " = " + ngpui::hex(c.value, 2);
            if (c.compare >= 0) desc += " (cmp " + ngpui::hex(unsigned(c.compare), 2) + ")";
            text(r.x + 10, r.y + 6, desc, 2, t.text);
        }
        bottom({{CmdEnableCheats, enableCheats ? "Disable cheats" : "Enable cheats"}, {CmdCheatClear, "Clear all"}, {CmdBack, "Close"}});
    }

    void drawBrowser() {
        heading("Open ROM / ZIP", browserDir.string());
        auto& t = modern::theme();
        int sb = modern::statusBar ? kStatusBarH : 0;
        int ww = std::min(900, w - 48), x = (w - ww) / 2;
        int topY = kMenuBarH + 84;
        int vis = std::max(1, (h - sb - topY - 70) / 30);
        browserScroll = std::clamp(browserScroll, 0, std::max(0, int(browserEntries.size()) - vis));
        for (int i = 0; i < vis && browserScroll + i < int(browserEntries.size()); ++i) {
            int idx = browserScroll + i;
            const auto& e = browserEntries[idx];
            SDL_Rect r{x, topY + i * 30, ww, 28};
            fill(r, pointInRect(mx, my, r) ? t.hover : (i % 2 ? t.panel : t.field));
            text(r.x + 12, r.y + 6, e.name, 2, e.isDir ? t.warning : t.text, ww - 24);
            hits.push_back({r, CmdBrowserSelectBase + idx});
        }
        bottom({{CmdBack, "Cancel"}});
    }

    void render() {
        hits.clear();
        auto& t = modern::theme();
        s.SetRenderDrawColor(ren, t.surface.r, t.surface.g, t.surface.b, 255);
        s.RenderClear(ren);

        switch (screen) {
            case Screen::Play:      drawPlayArea(); break;
            case Screen::Prefs:     drawSettings(); break;
            case Screen::Shortcuts: drawShortcuts(); break;
            case Screen::About:     drawAbout(); break;
            case Screen::Cheats:    drawCheats(); break;
            case Screen::Browser:   drawBrowser(); break;
        }
        drawMenuBar();
        drawStatusBar();
        drawOpenDropdown();
        s.RenderPresent(ren);
    }
};

void mapGameplayKey(cipherngp_handle* core, SDL_Keycode key, bool down) {
    switch (key) {
        case SDLK_UP:    case SDLK_w: cipherngp_set_button(core, CIPHERNGP_UP, down); break;
        case SDLK_DOWN:  case SDLK_s: cipherngp_set_button(core, CIPHERNGP_DOWN, down); break;
        case SDLK_LEFT:  case SDLK_a: cipherngp_set_button(core, CIPHERNGP_LEFT, down); break;
        case SDLK_RIGHT: case SDLK_d: cipherngp_set_button(core, CIPHERNGP_RIGHT, down); break;
        case SDLK_z:     case SDLK_j: cipherngp_set_button(core, CIPHERNGP_A, down); break;
        case SDLK_x:     case SDLK_k: cipherngp_set_button(core, CIPHERNGP_B, down); break;
        case SDLK_RETURN:             cipherngp_set_button(core, CIPHERNGP_OPTION, down); break;
        case SDLK_BACKSPACE:          cipherngp_set_button(core, CIPHERNGP_POWER, down); break;
        default: break;
    }
}

} // namespace

int main(int argc, char** argv) {
    if (argc >= 2 && std::string(argv[1]) == "--native-chooser-helper") {
        return ngpui::runNativeChooserHelper(argc, argv);
    }
    App app;
    if (!loadSdl(app.s)) {
        std::cerr << "CipherNGP: Could not load libSDL2-2.0.so.0. Install SDL2 on Ubuntu (sudo apt install libsdl2-2.0-0).\n";
        return 1;
    }
    try {
        app.root = ngpui::dataRoot();
        ngpui::ensureDataDirectories(app.root);
    } catch (const std::exception& e) {
        std::cerr << "CipherNGP: " << e.what() << "\n";
        return 1;
    }

    app.core = cipherngp_create();
    if (!app.core) {
        std::cerr << "CipherNGP: Failed to create core instance.\n";
        return 1;
    }
    app.loadConfig();
    app.buildMenus();

    if (app.s.Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS) != 0) {
        std::cerr << "SDL_Init failed: " << app.s.GetError() << "\n";
        cipherngp_destroy(app.core);
        return 1;
    }

    app.win = app.s.CreateWindow("CipherNGP", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                 app.w, app.h, SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    app.ren = app.s.CreateRenderer(app.win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!app.ren) app.ren = app.s.CreateRenderer(app.win, -1, SDL_RENDERER_SOFTWARE);
    app.s.SetHint("SDL_RENDER_SCALE_QUALITY", "0");
    app.tex = app.s.CreateTexture(app.ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, kNgpW, kNgpH);

    SDL_AudioSpec want{}, have{};
    want.freq = CIPHERNGP_AUDIO_RATE;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 1024;
    app.audioDev = app.s.OpenAudioDevice(nullptr, 0, &want, &have, 0);
    if (app.audioDev) app.s.PauseAudioDevice(app.audioDev, 0);

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--bios" && i + 1 < argc) {
            char err[256]{};
            cipherngp_load_bios(app.core, argv[++i], err, sizeof(err));
        } else if (!a.empty() && a[0] != '-') {
            app.loadRomFile(a);
        }
    }

    app.audioScratch.resize(2048 * 2);
    app.fpsTimer = app.s.GetPerformanceCounter ? app.s.GetPerformanceCounter() : app.s.GetTicks();
    bool holdRewind = false, holdFF = false;

    while (app.running) {
        uint64_t fStart = app.s.GetPerformanceCounter ? app.s.GetPerformanceCounter() : app.s.GetTicks();
        app.s.GetWindowSize(app.win, &app.w, &app.h);

        SDL_Event ev;
        while (app.s.PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) {
                app.running = false;
            } else if (ev.type == SDL_MOUSEMOTION) {
                app.mx = ev.motion.x;
                app.my = ev.motion.y;
                if (app.openMenu >= 0 && app.my < kMenuBarH) {
                    int bx = 8;
                    for (int i = 0; i < int(app.menus.size()); ++i) {
                        int mw = app.textWidth(app.menus[i].title, 2) + 20;
                        if (app.mx >= bx && app.mx < bx + mw) {
                            if (app.openMenu != i) { app.openMenu = i; app.openSub = 0; }
                            break;
                        }
                        bx += mw + 2;
                    }
                }
            } else if (ev.type == SDL_MOUSEWHEEL) {
                if (app.screen == Screen::Prefs) app.prefScroll -= ev.wheel.y;
                else if (app.screen == Screen::Browser) app.browserScroll -= ev.wheel.y * 2;
            } else if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT) {
                int cx = ev.button.x, cy = ev.button.y;
                bool handled = false;
                for (auto it = app.hits.rbegin(); it != app.hits.rend(); ++it) {
                    if (pointInRect(cx, cy, it->r)) {
                        if (it->id >= 100 && it->id < 100 + int(app.menus.size())) {
                            int idx = it->id - 100;
                            app.openMenu = (app.openMenu == idx) ? -1 : idx; app.openSub = 0;
                        } else {
                            app.execCommand(it->id);
                        }
                        handled = true;
                        break;
                    }
                }
                if (!handled) { app.openMenu = -1; app.openSub = 0; }
            } else if (ev.type == SDL_DROPFILE) {
                if (ev.drop.file) {
                    app.loadRomFile(ev.drop.file);
                    if (app.s.free) app.s.free(ev.drop.file);
                }
            } else if (ev.type == SDL_TEXTINPUT && app.screen == Screen::Cheats && app.activeField == 0) {
                app.cheatInput += ev.text.text;
            } else if (ev.type == SDL_KEYDOWN) {
                SDL_Keycode key = ev.key.keysym.sym;
                if (app.screen == Screen::Cheats && app.activeField == 0 && key == SDLK_BACKSPACE && !app.cheatInput.empty()) {
                    app.cheatInput.pop_back();
                } else if (key == SDLK_ESCAPE) {
                    if (app.openMenu >= 0) { app.openMenu = -1; app.openSub = 0; }
                    else if (app.screen != Screen::Play) { app.screen = Screen::Play; app.activeField = -1; }
                } else if (key == SDLK_F11) {
                    app.setDisplay(app.displayMode == 0 ? 1 : 0);
                } else if (key == SDLK_p) {
                    app.execCommand(CmdPause);
                } else if (key == SDLK_F5) {
                    app.execCommand(CmdSave);
                } else if (key == SDLK_F6) {
                    app.execCommand(CmdSlot1 + (app.saveSlot % 5));
                } else if (key == SDLK_F8) {
                    app.execCommand(CmdLoad);
                } else if (key == SDLK_F9) {
                    app.execCommand(CmdShot);
                } else if (key == SDLK_r && app.screen == Screen::Play) {
                    holdRewind = true;
                } else if (key == SDLK_t && app.screen == Screen::Play) {
                    holdFF = true;
                } else if (key == SDLK_o && (ev.key.keysym.mod & KMOD_CTRL)) {
                    app.execCommand(CmdOpen);
                } else if (app.screen == Screen::Play) {
                    mapGameplayKey(app.core, key, true);
                }
            } else if (ev.type == SDL_KEYUP) {
                SDL_Keycode key = ev.key.keysym.sym;
                if (key == SDLK_r) holdRewind = false;
                else if (key == SDLK_t) holdFF = false;
                else mapGameplayKey(app.core, key, false);
            }
        }

        if (cipherngp_has_rom(app.core) && app.screen == Screen::Play && !app.paused) {
            if (holdRewind) {
                app.rewindHist.pop(app.core, app.tasCursor);
            } else {
                int steps = holdFF ? 3 : 1;
                if (app.speedMode == 1) steps = ((++app.speedTick % 2) == 0) ? 1 : 0;
                else if (app.speedMode == 2) steps = ((++app.speedTick % 4) == 0) ? 1 : 0;
                for (int st = 0; st < steps; ++st) {
                    if (app.enableCheats) app.applyCheats();
                    if (app.tasPlaying) {
                        if (app.tasCursor < app.movie.frames.size())
                            cipherngp_set_input_state(app.core, app.movie.frames[app.tasCursor++]);
                        else app.tasPlaying = false;
                    } else if (app.tasRecording) {
                        app.movie.frames.push_back(cipherngp_get_input_state(app.core));
                    }
                    cipherngp_run_frame(app.core);
                    if ((cipherngp_frame_count(app.core) % 6) == 0)
                        app.rewindHist.push(app.core, app.tasCursor);
                    size_t got = cipherngp_read_audio(app.core, app.audioScratch.data(), 2048);
                    if (app.audioDev && got > 0 && app.s.GetQueuedAudioSize(app.audioDev) < 44100 * 4) {
                        app.s.QueueAudio(app.audioDev, app.audioScratch.data(), uint32_t(got * 2 * sizeof(int16_t)));
                    }
                }
            }
        }

        app.render();

        ++app.fpsFrames;
        if (app.s.GetPerformanceCounter && app.s.GetPerformanceFrequency) {
            uint64_t now = app.s.GetPerformanceCounter();
            double freq = double(app.s.GetPerformanceFrequency());
            double el = double(now - app.fpsTimer) / freq;
            if (el >= 0.5) { app.fps = double(app.fpsFrames) / el; app.fpsFrames = 0; app.fpsTimer = now; }
            double ms = (double(now - fStart) * 1000.0) / freq;
            if (ms < 15.5) app.s.Delay(uint32_t(16.0 - ms));
        } else {
            app.s.Delay(16);
        }
    }

    modern::textCache.clear(app.s);
    if (app.audioDev) app.s.CloseAudioDevice(app.audioDev);
    if (app.tex) app.s.DestroyTexture(app.tex);
    if (app.ren) app.s.DestroyRenderer(app.ren);
    if (app.win) app.s.DestroyWindow(app.win);
    app.s.Quit();
    cipherngp_destroy(app.core);
    if (app.s.lib) dlclose(app.s.lib);
    return 0;
}
