#pragma once

#include "types.hpp"

namespace cipherngp {

class Cartridge;
class K2GE;
class Apu;
class Timers;
class InterruptController;
class Input;
class Rtc;
class Z80;

class Bus {
public:
    Bus(Cartridge& cart, K2GE& k2ge, Apu& apu, Timers& timers,
        InterruptController& ints, Input& input, Rtc& rtc, Z80& z80);

    void reset();
    bool load_bios_from_file(const std::string& path);
    bool has_real_bios() const { return has_real_bios_; }

    // 24-bit TLCS-900/H memory access
    u8  read8(u32 addr) const;
    u16 read16(u32 addr) const;
    u32 read32(u32 addr) const;

    void write8(u32 addr, u8 value);
    void write16(u32 addr, u16 value);
    void write32(u32 addr, u32 value);

    // Z80 side access (16-bit address space)
    u8 z80_read8(u16 addr) const;
    void z80_write8(u16 addr, u8 value);

    // Direct accessors
    u8* main_ram() { return main_ram_.data(); }
    const u8* main_ram() const { return main_ram_.data(); }
    u8* z80_ram() { return z80_ram_.data(); }
    const u8* z80_ram() const { return z80_ram_.data(); }
    u8* bios_rom() { return bios_.data(); }
    const u8* bios_rom() const { return bios_.data(); }

    bool z80_enabled() const { return z80_enabled_; }
    void set_z80_enabled(bool en) { z80_enabled_ = en; }
    u8 z80_comm_byte() const { return z80_comm_; }
    void set_z80_comm_byte(u8 v) { z80_comm_ = v; }
    u8 clock_gear() const { return clock_gear_; }
    void set_clock_gear(u8 gear) { clock_gear_ = gear & 0x07; }

    void serialize(std::vector<u8>& out) const;
    bool deserialize(const u8*& ptr, const u8* end);

private:
    Cartridge& cart_;
    K2GE& k2ge_;
    Apu& apu_;
    Timers& timers_;
    InterruptController& ints_;
    Input& input_;
    Rtc& rtc_;
    Z80& z80_;

    std::array<u8, constants::MAIN_RAM_SIZE> main_ram_{}; // 0x004000 - 0x006FFF
    std::array<u8, constants::Z80_RAM_SIZE>  z80_ram_{};  // 0x007000 - 0x007FFF
    std::array<u8, constants::BIOS_SIZE>     bios_{};     // 0xFF0000 - 0xFFFFFF
    std::array<u8, 0x100>                    sfr_{};      // 0x000000 - 0x0000FF mirror

    bool has_real_bios_ = false;
    bool z80_enabled_   = false;
    u8 z80_comm_        = 0;
    u8 clock_gear_      = 0; // 0 = full speed (6.144 MHz), 1..4 = divided
};

} // namespace cipherngp
