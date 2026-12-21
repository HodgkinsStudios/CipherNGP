#pragma once

#include "types.hpp"
#include "cartridge.hpp"
#include "k2ge.hpp"
#include "apu.hpp"
#include "timers.hpp"
#include "interrupts.hpp"
#include "input.hpp"
#include "rtc.hpp"
#include "bus.hpp"
#include "z80.hpp"
#include "bios_hle.hpp"
#include "tlcs900h.hpp"
#include "savestate.hpp"

namespace cipherngp {

class System {
public:
    System();

    bool load_rom(const std::string& path);
    bool load_rom_memory(const std::vector<u8>& data, const std::string& name = "memory.ngp");
    bool load_bios(const std::string& path);
    void reset();
    void set_console_mode_override(ConsoleMode mode) { has_mode_override_ = true; mode_override_ = mode; }
    void clear_console_mode_override() { has_mode_override_ = false; }

    // Advance emulation by exactly one full video frame (199 scanlines x 515 master cycles)
    void run_frame();

    // Input control
    void set_button(Button btn, bool pressed);
    void set_input_state(u8 mask);

    // Output access
    const u32* framebuffer() const { return k2ge_.framebuffer(); }
    std::size_t read_audio(s16* dst, std::size_t max_stereo_frames) {
        return apu_.read_samples(dst, max_stereo_frames);
    }
    void set_audio_muted(bool muted) { apu_.set_muted(muted); }
    bool is_audio_muted() const { return apu_.is_muted(); }

    // Utilities
    bool save_screenshot_ppm(const std::string& path) const;
    bool save_state(const std::string& path) const;
    bool load_state(const std::string& path);

    bool is_rom_loaded() const { return cart_.is_loaded(); }
    u64 frame_count() const { return frame_count_; }
    void set_frame_count(u64 fc) { frame_count_ = fc; }

    // Component accessors
    Cartridge& cartridge() { return cart_; }
    const Cartridge& cartridge() const { return cart_; }
    K2GE& k2ge() { return k2ge_; }
    const K2GE& k2ge() const { return k2ge_; }
    Apu& apu() { return apu_; }
    const Apu& apu() const { return apu_; }
    Timers& timers() { return timers_; }
    const Timers& timers() const { return timers_; }
    InterruptController& interrupts() { return ints_; }
    const InterruptController& interrupts() const { return ints_; }
    Input& input() { return input_; }
    const Input& input() const { return input_; }
    Rtc& rtc() { return rtc_; }
    const Rtc& rtc() const { return rtc_; }
    Bus& bus() { return bus_; }
    const Bus& bus() const { return bus_; }
    Z80& z80() { return z80_; }
    const Z80& z80() const { return z80_; }
    Tlcs900h& cpu() { return cpu_; }
    const Tlcs900h& cpu() const { return cpu_; }
    BiosHle& bios() { return bios_; }
    const BiosHle& bios() const { return bios_; }

private:
    Cartridge cart_;
    K2GE k2ge_;
    Apu apu_;
    Timers timers_;
    InterruptController ints_;
    Input input_;
    Rtc rtc_;
    Z80 z80_;
    Bus bus_;
    BiosHle bios_;
    Tlcs900h cpu_;

    int z80_cycle_accum_ = 0;
    u64 frame_count_ = 0;
    bool has_mode_override_ = false;
    ConsoleMode mode_override_ = ConsoleMode::Color;
};

} // namespace cipherngp
