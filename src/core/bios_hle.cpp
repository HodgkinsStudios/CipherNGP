#include "bios_hle.hpp"
#include "tlcs900h.hpp"
#include "bus.hpp"
#include "rtc.hpp"
#include "cartridge.hpp"
#include "k2ge.hpp"
#include "logger.hpp"

namespace cipherngp {

namespace {
// Standard NGP BIOS system call entry addresses
// Map SNK BIOS VECT_INTLVSET interrupt ID (RC3) to register address and nibble.
// ID 0 = INT0 (0x70 low), ID 1 = INT4/VBlank (0x71 low), ID 2 = INT5/Z80 (0x71 high),
// ID 3+ = consecutive nibbles from 0x72 upward.
inline void apply_intlvset(Bus& bus, u8 prio, u8 id) {
    u32 reg_addr = 0;
    bool hi = false;
    if (id == 0) {
        reg_addr = 0x0070u;
        hi = false;
    } else if (id == 1) {
        reg_addr = 0x0071u;
        hi = false;
    } else if (id == 2) {
        reg_addr = 0x0071u;
        hi = true;
    } else {
        const u8 adj = static_cast<u8>(id - 3);
        reg_addr = 0x0072u + (adj >> 1);
        hi = (adj & 1) != 0;
    }
    if (reg_addr <= 0x007Bu) {
        u8 cur = bus.read8(reg_addr);
        if (hi) cur = static_cast<u8>((cur & 0x0F) | ((prio & 0x07) << 4));
        else    cur = static_cast<u8>((cur & 0xF0) | (prio & 0x07));
        bus.write8(reg_addr, cur);
    }
}

constexpr u32 VEC_SHUTDOWN        = 0xFFFE00;
constexpr u32 VEC_CLOCKGEARSET    = 0xFFFE04;
constexpr u32 VEC_RTCGET          = 0xFFFE08;
constexpr u32 VEC_INTLVSET        = 0xFFFE10;
constexpr u32 VEC_SYSFONTSET      = 0xFFFE14;
constexpr u32 VEC_FLASHWRITE      = 0xFFFE18;
constexpr u32 VEC_FLASHALLERS     = 0xFFFE1C;
constexpr u32 VEC_FLASHERS        = 0xFFFE20;
constexpr u32 VEC_ALARMSET        = 0xFFFE24;
constexpr u32 VEC_ALARM_DOWN      = 0xFFFE28;
constexpr u32 VEC_FLASHPROTECT    = 0xFFFE2C;
constexpr u32 VEC_GEMODESET       = 0xFFFE30;
constexpr u32 VEC_COMINIT         = 0xFFFE34;
constexpr u32 VEC_COMSENDSTART    = 0xFFFE38;
constexpr u32 VEC_COMRECIVESTART  = 0xFFFE3C;
constexpr u32 VEC_COMCREATEDATA   = 0xFFFE40;
constexpr u32 VEC_COMGETBUF       = 0xFFFE44;
constexpr u32 VEC_COMONRTS        = 0xFFFE48;
constexpr u32 VEC_COMOFFRTS       = 0xFFFE4C;
constexpr u32 VEC_COMSENDSTATUS   = 0xFFFE50;
constexpr u32 VEC_COMRECIVESTATUS = 0xFFFE54;
constexpr u32 VEC_COMCREATEBUFDATA= 0xFFFE58;
constexpr u32 VEC_COMGETBUFDATA   = 0xFFFE5C;

// Minimal compact 8x8 ASCII font for characters 0x20..0x5F (64 glyphs)
// Each byte is one row, MSB = leftmost pixel.
constexpr u8 kFont8x8[64][8] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, // ' '
    {0x18,0x3C,0x3C,0x18,0x18,0x00,0x18,0x00}, // '!'
    {0x6C,0x6C,0x24,0x00,0x00,0x00,0x00,0x00}, // '"'
    {0x6C,0x6C,0xFE,0x6C,0xFE,0x6C,0x6C,0x00}, // '#'
    {0x18,0x3E,0x60,0x3C,0x06,0x7C,0x18,0x00}, // '$'
    {0x00,0xC6,0xCC,0x18,0x30,0x66,0xC6,0x00}, // '%'
    {0x38,0x6C,0x38,0x76,0xDC,0xCC,0x76,0x00}, // '&'
    {0x18,0x18,0x30,0x00,0x00,0x00,0x00,0x00}, // '''
    {0x0C,0x18,0x30,0x30,0x30,0x18,0x0C,0x00}, // '('
    {0x30,0x18,0x0C,0x0C,0x0C,0x18,0x30,0x00}, // ')'
    {0x00,0x66,0x3C,0xFF,0x3C,0x66,0x00,0x00}, // '*'
    {0x00,0x18,0x18,0x7E,0x18,0x18,0x00,0x00}, // '+'
    {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x30}, // ','
    {0x00,0x00,0x00,0x7E,0x00,0x00,0x00,0x00}, // '-'
    {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x00}, // '.'
    {0x06,0x0C,0x18,0x30,0x60,0xC0,0x80,0x00}, // '/'
    {0x7C,0xC6,0xCE,0xD6,0xE6,0xC6,0x7C,0x00}, // '0'
    {0x18,0x38,0x18,0x18,0x18,0x18,0x7E,0x00}, // '1'
    {0x7C,0xC6,0x06,0x1C,0x30,0x66,0xFE,0x00}, // '2'
    {0x7C,0xC6,0x06,0x3C,0x06,0xC6,0x7C,0x00}, // '3'
    {0x1C,0x3C,0x6C,0xCC,0xFE,0x0C,0x1E,0x00}, // '4'
    {0xFE,0xC0,0xFC,0x06,0x06,0xC6,0x7C,0x00}, // '5'
    {0x38,0x60,0xC0,0xFC,0xC6,0xC6,0x7C,0x00}, // '6'
    {0xFE,0xC6,0x0C,0x18,0x30,0x30,0x30,0x00}, // '7'
    {0x7C,0xC6,0xC6,0x7C,0xC6,0xC6,0x7C,0x00}, // '8'
    {0x7C,0xC6,0xC6,0x7E,0x06,0x0C,0x78,0x00}, // '9'
    {0x00,0x18,0x18,0x00,0x00,0x18,0x18,0x00}, // ':'
    {0x00,0x18,0x18,0x00,0x00,0x18,0x18,0x30}, // ';'
    {0x06,0x0C,0x18,0x30,0x18,0x0C,0x06,0x00}, // '<'
    {0x00,0x00,0x7E,0x00,0x7E,0x00,0x00,0x00}, // '='
    {0x60,0x30,0x18,0x0C,0x18,0x30,0x60,0x00}, // '>'
    {0x7C,0xC6,0x0C,0x18,0x18,0x00,0x18,0x00}, // '?'
    {0x7C,0xC6,0xDE,0xDE,0xDE,0xC0,0x78,0x00}, // '@'
    {0x38,0x6C,0xC6,0xFE,0xC6,0xC6,0xC6,0x00}, // 'A'
    {0xFC,0x66,0x66,0x7C,0x66,0x66,0xFC,0x00}, // 'B'
    {0x3C,0x66,0xC0,0xC0,0xC0,0x66,0x3C,0x00}, // 'C'
    {0xF8,0x6C,0x66,0x66,0x66,0x6C,0xF8,0x00}, // 'D'
    {0xFE,0x62,0x68,0x78,0x68,0x62,0xFE,0x00}, // 'E'
    {0xFE,0x62,0x68,0x78,0x68,0x60,0xF0,0x00}, // 'F'
    {0x3C,0x66,0xC0,0xC0,0xCE,0x66,0x3E,0x00}, // 'G'
    {0xC6,0xC6,0xC6,0xFE,0xC6,0xC6,0xC6,0x00}, // 'H'
    {0x3C,0x18,0x18,0x18,0x18,0x18,0x3C,0x00}, // 'I'
    {0x1E,0x0C,0x0C,0x0C,0xCC,0xCC,0x78,0x00}, // 'J'
    {0xE6,0x66,0x6C,0x78,0x6C,0x66,0xE6,0x00}, // 'K'
    {0xF0,0x60,0x60,0x60,0x62,0x66,0xFE,0x00}, // 'L'
    {0xC6,0xEE,0xFE,0xFE,0xD6,0xC6,0xC6,0x00}, // 'M'
    {0xC6,0xE6,0xF6,0xDE,0xCE,0xC6,0xC6,0x00}, // 'N'
    {0x7C,0xC6,0xC6,0xC6,0xC6,0xC6,0x7C,0x00}, // 'O'
    {0xFC,0x66,0x66,0x7C,0x60,0x60,0xF0,0x00}, // 'P'
    {0x7C,0xC6,0xC6,0xC6,0xD6,0xDE,0x7C,0x06}, // 'Q'
    {0xFC,0x66,0x66,0x7C,0x6C,0x66,0xE6,0x00}, // 'R'
    {0x7C,0xC6,0x60,0x38,0x0C,0xC6,0x7C,0x00}, // 'S'
    {0x7E,0x7E,0x5A,0x18,0x18,0x18,0x3C,0x00}, // 'T'
    {0xC6,0xC6,0xC6,0xC6,0xC6,0xC6,0x7C,0x00}, // 'U'
    {0xC6,0xC6,0xC6,0xC6,0xC6,0x6C,0x38,0x00}, // 'V'
    {0xC6,0xC6,0xC6,0xD6,0xFE,0xEE,0xC6,0x00}, // 'W'
    {0xC6,0xC6,0x6C,0x38,0x6C,0xC6,0xC6,0x00}, // 'X'
    {0x66,0x66,0x66,0x3C,0x18,0x18,0x3C,0x00}, // 'Y'
    {0xFE,0xC6,0x8C,0x18,0x32,0x66,0xFE,0x00}, // 'Z'
    {0x3C,0x30,0x30,0x30,0x30,0x30,0x3C,0x00}, // '['
    {0xC0,0x60,0x30,0x18,0x0C,0x06,0x02,0x00}, // '\'
    {0x3C,0x0C,0x0C,0x0C,0x0C,0x0C,0x3C,0x00}, // ']'
    {0x10,0x38,0x6C,0xC6,0x00,0x00,0x00,0x00}, // '^'
    {0x00,0x00,0x00,0x00,0x00,0x00,0xFF,0x00}  // '_'
};
} // namespace

BiosHle::BiosHle(Rtc& rtc, Cartridge& cart, K2GE& k2ge)
    : rtc_(rtc), cart_(cart), k2ge_(k2ge) {}

const u8* BiosHle::builtin_font_8x8() {
    return &kFont8x8[0][0];
}

void BiosHle::install_vectors(Bus& bus, ConsoleMode mode) {
    // Populate RAM system work area (matching NGP BIOS defaults)
    bus.write8(0x006F80, 0xFF); // Battery status (OK)
    bus.write8(0x006F82, 0x00); // Language: 0=Japanese, 1=English
    bus.write8(0x006F87, 0x01); // English default
    bus.write8(0x006F91, static_cast<u8>(mode == ConsoleMode::Color ? 0x10 : 0x00));
    bus.write8(0x006F95, static_cast<u8>(mode == ConsoleMode::Color ? 0x10 : 0x00)); // OS version/color flag

    // Fill BIOS vector region with RET (0x0E) as safety fallback
    u8* brom = bus.bios_rom();
    for (u32 i = 0; i < constants::BIOS_SIZE; ++i) brom[i] = 0x0E;

    // Populate standard NGP BIOS pointer table at 0xFFFE00..0xFFFEFF so games using
    // LD XIX, (0xFFFE00 + offset); CALL (XIX) always land on HLE syscall intercepts
    // instead of reading 0x0E0E0E0E (RET fill bytes).
    for (u32 off = 0; off < 0x100; off += 4) {
        const u32 addr = 0xFFFE00u + off;
        const u32 idx = addr - constants::BIOS_BASE;
        if (idx + 3 < constants::BIOS_SIZE) {
            brom[idx + 0] = static_cast<u8>(addr & 0xFF);
            brom[idx + 1] = static_cast<u8>((addr >> 8) & 0xFF);
            brom[idx + 2] = static_cast<u8>((addr >> 16) & 0xFF);
            brom[idx + 3] = 0x00;
        }
    }
}

void BiosHle::load_system_font(Bus& bus, u16 char_index, u8 fg_color, u8 bg_color) {
    u8* vram = k2ge_.vram();
    const u32 base_char_ram = 0x2000; // offset in VRAM corresponding to 0xA000
    (void)bus;
    for (int g = 0; g < 64; ++g) {
        const u32 tile_addr = base_char_ram + static_cast<u32>((char_index + g) * 16);
        if (tile_addr + 16 > constants::VRAM_SIZE) break;
        for (int row = 0; row < 8; ++row) {
            const u8 bits = kFont8x8[g][row];
            u16 packed = 0;
            for (int col = 0; col < 8; ++col) {
                const bool set = (bits & (0x80u >> col)) != 0;
                const u8 pix = set ? (fg_color & 3) : (bg_color & 3);
                packed |= static_cast<u16>(pix << ((7 - col) * 2));
            }
            vram[tile_addr + row * 2]     = static_cast<u8>(packed & 0xFF);
            vram[tile_addr + row * 2 + 1] = static_cast<u8>((packed >> 8) & 0xFF);
        }
    }
}

bool BiosHle::handle_call(u32 addr, Tlcs900h& cpu, Bus& bus) {
    const u32 ret_addr = bus.read32(cpu.xsp()) & 0xFFFFFFu;
    auto do_ret = [&]() {
        cpu.set_xsp((cpu.xsp() + 4) & 0xFFFFFFu);
        cpu.set_pc(ret_addr);
    };

    switch (addr) {
        case VEC_SHUTDOWN:
            CNGP_LOG_INFO("BIOS", "SHUTDOWN requested");
            do_ret();
            return true;

        case VEC_CLOCKGEARSET:
            bus.set_clock_gear(static_cast<u8>(cpu.xwa() & 0xFF));
            do_ret();
            return true;

        case VEC_RTCGET: {
            rtc_.sync_host_time();
            const u32 dst = cpu.xhl() & 0xFFFFFFu;
            bus.write8(dst + 0, rtc_.year());
            bus.write8(dst + 1, rtc_.month());
            bus.write8(dst + 2, rtc_.day());
            bus.write8(dst + 3, rtc_.hour());
            bus.write8(dst + 4, rtc_.minute());
            bus.write8(dst + 5, rtc_.second());
            bus.write8(dst + 6, rtc_.weekday());
            do_ret();
            return true;
        }

        case VEC_INTLVSET: {
            // B (high byte of BC) = priority level (0..7), C (low byte of BC) = interrupt ID
            const u8 prio = static_cast<u8>((cpu.xbc() >> 8) & 0x07);
            const u8 id   = static_cast<u8>(cpu.xbc() & 0xFF);
            apply_intlvset(bus, prio, id);
            do_ret();
            return true;
        }

        case VEC_SYSFONTSET: {
            // A (low byte of WA) = fg/bg nibble packed, DE = base character index (default 0)
            const u8 a = static_cast<u8>(cpu.xwa() & 0xFF);
            const u8 fg = (a & 0x03) ? (a & 0x03) : 1;
            const u8 bg = (a >> 4) & 0x03;
            load_system_font(bus, 0, fg, bg);
            do_ret();
            return true;
        }

        case VEC_FLASHWRITE: {
            // XHL = source RAM, XDE = dest cart offset, BC = block count (256-byte units)
            const u32 src = cpu.xhl() & 0xFFFFFFu;
            const u32 dst = cpu.xde() & 0xFFFFFFu;
            const u32 len = (cpu.xbc() & 0xFFFFu) * 256u;
            if (dst >= constants::CART_CS0_BASE) {
                std::vector<u8> tmp(len);
                for (u32 i = 0; i < len; ++i) tmp[i] = bus.read8(src + i);
                cart_.flash_write_bytes(dst - constants::CART_CS0_BASE, tmp.data(), len);
            }
            cpu.set_xwa((cpu.xwa() & 0xFFFFFF00u)); // Success
            do_ret();
            return true;
        }

        case VEC_FLASHALLERS:
            cart_.flash_erase_all();
            cpu.set_xwa((cpu.xwa() & 0xFFFFFF00u));
            do_ret();
            return true;

        case VEC_FLASHERS:
            cart_.flash_erase_sector(cpu.xde() & 0xFFFFFFu);
            cpu.set_xwa((cpu.xwa() & 0xFFFFFF00u));
            do_ret();
            return true;

        case VEC_FLASHPROTECT:
        case VEC_ALARMSET:
        case VEC_ALARM_DOWN:
            cpu.set_xwa((cpu.xwa() & 0xFFFFFF00u));
            do_ret();
            return true;

        case VEC_GEMODESET: {
            // A: 0 = NGPC color, 0x10 = NGP mono compatibility
            const bool mono = ((cpu.xwa() & 0xFF) != 0);
            k2ge_.set_mode(mono ? ConsoleMode::Monochrome : ConsoleMode::Color);
            bus.write8(0x87E2, mono ? 0x80 : 0x00);
            do_ret();
            return true;
        }

        case VEC_COMINIT:
        case VEC_COMSENDSTART:
        case VEC_COMRECIVESTART:
        case VEC_COMCREATEDATA:
        case VEC_COMGETBUF:
        case VEC_COMONRTS:
        case VEC_COMOFFRTS:
        case VEC_COMSENDSTATUS:
            // Return 1 (no link-cable transmission in progress / ready)
            cpu.set_xwa((cpu.xwa() & 0xFFFFFF00u) | 0x01u);
            do_ret();
            return true;

        case VEC_COMRECIVESTATUS:
        case VEC_COMCREATEBUFDATA:
        case VEC_COMGETBUFDATA:
            // Link cable stub: return "ready / no data"
            cpu.set_xwa((cpu.xwa() & 0xFFFFFF00u));
            do_ret();
            return true;

        default:
            if (addr >= 0xFFFE00u && addr <= 0xFFFEFFu) {
                cpu.set_xwa(cpu.xwa() & 0xFFFFFF00u);
                do_ret();
                return true;
            }
            return false;
    }
}

bool BiosHle::handle_swi(u8 num, Tlcs900h& cpu, Bus& bus) {
    // On real NGP/NGPC hardware, SWI 1 dispatches BIOS system calls based on RW3 (Bank 3, WA)
    if (num == 1) {
        const u8 fn = static_cast<u8>(cpu.bank_reg32(3, 0) & 0xFF);
        const u8 b3 = static_cast<u8>((cpu.bank_reg32(3, 1) >> 8) & 0xFF);
        const u8 c3 = static_cast<u8>(cpu.bank_reg32(3, 1) & 0xFF);
        (void)b3; (void)c3;
        switch (fn) {
            case 0x00: // VECT_SHUTDOWN
                CNGP_LOG_INFO("BIOS", "SWI 1 VECT_SHUTDOWN");
                return true;
            case 0x01: // VECT_CLOCKGEARSET
                bus.set_clock_gear(b3);
                return true;
            case 0x02: { // VECT_RTCGET
                rtc_.sync_host_time();
                const u32 dst = cpu.xhl() & 0xFFFFFFu;
                bus.write8(dst + 0, rtc_.year());
                bus.write8(dst + 1, rtc_.month());
                bus.write8(dst + 2, rtc_.day());
                bus.write8(dst + 3, rtc_.hour());
                bus.write8(dst + 4, rtc_.minute());
                bus.write8(dst + 5, rtc_.second());
                bus.write8(dst + 6, rtc_.weekday());
                return true;
            }
            case 0x04: { // VECT_INTLVSET
                apply_intlvset(bus, b3 & 0x07, c3);
                return true;
            }
            case 0x05: { // VECT_SYSFONTSET
                const u8 a = static_cast<u8>(cpu.xwa() & 0xFF);
                const u8 fg = (a & 0x03) ? (a & 0x03) : 1;
                const u8 bg = (a >> 4) & 0x03;
                load_system_font(bus, 0, fg, bg);
                return true;
            }
            case 0x06: { // VECT_FLASHWRITE
                const u32 src = cpu.xhl() & 0xFFFFFFu;
                const u32 dst = cpu.xde() & 0xFFFFFFu;
                const u32 len = (cpu.xbc() & 0xFFFFu) * 256u;
                if (dst >= constants::CART_CS0_BASE) {
                    std::vector<u8> tmp(len);
                    for (u32 i = 0; i < len; ++i) tmp[i] = bus.read8(src + i);
                    cart_.flash_write_bytes(dst - constants::CART_CS0_BASE, tmp.data(), len);
                }
                cpu.set_xwa((cpu.xwa() & 0xFFFFFF00u));
                return true;
            }
            case 0x07: // VECT_FLASHALLERS
                cart_.flash_erase_all();
                cpu.set_xwa((cpu.xwa() & 0xFFFFFF00u));
                return true;
            case 0x08: { // VECT_FLASHERS: RB3=chip (0/1), RC3=64KB block index
                // Never allow erasing sector 0 via bogus/uninitialized SWI 1 parameters
                // (erasing offset 0..0xFFFF wipes the cartridge header and boot code).
                const u32 block_offset = static_cast<u32>(c3) * 0x10000u;
                if (b3 == 0 && c3 != 0 && block_offset < cart_.size()) {
                    cart_.flash_erase_sector(block_offset);
                    cpu.set_xwa((cpu.xwa() & 0xFFFFFF00u));
                } else {
                    cpu.set_xwa((cpu.xwa() & 0xFFFFFF00u) | 0xFFu);
                }
                return true;
            }
            case 0x0C: { // VECT_GEMODESET
                const bool mono = ((cpu.xwa() & 0xFF) != 0);
                k2ge_.set_mode(mono ? ConsoleMode::Monochrome : ConsoleMode::Color);
                bus.write8(0x87E2, mono ? 0x80 : 0x00);
                return true;
            }
            default:
                cpu.set_xwa((cpu.xwa() & 0xFFFFFF00u));
                return true;
        }
    }
    return false;
}

} // namespace cipherngp
