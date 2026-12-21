#include "bus.hpp"
#include "cartridge.hpp"
#include "k2ge.hpp"
#include "apu.hpp"
#include "timers.hpp"
#include "interrupts.hpp"
#include "input.hpp"
#include "rtc.hpp"
#include "z80.hpp"
#include "logger.hpp"

#include <fstream>
#include <algorithm>
#include <cstring>

namespace cipherngp {

Bus::Bus(Cartridge& cart, K2GE& k2ge, Apu& apu, Timers& timers,
         InterruptController& ints, Input& input, Rtc& rtc, Z80& z80)
    : cart_(cart), k2ge_(k2ge), apu_(apu), timers_(timers),
      ints_(ints), input_(input), rtc_(rtc), z80_(z80) {}

void Bus::reset() {
    main_ram_.fill(0);
    z80_ram_.fill(0);
    sfr_.fill(0);
    z80_enabled_ = false;
    z80_comm_ = 0;
    clock_gear_ = 0;
}

bool Bus::load_bios_from_file(const std::string& path) {
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs) {
        CNGP_LOG_WARN("Bus", "Could not open BIOS file: %s (using HLE BIOS)", path.c_str());
        return false;
    }
    const auto sz = ifs.tellg();
    if (sz != static_cast<std::streamsize>(constants::BIOS_SIZE)) {
        CNGP_LOG_WARN("Bus", "Unexpected BIOS size %lld (expected %u). Using HLE BIOS.",
                      static_cast<long long>(sz), constants::BIOS_SIZE);
        return false;
    }
    ifs.seekg(0, std::ios::beg);
    if (!ifs.read(reinterpret_cast<char*>(bios_.data()), sz)) {
        return false;
    }
    has_real_bios_ = true;
    CNGP_LOG_INFO("Bus", "Loaded real NGP BIOS: %s", path.c_str());
    return true;
}

u8 Bus::read8(u32 addr) const {
    addr &= 0xFFFFFFu;

    // Hot path 1: 0x200000 - 0x3FFFFF: Cartridge CS0 (first 2 MB)
    if (__builtin_expect(addr >= constants::CART_CS0_BASE &&
        addr < constants::CART_CS0_BASE + constants::CART_CS0_SIZE, 1)) {
        const u32 off = addr - constants::CART_CS0_BASE;
        return __builtin_expect(cart_.can_fast_read(), 1) ? cart_.fast_read8(off) : cart_.read8(off);
    }

    // Hot path 2: 0x004000 - 0x006FFF: Main Work RAM (12 KB)
    if (__builtin_expect(addr >= constants::MAIN_RAM_BASE &&
        addr < constants::MAIN_RAM_BASE + constants::MAIN_RAM_SIZE, 1)) {
        return main_ram_[addr - constants::MAIN_RAM_BASE];
    }

    // Hot path 3: 0x008000 - 0x00BFFF: K2GE VRAM & Registers (16 KB)
    if (addr >= constants::VRAM_BASE &&
        addr < constants::VRAM_BASE + constants::VRAM_SIZE) {
        return k2ge_.read8(addr - constants::VRAM_BASE);
    }

    // 0x000000 - 0x0000FF: Internal SFR / I/O
    if (addr < 0x000100u) {
        const u8 reg = static_cast<u8>(addr);
        if (reg >= 0x20 && reg <= 0x28) return timers_.read_reg(reg);
        if (reg == 0x6E || reg == 0x6F) return timers_.read_watchdog(reg);
        if (reg >= 0x70 && reg <= 0x7F) return ints_.read_reg(reg);
        if (reg >= 0x90 && reg <= 0x97) return rtc_.read(reg - 0x90);
        if (reg == 0xB0) return input_.read_reg();
        if (reg == 0xB1) return input_.read_status();
        if (reg == 0xB8) return z80_enabled_ ? 0x55 : 0xAA;
        if (reg == 0xB9) return z80_enabled_ ? 0x55 : 0xAA;
        if (reg == 0xBC || reg == 0xBD) return z80_comm_;
        if (reg == 0x80) return clock_gear_;
        return sfr_[reg];
    }

    // 0x007000 - 0x007FFF: Z80 Shared RAM (4 KB)
    if (addr >= constants::Z80_RAM_BASE &&
        addr < constants::Z80_RAM_BASE + constants::Z80_RAM_SIZE) {
        return z80_ram_[addr - constants::Z80_RAM_BASE];
    }

    // 0x800000 - 0x9FFFFF: Cartridge CS1 (upper 2 MB)
    if (addr >= constants::CART_CS1_BASE &&
        addr < constants::CART_CS1_BASE + constants::CART_CS1_SIZE) {
        const u32 off = (addr - constants::CART_CS1_BASE) + constants::CART_CS0_SIZE;
        return cart_.can_fast_read() ? cart_.fast_read8(off) : cart_.read8(off);
    }

    // 0xFF0000 - 0xFFFFFF: BIOS ROM (64 KB)
    if (addr >= constants::BIOS_BASE) {
        return bios_[addr - constants::BIOS_BASE];
    }

    return 0xFF;
}

void Bus::write8(u32 addr, u8 value) {
    addr &= 0xFFFFFFu;

    // 0x000000 - 0x0000FF: Internal SFR / I/O
    if (addr < 0x000100u) {
        const u8 reg = static_cast<u8>(addr);
        sfr_[reg] = value;

        if (reg >= 0x20 && reg <= 0x28) {
            timers_.write_reg(reg, value);
            return;
        }
        if (reg == 0x6E || reg == 0x6F) {
            timers_.write_watchdog(reg, value);
            return;
        }
        if (reg >= 0x70 && reg <= 0x7F) {
            ints_.write_reg(reg, value);
            return;
        }
        if (reg == 0x80) {
            clock_gear_ = value & 0x07;
            return;
        }
        if (reg >= 0x90 && reg <= 0x97) {
            rtc_.write(reg - 0x90, value);
            return;
        }
        if (reg == 0xA0) {
            apu_.write_right(value);
            return;
        }
        if (reg == 0xA1) {
            apu_.write_left(value);
            return;
        }
        if (reg == 0xA2) {
            apu_.write_dac_right(value);
            return;
        }
        if (reg == 0xA3) {
            apu_.write_dac_left(value);
            return;
        }
        if (reg == 0xB8) {
            // Enable Z80 sound CPU
            if (value == 0x55) {
                z80_enabled_ = true;
                z80_.reset();
            } else if (value == 0xAA) {
                z80_enabled_ = false;
            }
            return;
        }
        if (reg == 0xB9) {
            // Sound chip power / reset
            if (value == 0x55) {
                z80_enabled_ = true;
            } else if (value == 0xAA) {
                z80_enabled_ = false;
                apu_.reset();
            }
            return;
        }
        if (reg == 0xBA) {
            // TLCS-900/H -> Z80 NMI trigger
            if (z80_enabled_) z80_.trigger_nmi();
            return;
        }
        if (reg == 0xBC || reg == 0xBD) {
            z80_comm_ = value;
            return;
        }
        return;
    }

    // Main Work RAM
    if (addr >= constants::MAIN_RAM_BASE &&
        addr < constants::MAIN_RAM_BASE + constants::MAIN_RAM_SIZE) {
        main_ram_[addr - constants::MAIN_RAM_BASE] = value;
        return;
    }

    // Z80 Shared RAM
    if (addr >= constants::Z80_RAM_BASE &&
        addr < constants::Z80_RAM_BASE + constants::Z80_RAM_SIZE) {
        z80_ram_[addr - constants::Z80_RAM_BASE] = value;
        return;
    }

    // K2GE VRAM & Registers
    if (addr >= constants::VRAM_BASE &&
        addr < constants::VRAM_BASE + constants::VRAM_SIZE) {
        k2ge_.write8(addr - constants::VRAM_BASE, value);
        return;
    }

    // Cartridge CS0 (Flash command writes)
    if (addr >= constants::CART_CS0_BASE &&
        addr < constants::CART_CS0_BASE + constants::CART_CS0_SIZE) {
        cart_.write8(addr - constants::CART_CS0_BASE, value);
        return;
    }

    // Cartridge CS1
    if (addr >= constants::CART_CS1_BASE &&
        addr < constants::CART_CS1_BASE + constants::CART_CS1_SIZE) {
        cart_.write8((addr - constants::CART_CS1_BASE) + constants::CART_CS0_SIZE, value);
        return;
    }
}

u16 Bus::read16(u32 addr) const {
    addr &= 0xFFFFFFu;
    if (__builtin_expect(addr >= constants::CART_CS0_BASE &&
        addr < constants::CART_CS0_BASE + constants::CART_CS0_SIZE - 1u &&
        cart_.can_fast_read(), 1)) {
        const u32 off = (addr - constants::CART_CS0_BASE) & cart_.rom_mask();
        const u8* p = cart_.rom_ptr();
        if (__builtin_expect((off + 1u) <= cart_.rom_mask(), 1)) {
            u16 v;
            std::memcpy(&v, p + off, 2);
            return v;
        }
    }
    if (__builtin_expect(addr >= constants::MAIN_RAM_BASE &&
        addr < constants::MAIN_RAM_BASE + constants::MAIN_RAM_SIZE - 1u, 1)) {
        u16 v;
        std::memcpy(&v, &main_ram_[addr - constants::MAIN_RAM_BASE], 2);
        return v;
    }
    const u16 lo = read8(addr);
    const u16 hi = read8(addr + 1);
    return static_cast<u16>(lo | (hi << 8));
}

u32 Bus::read32(u32 addr) const {
    addr &= 0xFFFFFFu;
    if (__builtin_expect(addr >= constants::CART_CS0_BASE &&
        addr < constants::CART_CS0_BASE + constants::CART_CS0_SIZE - 3u &&
        cart_.can_fast_read(), 1)) {
        const u32 off = (addr - constants::CART_CS0_BASE) & cart_.rom_mask();
        const u8* p = cart_.rom_ptr();
        if (__builtin_expect((off + 3u) <= cart_.rom_mask(), 1)) {
            u32 v;
            std::memcpy(&v, p + off, 4);
            return v;
        }
    }
    if (__builtin_expect(addr >= constants::MAIN_RAM_BASE &&
        addr < constants::MAIN_RAM_BASE + constants::MAIN_RAM_SIZE - 3u, 1)) {
        u32 v;
        std::memcpy(&v, &main_ram_[addr - constants::MAIN_RAM_BASE], 4);
        return v;
    }
    const u32 lo = read16(addr);
    const u32 hi = read16(addr + 2);
    return lo | (hi << 16);
}

void Bus::write16(u32 addr, u16 value) {
    addr &= 0xFFFFFFu;
    if (__builtin_expect(addr >= constants::MAIN_RAM_BASE &&
        addr < constants::MAIN_RAM_BASE + constants::MAIN_RAM_SIZE - 1u, 1)) {
        std::memcpy(&main_ram_[addr - constants::MAIN_RAM_BASE], &value, 2);
        return;
    }
    write8(addr, static_cast<u8>(value & 0xFF));
    write8(addr + 1, static_cast<u8>((value >> 8) & 0xFF));
}

void Bus::write32(u32 addr, u32 value) {
    addr &= 0xFFFFFFu;
    if (__builtin_expect(addr >= constants::MAIN_RAM_BASE &&
        addr < constants::MAIN_RAM_BASE + constants::MAIN_RAM_SIZE - 3u, 1)) {
        std::memcpy(&main_ram_[addr - constants::MAIN_RAM_BASE], &value, 4);
        return;
    }
    write16(addr, static_cast<u16>(value & 0xFFFF));
    write16(addr + 2, static_cast<u16>((value >> 16) & 0xFFFF));
}

u8 Bus::z80_read8(u16 addr) const {
    if (addr < 0x1000) {
        return z80_ram_[addr];
    }
    if (addr == 0x8000) {
        return z80_comm_;
    }
    return 0xFF;
}

void Bus::z80_write8(u16 addr, u8 value) {
    if (addr < 0x1000) {
        z80_ram_[addr] = value;
        return;
    }
    if (addr == 0x4000) {
        apu_.write_right(value);
        return;
    }
    if (addr == 0x4001) {
        apu_.write_left(value);
        return;
    }
    if (addr == 0x8000) {
        z80_comm_ = value;
        return;
    }
    if (addr == 0xC000) {
        // Z80 -> TLCS-900/H interrupt request (INT5)
        ints_.request(IntSource::Z80Int);
        return;
    }
}

void Bus::serialize(std::vector<u8>& out) const {
    out.insert(out.end(), main_ram_.begin(), main_ram_.end());
    out.insert(out.end(), z80_ram_.begin(), z80_ram_.end());
    out.insert(out.end(), sfr_.begin(), sfr_.end());
    out.push_back(z80_enabled_ ? 1 : 0);
    out.push_back(z80_comm_);
    out.push_back(clock_gear_);
}

bool Bus::deserialize(const u8*& ptr, const u8* end) {
    const std::size_t need = main_ram_.size() + z80_ram_.size() + sfr_.size() + 3;
    if (static_cast<std::size_t>(end - ptr) < need) return false;
    std::copy(ptr, ptr + main_ram_.size(), main_ram_.begin());
    ptr += main_ram_.size();
    std::copy(ptr, ptr + z80_ram_.size(), z80_ram_.begin());
    ptr += z80_ram_.size();
    std::copy(ptr, ptr + sfr_.size(), sfr_.begin());
    ptr += sfr_.size();
    z80_enabled_ = (*ptr++ != 0);
    z80_comm_ = *ptr++;
    clock_gear_ = *ptr++;
    return true;
}

} // namespace cipherngp
