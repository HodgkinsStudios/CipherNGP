#pragma once

#include "types.hpp"

namespace cipherngp {

// TLCS-900/H interrupt sources on Neo Geo Pocket (TMP95C061)
enum class IntSource : u8 {
    SWI3     = 0,
    SWI4     = 1,
    SWI5     = 2,
    SWI6     = 3,
    RTC      = 4,   // 0x20: RTC Alarm
    VBlank   = 5,   // 0x24: K2GE VBlank (INT4)
    Z80Int   = 6,   // 0x28: Z80 -> TLCS-900/H (INT5)
    Timer0   = 7,   // 0x2C: INTT0 (HBlank clock!)
    Timer1   = 8,   // 0x30: INTT1
    Timer2   = 9,   // 0x34: INTT2
    Timer3   = 10,  // 0x38: INTT3
    SerialTx = 11,  // 0x3C: INTTX0
    SerialRx = 12,  // 0x40: INTRX0
    DMA0     = 13,  // 0x44: INTTC0
    DMA1     = 14,  // 0x48: INTTC1
    DMA2     = 15,  // 0x4C: INTTC2
    DMA3     = 16,  // 0x50: INTTC3
    Count    = 17
};

class InterruptController {
public:
    void reset();

    // Priority & request registers (0x0070 - 0x007A)
    u8 read_reg(u8 offset) const;
    void write_reg(u8 offset, u8 value);

    void request(IntSource src);
    void clear(IntSource src);
    bool is_pending(IntSource src) const;

    // Returns vector address (0xFFFF00 + vec) and priority if an interrupt
    // is pending with priority > current_iff (and priority > 0)
    struct PendingInt {
        IntSource source;
        u8 priority;
        u8 vector_offset; // offset in vector table at 0xFFFF00 (or RAM vector at 0x006FB8)
    };
    bool peek_highest(u8 current_iff, PendingInt& out) const;

    // MicroDMA start vector registers (0x007C - 0x007F)
    u8 dma_start_vector(int ch) const { return dma_vec_[ch & 3]; }

    void serialize(std::vector<u8>& out) const;
    bool deserialize(const u8*& ptr, const u8* end);

private:
    u8 priority_for(IntSource src) const;
    static u8 vector_offset_for(IntSource src);

    // INTE0AD, INTE45, INTE67, INTET01, INTET23, INTET45, INTET67, INTES0, INTES1, INTETC01, INTETC23
    std::array<u8, 12> inte_{};
    std::array<u8, 4> dma_vec_{};
    u32 pending_mask_ = 0;
};

} // namespace cipherngp
