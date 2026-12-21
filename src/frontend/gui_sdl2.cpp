#include "core/system.hpp"
#include "core/bios_hle.hpp"
#include "core/logger.hpp"

#include <SDL.h>
#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr int kBaseW = cipherngp::constants::SCREEN_WIDTH;
constexpr int kBaseH = cipherngp::constants::SCREEN_HEIGHT;
constexpr int kMenuBarH = 22;

struct FileEntry {
    std::string name;
    fs::path path;
    bool is_dir = false;
};

struct GuiState {
    bool running      = true;
    bool paused       = false;
    bool show_fps     = true;
    bool show_menu    = false;
    bool show_browser = false;
    int  scale        = 4;
    int  menu_cursor  = 0;
    int  browser_cursor = 0;
    int  browser_scroll = 0;
    std::string status_toast;
    Uint32 toast_until = 0;
    fs::path browser_dir = fs::current_path();
    std::vector<FileEntry> browser_entries;
    double fps = 0.0;
};

void show_toast(GuiState& gs, const std::string& msg, Uint32 ms = 2000) {
    gs.status_toast = msg;
    gs.toast_until = SDL_GetTicks() + ms;
}

bool is_rom_ext(const fs::path& p) {
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return ext == ".ngp" || ext == ".ngc" || ext == ".npc";
}

void refresh_browser(GuiState& gs) {
    gs.browser_entries.clear();
    if (gs.browser_dir.has_parent_path()) {
        gs.browser_entries.push_back({"..", gs.browser_dir.parent_path(), true});
    }
    std::error_code ec;
    std::vector<FileEntry> dirs, files;
    for (const auto& ent : fs::directory_iterator(gs.browser_dir, ec)) {
        if (ec) break;
        const std::string name = ent.path().filename().string();
        if (name.empty() || name[0] == '.') continue;
        if (ent.is_directory(ec)) {
            dirs.push_back({name + "/", ent.path(), true});
        } else if (ent.is_regular_file(ec) && is_rom_ext(ent.path())) {
            files.push_back({name, ent.path(), false});
        }
    }
    auto by_name = [](const FileEntry& a, const FileEntry& b) { return a.name < b.name; };
    std::sort(dirs.begin(), dirs.end(), by_name);
    std::sort(files.begin(), files.end(), by_name);
    gs.browser_entries.insert(gs.browser_entries.end(), dirs.begin(), dirs.end());
    gs.browser_entries.insert(gs.browser_entries.end(), files.begin(), files.end());
    gs.browser_cursor = 0;
    gs.browser_scroll = 0;
}

// Simple software pixel renderer for overlay text using BiosHle 8x8 ASCII font
void put_pixel(std::vector<cipherngp::u32>& buf, int w, int h, int x, int y, cipherngp::u32 col) {
    if (x >= 0 && x < w && y >= 0 && y < h) {
        buf[static_cast<std::size_t>(y * w + x)] = col;
    }
}

void fill_rect(std::vector<cipherngp::u32>& buf, int w, int h, int rx, int ry, int rw, int rh, cipherngp::u32 col) {
    for (int y = ry; y < ry + rh; ++y) {
        for (int x = rx; x < rx + rw; ++x) {
            put_pixel(buf, w, h, x, y, col);
        }
    }
}

void draw_char(std::vector<cipherngp::u32>& buf, int w, int h, int x, int y, char c, cipherngp::u32 col) {
    unsigned char uc = static_cast<unsigned char>(std::toupper(static_cast<unsigned char>(c)));
    if (uc < 0x20 || uc > 0x5F) uc = '?';
    const cipherngp::u8* font = cipherngp::BiosHle::builtin_font_8x8();
    const cipherngp::u8* glyph = font + (uc - 0x20) * 8;
    for (int row = 0; row < 8; ++row) {
        for (int col_i = 0; col_i < 8; ++col_i) {
            if (glyph[row] & (0x80u >> col_i)) {
                put_pixel(buf, w, h, x + col_i, y + row, col);
            }
        }
    }
}

void draw_text(std::vector<cipherngp::u32>& buf, int w, int h, int x, int y, const std::string& text, cipherngp::u32 col) {
    int cx = x;
    for (char c : text) {
        draw_char(buf, w, h, cx, y, c, col);
        cx += 8;
    }
}

void draw_idle_splash(std::vector<cipherngp::u32>& fb, int w, int h) {
    fill_rect(fb, w, h, 0, 0, w, h, 0xFF141C24u);
    fill_rect(fb, w, h, 8, 8, w - 16, h - 16, 0xFF1D2936u);
    draw_text(fb, w, h, 44, 42, "CIPHERNGP", 0xFF4FD1C5u);
    draw_text(fb, w, h, 24, 62, "NEO GEO POCKET", 0xFFE2E8F0u);
    draw_text(fb, w, h, 20, 92, "DROP ROM HERE OR", 0xFF94A3B8u);
    draw_text(fb, w, h, 24, 108, "PRESS ESC: MENU", 0xFFFBD38Du);
}

void draw_overlay(std::vector<cipherngp::u32>& fb, int w, int h, const GuiState& gs, const cipherngp::System& sys) {
    if (gs.show_fps && !gs.show_browser && !gs.show_menu) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.1f FPS", gs.fps);
        fill_rect(fb, w, h, 2, 2, static_cast<int>(std::strlen(buf)) * 8 + 4, 12, 0xCC000000u);
        draw_text(fb, w, h, 4, 4, buf, 0xFF68D391u);
    }

    if (gs.paused && !gs.show_menu && !gs.show_browser) {
        fill_rect(fb, w, h, 50, 68, 60, 16, 0xE0000000u);
        draw_text(fb, w, h, 56, 72, "PAUSED", 0xFFF6E05Eu);
    }

    if (!gs.status_toast.empty() && SDL_GetTicks() < gs.toast_until) {
        const int tw = static_cast<int>(gs.status_toast.size()) * 8 + 8;
        fill_rect(fb, w, h, 4, h - 18, std::min(tw, w - 8), 14, 0xE01A202Cu);
        draw_text(fb, w, h, 8, h - 15, gs.status_toast, 0xFF90CDF4u);
    }

    if (gs.show_menu) {
        fill_rect(fb, w, h, 14, 16, w - 28, h - 32, 0xEE0F172Au);
        draw_text(fb, w, h, 28, 22, "CIPHERNGP MENU", 0xFF4FD1C5u);

        const std::vector<std::string> items = {
            "OPEN ROM...",
            "RESET",
            gs.paused ? "RESUME" : "PAUSE",
            "SAVE STATE (F5)",
            "LOAD STATE (F9)",
            sys.is_audio_muted() ? "AUDIO: MUTED" : "AUDIO: ON",
            "SCALE: " + std::to_string(gs.scale) + "X",
            "SCREENSHOT (F12)",
            "QUIT"
        };

        for (int i = 0; i < static_cast<int>(items.size()); ++i) {
            const int iy = 38 + i * 11;
            if (i == gs.menu_cursor) {
                fill_rect(fb, w, h, 20, iy - 1, w - 40, 10, 0xFF2B6CB0u);
            }
            draw_text(fb, w, h, 24, iy, items[i], i == gs.menu_cursor ? 0xFFFFFFFFu : 0xFFCBD5E1u);
        }
    } else if (gs.show_browser) {
        fill_rect(fb, w, h, 4, 8, w - 8, h - 16, 0xEE0F172Au);
        draw_text(fb, w, h, 10, 12, "OPEN ROM (ESC)", 0xFF4FD1C5u);
        constexpr int kVisible = 10;
        const int total = static_cast<int>(gs.browser_entries.size());
        for (int i = 0; i < kVisible && gs.browser_scroll + i < total; ++i) {
            const int idx = gs.browser_scroll + i;
            const auto& e = gs.browser_entries[idx];
            const int iy = 28 + i * 11;
            if (idx == gs.browser_cursor) {
                fill_rect(fb, w, h, 8, iy - 1, w - 16, 10, 0xFF2B6CB0u);
            }
            std::string label = e.name.substr(0, 17);
            const cipherngp::u32 col = e.is_dir ? 0xFFFBD38Du : 0xFFE2E8F0u;
            draw_text(fb, w, h, 10, iy, label, idx == gs.browser_cursor ? 0xFFFFFFFFu : col);
        }
        if (total == 0) {
            draw_text(fb, w, h, 16, 68, "NO ROMS FOUND", 0xFF94A3B8u);
        }
    }
}

void audio_callback(void* userdata, Uint8* stream, int len) {
    auto* sys = static_cast<cipherngp::System*>(userdata);
    const std::size_t frames_needed = static_cast<std::size_t>(len / (2 * sizeof(cipherngp::s16)));
    auto* out = reinterpret_cast<cipherngp::s16*>(stream);
    const std::size_t got = sys->read_audio(out, frames_needed);
    if (got < frames_needed) {
        std::memset(out + got * 2, 0, (frames_needed - got) * 2 * sizeof(cipherngp::s16));
    }
}

void map_key_input(cipherngp::System& sys, SDL_Keycode key, bool pressed) {
    using cipherngp::Button;
    switch (key) {
        case SDLK_UP:    case SDLK_w: sys.set_button(Button::Up, pressed); break;
        case SDLK_DOWN:  case SDLK_s: sys.set_button(Button::Down, pressed); break;
        case SDLK_LEFT:  case SDLK_a: sys.set_button(Button::Left, pressed); break;
        case SDLK_RIGHT: case SDLK_d: sys.set_button(Button::Right, pressed); break;
        case SDLK_z:     case SDLK_j: sys.set_button(Button::A, pressed); break;
        case SDLK_x:     case SDLK_k: sys.set_button(Button::B, pressed); break;
        case SDLK_RETURN:             sys.set_button(Button::Option, pressed); break;
        case SDLK_BACKSPACE:          sys.set_button(Button::Power, pressed); break;
        default: break;
    }
}

void update_window_title(SDL_Window* win, const cipherngp::System& sys) {
    std::string title = "CipherNGP";
    if (sys.is_rom_loaded()) {
        title += " - " + sys.cartridge().header().title;
    }
    SDL_SetWindowTitle(win, title.c_str());
}

std::string default_state_path(const cipherngp::System& sys) {
    if (!sys.is_rom_loaded()) return "cipherngp.sav";
    return sys.cartridge().path() + ".state";
}

} // namespace

int main(int argc, char** argv) {
    std::string rom_path;
    std::string bios_path;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--bios" && i + 1 < argc) {
            bios_path = argv[++i];
        } else if (!arg.empty() && arg[0] != '-') {
            rom_path = arg;
        }
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS) != 0) {
        std::cerr << "SDL_Init failed: " << SDL_GetError() << "\n";
        return 1;
    }

    cipherngp::System sys;
    if (!bios_path.empty()) sys.load_bios(bios_path);
    if (!rom_path.empty()) sys.load_rom(rom_path);

    GuiState gs;
    const int win_w = kBaseW * gs.scale;
    const int win_h = kBaseH * gs.scale + kMenuBarH;

    SDL_Window* window = SDL_CreateWindow(
        "CipherNGP",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        win_w, win_h,
        SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE
    );
    if (!window) {
        std::cerr << "SDL_CreateWindow failed: " << SDL_GetError() << "\n";
        SDL_Quit();
        return 1;
    }
    update_window_title(window, sys);

    SDL_Renderer* renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer) {
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0"); // Crisp nearest-neighbor pixels

    SDL_Texture* texture = SDL_CreateTexture(
        renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, kBaseW, kBaseH
    );

    // Open SDL2 stereo audio stream
    SDL_AudioSpec want{}, have{};
    want.freq = cipherngp::constants::AUDIO_SAMPLE_RATE;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 1024;
    want.callback = audio_callback;
    want.userdata = &sys;
    SDL_AudioDeviceID audio_dev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    if (audio_dev != 0) {
        SDL_PauseAudioDevice(audio_dev, 0);
    }

    std::vector<cipherngp::u32> present_buf(static_cast<std::size_t>(kBaseW * kBaseH), 0xFF000000u);

    auto apply_scale = [&](int new_scale) {
        gs.scale = std::clamp(new_scale, 2, 6);
        SDL_SetWindowSize(window, kBaseW * gs.scale, kBaseH * gs.scale + kMenuBarH);
        show_toast(gs, "SCALE " + std::to_string(gs.scale) + "X");
    };

    auto trigger_menu_action = [&](int idx) {
        switch (idx) {
            case 0: // Open ROM
                gs.show_menu = false;
                gs.show_browser = true;
                refresh_browser(gs);
                break;
            case 1: // Reset
                sys.reset();
                gs.show_menu = false;
                show_toast(gs, "RESET");
                break;
            case 2: // Pause/Resume
                gs.paused = !gs.paused;
                gs.show_menu = false;
                break;
            case 3: // Save State
                if (sys.save_state(default_state_path(sys))) show_toast(gs, "STATE SAVED");
                else show_toast(gs, "SAVE FAILED");
                gs.show_menu = false;
                break;
            case 4: // Load State
                if (sys.load_state(default_state_path(sys))) show_toast(gs, "STATE LOADED");
                else show_toast(gs, "LOAD FAILED");
                gs.show_menu = false;
                break;
            case 5: // Audio toggle
                sys.set_audio_muted(!sys.is_audio_muted());
                show_toast(gs, sys.is_audio_muted() ? "AUDIO MUTED" : "AUDIO ON");
                break;
            case 6: // Scale cycle
                apply_scale(gs.scale >= 5 ? 2 : gs.scale + 1);
                break;
            case 7: // Screenshot
                if (sys.save_screenshot_ppm("cipherngp_shot.ppm")) show_toast(gs, "SHOT SAVED");
                else show_toast(gs, "SHOT FAILED");
                gs.show_menu = false;
                break;
            case 8: // Quit
                gs.running = false;
                break;
        }
    };

    Uint64 fps_timer = SDL_GetPerformanceCounter();
    int fps_frames = 0;

    while (gs.running) {
        const Uint64 frame_start = SDL_GetPerformanceCounter();

        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) {
                gs.running = false;
            } else if (ev.type == SDL_DROPFILE) {
                if (ev.drop.file) {
                    if (sys.load_rom(ev.drop.file)) {
                        update_window_title(window, sys);
                        gs.show_menu = false;
                        gs.show_browser = false;
                        gs.paused = false;
                        show_toast(gs, "LOADED ROM");
                    } else {
                        show_toast(gs, "LOAD ERROR");
                    }
                    SDL_free(ev.drop.file);
                }
            } else if (ev.type == SDL_KEYDOWN) {
                const SDL_Keycode key = ev.key.keysym.sym;
                if (key == SDLK_ESCAPE) {
                    if (gs.show_browser) {
                        gs.show_browser = false;
                    } else {
                        gs.show_menu = !gs.show_menu;
                    }
                } else if (gs.show_menu) {
                    if (key == SDLK_UP) gs.menu_cursor = (gs.menu_cursor + 8) % 9;
                    else if (key == SDLK_DOWN) gs.menu_cursor = (gs.menu_cursor + 1) % 9;
                    else if (key == SDLK_RETURN || key == SDLK_z) trigger_menu_action(gs.menu_cursor);
                } else if (gs.show_browser) {
                    const int total = static_cast<int>(gs.browser_entries.size());
                    if (key == SDLK_UP && gs.browser_cursor > 0) {
                        --gs.browser_cursor;
                        if (gs.browser_cursor < gs.browser_scroll) gs.browser_scroll = gs.browser_cursor;
                    } else if (key == SDLK_DOWN && gs.browser_cursor + 1 < total) {
                        ++gs.browser_cursor;
                        if (gs.browser_cursor >= gs.browser_scroll + 10) ++gs.browser_scroll;
                    } else if ((key == SDLK_RETURN || key == SDLK_z) && total > 0) {
                        const auto entry = gs.browser_entries[gs.browser_cursor];
                        if (entry.is_dir) {
                            gs.browser_dir = entry.path;
                            refresh_browser(gs);
                        } else if (sys.load_rom(entry.path.string())) {
                            update_window_title(window, sys);
                            gs.show_browser = false;
                            gs.paused = false;
                            show_toast(gs, "LOADED ROM");
                        } else {
                            show_toast(gs, "LOAD ERROR");
                        }
                    }
                } else {
                    if (key == SDLK_SPACE) { gs.paused = !gs.paused; }
                    else if (key == SDLK_m) {
                        sys.set_audio_muted(!sys.is_audio_muted());
                        show_toast(gs, sys.is_audio_muted() ? "AUDIO MUTED" : "AUDIO ON");
                    } else if (key == SDLK_F1) {
                        sys.reset();
                        show_toast(gs, "RESET");
                    } else if (key == SDLK_F2) {
                        apply_scale(gs.scale >= 5 ? 2 : gs.scale + 1);
                    } else if (key == SDLK_F3) {
                        gs.show_fps = !gs.show_fps;
                    } else if (key == SDLK_F5) {
                        show_toast(gs, sys.save_state(default_state_path(sys)) ? "STATE SAVED" : "SAVE FAILED");
                    } else if (key == SDLK_F9) {
                        show_toast(gs, sys.load_state(default_state_path(sys)) ? "STATE LOADED" : "LOAD FAILED");
                    } else if (key == SDLK_F12) {
                        show_toast(gs, sys.save_screenshot_ppm("cipherngp_shot.ppm") ? "SHOT SAVED" : "SHOT FAILED");
                    } else {
                        map_key_input(sys, key, true);
                    }
                }
            } else if (ev.type == SDL_KEYUP && !gs.show_menu && !gs.show_browser) {
                map_key_input(sys, ev.key.keysym.sym, false);
            }
        }

        if (sys.is_rom_loaded() && !gs.paused && !gs.show_menu && !gs.show_browser) {
            sys.run_frame();
            std::memcpy(present_buf.data(), sys.framebuffer(), present_buf.size() * sizeof(cipherngp::u32));
        } else if (!sys.is_rom_loaded()) {
            draw_idle_splash(present_buf, kBaseW, kBaseH);
        } else {
            std::memcpy(present_buf.data(), sys.framebuffer(), present_buf.size() * sizeof(cipherngp::u32));
        }

        draw_overlay(present_buf, kBaseW, kBaseH, gs, sys);

        SDL_UpdateTexture(texture, nullptr, present_buf.data(), kBaseW * static_cast<int>(sizeof(cipherngp::u32)));

        int out_w = 0, out_h = 0;
        SDL_GetRendererOutputSize(renderer, &out_w, &out_h);
        SDL_SetRenderDrawColor(renderer, 16, 22, 30, 255);
        SDL_RenderClear(renderer);

        // Maintain crisp aspect ratio below top bar area
        const int avail_h = std::max(1, out_h - kMenuBarH);
        const float aspect = static_cast<float>(kBaseW) / static_cast<float>(kBaseH);
        int dst_w = out_w;
        int dst_h = static_cast<int>(dst_w / aspect);
        if (dst_h > avail_h) {
            dst_h = avail_h;
            dst_w = static_cast<int>(dst_h * aspect);
        }
        SDL_Rect dst_rect{ (out_w - dst_w) / 2, kMenuBarH + (avail_h - dst_h) / 2, dst_w, dst_h };
        SDL_RenderCopy(renderer, texture, nullptr, &dst_rect);
        SDL_RenderPresent(renderer);

        ++fps_frames;
        const Uint64 now = SDL_GetPerformanceCounter();
        const double elapsed_fps = static_cast<double>(now - fps_timer) / static_cast<double>(SDL_GetPerformanceFrequency());
        if (elapsed_fps >= 0.5) {
            gs.fps = static_cast<double>(fps_frames) / elapsed_fps;
            fps_frames = 0;
            fps_timer = now;
        }

        // Frame pacing fallback (~59.95 Hz) if VSync is disabled
        const double frame_ms = (static_cast<double>(now - frame_start) * 1000.0) / static_cast<double>(SDL_GetPerformanceFrequency());
        const double target_ms = 1000.0 / cipherngp::constants::FRAME_RATE_HZ;
        if (frame_ms < target_ms - 1.0) {
            SDL_Delay(static_cast<Uint32>(target_ms - frame_ms - 0.5));
        }
    }

    if (audio_dev != 0) SDL_CloseAudioDevice(audio_dev);
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
