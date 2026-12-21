#pragma once

#include <cstdint>
#include <cstddef>
#include <array>
#include <vector>
#include <string>

namespace cipherngp {

using u8  = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

using s8  = std::int8_t;
using s16 = std::int16_t;
using s32 = std::int32_t;
using s64 = std::int64_t;

namespace constants {
    constexpr int SCREEN_WIDTH  = 160;
    constexpr int SCREEN_HEIGHT = 152;
    constexpr int SCANLINES_TOTAL = 199;
    constexpr int CYCLES_PER_SCANLINE = 515;
    constexpr int CYCLES_PER_FRAME = CYCLES_PER_SCANLINE * SCANLINES_TOTAL; // 102,485
    constexpr double MASTER_CLOCK_HZ = 6144000.0; // 6.144 MHz TLCS-900/H base clock
    constexpr double Z80_CLOCK_HZ    = 3072000.0; // 3.072 MHz Z80 sound CPU
    constexpr double FRAME_RATE_HZ   = MASTER_CLOCK_HZ / static_cast<double>(CYCLES_PER_FRAME); // ~59.95 Hz
    constexpr int AUDIO_SAMPLE_RATE  = 44100;

    constexpr u32 MAIN_RAM_BASE   = 0x004000;
    constexpr u32 MAIN_RAM_SIZE   = 0x003000; // 12 KB
    constexpr u32 Z80_RAM_BASE    = 0x007000;
    constexpr u32 Z80_RAM_SIZE    = 0x001000; // 4 KB
    constexpr u32 VRAM_BASE       = 0x008000;
    constexpr u32 VRAM_SIZE       = 0x004000; // 16 KB
    constexpr u32 CART_CS0_BASE   = 0x200000;
    constexpr u32 CART_CS0_SIZE   = 0x200000; // 2 MB
    constexpr u32 CART_CS1_BASE   = 0x800000;
    constexpr u32 CART_CS1_SIZE   = 0x200000; // 2 MB
    constexpr u32 BIOS_BASE       = 0xFF0000;
    constexpr u32 BIOS_SIZE       = 0x010000; // 64 KB
}

enum class ConsoleMode : u8 {
    Monochrome = 0x00, // Original NGP
    Color      = 0x10  // Neo Geo Pocket Color
};

enum class Button : u8 {
    Up     = 1 << 0,
    Down   = 1 << 1,
    Left   = 1 << 2,
    Right  = 1 << 3,
    A      = 1 << 4,
    B      = 1 << 5,
    Option = 1 << 6,
    Power  = 1 << 7
};

inline u8 operator|(Button a, Button b) {
    return static_cast<u8>(static_cast<u8>(a) | static_cast<u8>(b));
}

} // namespace cipherngp
