#pragma once

#include "types.hpp"

namespace cipherngp {

class Tlcs900h;
class Bus;
class Rtc;
class Cartridge;
class K2GE;

// High-Level Emulation of the Neo Geo Pocket / NGPC BIOS
// Allows running homebrew and commercial ROMs without an external BIOS dump.
class BiosHle {
public:
    BiosHle(Rtc& rtc, Cartridge& cart, K2GE& k2ge);

    void install_vectors(Bus& bus, ConsoleMode mode);
    bool handle_call(u32 addr, Tlcs900h& cpu, Bus& bus);
    bool handle_swi(u8 num, Tlcs900h& cpu, Bus& bus);

    static const u8* builtin_font_8x8();

private:
    void load_system_font(Bus& bus, u16 char_index, u8 fg_color, u8 bg_color);

    Rtc& rtc_;
    Cartridge& cart_;
    K2GE& k2ge_;
};

} // namespace cipherngp
