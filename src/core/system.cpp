#include "system.hpp"
#include "logger.hpp"

#include <fstream>

namespace cipherngp {

System::System()
    : z80_(bus_),
      bus_(cart_, k2ge_, apu_, timers_, ints_, input_, rtc_, z80_),
      bios_(rtc_, cart_, k2ge_),
      cpu_(bus_, ints_, bios_) {
    reset();
}

bool System::load_rom(const std::string& path) {
    if (!cart_.load_from_file(path)) return false;
    // Try loading matching .ngf flash save if present
    cart_.load_flash(path + ".ngf");
    reset();
    return true;
}

bool System::load_rom_memory(const std::vector<u8>& data, const std::string& name) {
    if (!cart_.load_from_memory(data, name)) return false;
    reset();
    return true;
}

bool System::load_bios(const std::string& path) {
    return bus_.load_bios_from_file(path);
}

void System::reset() {
    const ConsoleMode mode = has_mode_override_ ? mode_override_ : (cart_.is_loaded() ? cart_.detected_mode() : ConsoleMode::Color);
    cart_.reset_flash_state();
    bus_.reset();
    k2ge_.reset(mode);
    apu_.reset();
    timers_.reset();
    ints_.reset();
    input_.reset();
    rtc_.reset();
    z80_.reset();

    if (!bus_.has_real_bios()) {
        bios_.install_vectors(bus_, mode);
    }

    const u32 entry = cart_.is_loaded() ? cart_.header().entry_point : 0x200040u;
    cpu_.reset(entry);
    z80_cycle_accum_ = 0;
    frame_count_ = 0;
}

void System::set_button(Button btn, bool pressed) {
    input_.set_button(btn, pressed);
}

void System::set_input_state(u8 mask) {
    input_.set_state(mask);
}

void System::run_frame() {
    for (int line = 0; line < constants::SCANLINES_TOTAL; ++line) {
        k2ge_.begin_scanline(line);

        int cycles_left = constants::CYCLES_PER_SCANLINE;
        int line_cycles = 0;
        const bool z80_on = bus_.z80_enabled();
        while (cycles_left > 0) {
            const int c = cpu_.step();
            const int step_c = (c > 0) ? c : 4;
            cycles_left -= step_c;
            line_cycles += step_c;

            if (timers_.any_running()) {
                timers_.step(step_c, ints_);
            }

            // Run Z80 sound CPU at half base clock (3.072 MHz)
            if (z80_on) {
                z80_cycle_accum_ += step_c;
                while (z80_cycle_accum_ >= 8) {
                    const int zc = z80_.step();
                    z80_cycle_accum_ -= (zc > 0 ? zc * 2 : 8);
                }
            }
        }
        apu_.step(line_cycles);

        if (line < constants::SCREEN_HEIGHT) {
            k2ge_.render_scanline(line);
        }

        bool vblank = false;
        bool hblank = false;
        k2ge_.end_scanline(line, vblank, hblank);
        if (hblank) {
            timers_.pulse_hblank(ints_);
        }
        if (vblank) {
            ints_.request(IntSource::VBlank);
            if (bus_.z80_enabled()) {
                z80_.trigger_int();
            }
        }
    }
    ++frame_count_;
}

bool System::save_screenshot_ppm(const std::string& path) const {
    std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
    if (!ofs) return false;
    ofs << "P6\n" << constants::SCREEN_WIDTH << " " << constants::SCREEN_HEIGHT << "\n255\n";
    const u32* fb = k2ge_.framebuffer();
    for (int i = 0; i < constants::SCREEN_WIDTH * constants::SCREEN_HEIGHT; ++i) {
        const u32 px = fb[i];
        const char rgb[3] = {
            static_cast<char>((px >> 16) & 0xFF),
            static_cast<char>((px >> 8) & 0xFF),
            static_cast<char>(px & 0xFF)
        };
        ofs.write(rgb, 3);
    }
    return ofs.good();
}

bool System::save_state(const std::string& path) const {
    return SaveState::save_to_file(*this, path);
}

bool System::load_state(const std::string& path) {
    return SaveState::load_from_file(*this, path);
}

} // namespace cipherngp
