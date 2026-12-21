#pragma once

#include "types.hpp"

namespace cipherngp {

class InterruptController;
class Bus;

class Timers {
public:
    void reset();
    bool any_running() const { return (trun_ & 0x0Fu) != 0; }
    void step(int cycles, InterruptController& ints);
    void pulse_hblank(InterruptController& ints);

    // 8-bit timer registers mapped at 0x0020 - 0x0028
    u8 read_reg(u8 offset) const;
    void write_reg(u8 offset, u8 value);

    // Watchdog timer register at 0x006E / 0x006F
    u8 read_watchdog(u8 offset) const;
    void write_watchdog(u8 offset, u8 value);

    // MicroDMA channels (0-3)
    void set_dma_src(int ch, u32 addr);
    void set_dma_dst(int ch, u32 addr);
    void set_dma_count(int ch, u16 count);
    void set_dma_mode(int ch, u8 mode);
    bool trigger_dma(int ch, Bus& bus, InterruptController& ints);

    void serialize(std::vector<u8>& out) const;
    bool deserialize(const u8*& ptr, const u8* end);

private:
    struct Timer8 {
        u8 counter = 0;
        u8 compare = 0;
        u8 mode    = 0;
        int accum  = 0;
    };

    struct DmaChannel {
        u32 src   = 0;
        u32 dst   = 0;
        u16 count = 0;
        u8  mode  = 0; // bits 1-0: size (0=byte, 1=word, 2=long), bits 4-2: dir/mode
    };

    void tick_timer(int idx, int amount, InterruptController& ints);

    std::array<Timer8, 4> t_{};
    u8 trun_     = 0; // 0x0020: run control (bits 0-3 = T0-T3, bit 7 = prescaler)
    u8 t01mod_   = 0; // 0x0024
    u8 tffcr_    = 0; // 0x0025
    u8 t23mod_   = 0; // 0x0028
    u8 wdmod_    = 0x80; // 0x006E
    u8 wdcr_     = 0; // 0x006F

    std::array<DmaChannel, 4> dma_{};
};

} // namespace cipherngp
