#include "timers.hpp"
#include "interrupts.hpp"
#include "bus.hpp"

namespace cipherngp {

void Timers::reset() {
    t_.fill(Timer8{});
    trun_ = 0;
    t01mod_ = 0;
    tffcr_ = 0;
    t23mod_ = 0;
    wdmod_ = 0x80;
    wdcr_ = 0;
    dma_.fill(DmaChannel{});
}

u8 Timers::read_reg(u8 offset) const {
    switch (offset) {
        case 0x20: return trun_;
        case 0x22: return t_[0].compare;
        case 0x23: return t_[1].compare;
        case 0x24: return t01mod_;
        case 0x25: return tffcr_;
        case 0x26: return t_[2].compare;
        case 0x27: return t_[3].compare;
        case 0x28: return t23mod_;
        default:   return 0;
    }
}

void Timers::write_reg(u8 offset, u8 value) {
    switch (offset) {
        case 0x20:
            trun_ = value;
            if ((value & 0x01) == 0) t_[0].counter = 0;
            if ((value & 0x02) == 0) t_[1].counter = 0;
            if ((value & 0x04) == 0) t_[2].counter = 0;
            if ((value & 0x08) == 0) t_[3].counter = 0;
            break;
        case 0x22: t_[0].compare = value; break;
        case 0x23: t_[1].compare = value; break;
        case 0x24: t01mod_ = value; break;
        case 0x25: tffcr_ = value; break;
        case 0x26: t_[2].compare = value; break;
        case 0x27: t_[3].compare = value; break;
        case 0x28: t23mod_ = value; break;
        default: break;
    }
}

u8 Timers::read_watchdog(u8 offset) const {
    return (offset == 0x6E) ? wdmod_ : wdcr_;
}

void Timers::write_watchdog(u8 offset, u8 value) {
    if (offset == 0x6E) {
        wdmod_ = value;
    } else if (offset == 0x6F) {
        wdcr_ = value;
        if (value == 0xB1) {
            wdmod_ &= static_cast<u8>(~0x80); // Disable watchdog
        }
    }
}

void Timers::tick_timer(int idx, int amount, InterruptController& ints) {
    if ((trun_ & (1u << idx)) == 0) return;
    Timer8& tm = t_[idx];
    if (tm.compare == 0) {
        tm.counter = static_cast<u8>(tm.counter + amount);
        return;
    }
    const int rem = static_cast<int>(tm.compare) - static_cast<int>(tm.counter);
    if (rem > 0 && amount < rem) {
        tm.counter = static_cast<u8>(tm.counter + amount);
        return;
    }
    for (int i = 0; i < amount; ++i) {
        tm.counter = static_cast<u8>(tm.counter + 1);
        if (tm.counter == tm.compare) {
            tm.counter = 0;
            switch (idx) {
                case 0:
                    ints.request(IntSource::Timer0);
                    if ((t01mod_ & 0x0C) == 0 && (trun_ & 0x02)) tick_timer(1, 1, ints);
                    break;
                case 1:
                    ints.request(IntSource::Timer1);
                    break;
                case 2:
                    ints.request(IntSource::Timer2);
                    if ((t23mod_ & 0x0C) == 0 && (trun_ & 0x08)) tick_timer(3, 1, ints);
                    break;
                case 3:
                    ints.request(IntSource::Timer3);
                    break;
            }
        }
    }
}

void Timers::pulse_hblank(InterruptController& ints) {
    // On NGP, TI0 (Timer 0 external input) is connected to K2GE HBlank
    if ((trun_ & 0x01) && (t01mod_ & 0x03) == 0x00) {
        tick_timer(0, 1, ints);
    }
}

void Timers::step(int cycles, InterruptController& ints) {
    const u8 run = trun_ & 0x0Fu;
    if (run == 0) return;

    static constexpr int kShift[4] = {0, 3, 5, 7}; // -, /8, /32, /128
    static constexpr int kMask[4]  = {0, 7, 31, 127};

    const u8 sels[4] = {
        static_cast<u8>(t01mod_ & 0x03),
        static_cast<u8>((t01mod_ >> 2) & 0x03),
        static_cast<u8>(t23mod_ & 0x03),
        static_cast<u8>((t23mod_ >> 2) & 0x03)
    };

    for (int i = 0; i < 4; ++i) {
        if ((run & (1u << i)) == 0) continue;
        const u8 sel = sels[i];
        if (sel == 0) continue; // external or cascade
        const int sh = kShift[sel];
        Timer8& tm = t_[i];
        tm.accum += cycles;
        const int ticks = tm.accum >> sh;
        if (ticks > 0) {
            tm.accum &= kMask[sel];
            tick_timer(i, ticks, ints);
        }
    }
}

void Timers::set_dma_src(int ch, u32 addr) {
    dma_[ch & 3].src = addr & 0xFFFFFFu;
}

void Timers::set_dma_dst(int ch, u32 addr) {
    dma_[ch & 3].dst = addr & 0xFFFFFFu;
}

void Timers::set_dma_count(int ch, u16 count) {
    dma_[ch & 3].count = count;
}

void Timers::set_dma_mode(int ch, u8 mode) {
    dma_[ch & 3].mode = mode;
}

bool Timers::trigger_dma(int ch, Bus& bus, InterruptController& ints) {
    DmaChannel& d = dma_[ch & 3];
    if (d.count == 0) return false;

    const u8 size_code = d.mode & 0x03;
    const u8 transfer_mode = (d.mode >> 2) & 0x07;
    const u32 step_sz = (size_code == 2) ? 4u : (size_code == 1 ? 2u : 1u);

    auto do_xfer = [&](u32 src, u32 dst) {
        if (size_code == 2) {
            bus.write32(dst, bus.read32(src));
        } else if (size_code == 1) {
            bus.write16(dst, bus.read16(src));
        } else {
            bus.write8(dst, bus.read8(src));
        }
    };

    do_xfer(d.src, d.dst);

    // Update src/dst based on MicroDMA mode
    switch (transfer_mode) {
        case 0: d.dst += step_sz; break; // dst++
        case 1: d.dst -= step_sz; break; // dst--
        case 2: d.src += step_sz; break; // src++
        case 3: d.src -= step_sz; break; // src--
        case 4: break;                   // fixed
        default: d.src += step_sz; break;
    }

    d.count = static_cast<u16>(d.count - 1);
    if (d.count == 0) {
        static constexpr IntSource kDmaInts[4] = {
            IntSource::DMA0, IntSource::DMA1, IntSource::DMA2, IntSource::DMA3
        };
        ints.request(kDmaInts[ch & 3]);
    }
    return true;
}

void Timers::serialize(std::vector<u8>& out) const {
    for (const auto& tm : t_) {
        out.push_back(tm.counter);
        out.push_back(tm.compare);
        out.push_back(tm.mode);
        for (int i = 0; i < 4; ++i) out.push_back(static_cast<u8>((tm.accum >> (i * 8)) & 0xFF));
    }
    out.push_back(trun_);
    out.push_back(t01mod_);
    out.push_back(tffcr_);
    out.push_back(t23mod_);
    out.push_back(wdmod_);
    out.push_back(wdcr_);
    for (const auto& d : dma_) {
        for (int i = 0; i < 4; ++i) out.push_back(static_cast<u8>((d.src >> (i * 8)) & 0xFF));
        for (int i = 0; i < 4; ++i) out.push_back(static_cast<u8>((d.dst >> (i * 8)) & 0xFF));
        out.push_back(static_cast<u8>(d.count & 0xFF));
        out.push_back(static_cast<u8>((d.count >> 8) & 0xFF));
        out.push_back(d.mode);
    }
}

bool Timers::deserialize(const u8*& ptr, const u8* end) {
    const std::size_t need = 4 * 7 + 6 + 4 * 11;
    if (static_cast<std::size_t>(end - ptr) < need) return false;
    for (auto& tm : t_) {
        tm.counter = *ptr++;
        tm.compare = *ptr++;
        tm.mode = *ptr++;
        tm.accum = 0;
        for (int i = 0; i < 4; ++i) tm.accum |= static_cast<int>(*ptr++) << (i * 8);
    }
    trun_ = *ptr++;
    t01mod_ = *ptr++;
    tffcr_ = *ptr++;
    t23mod_ = *ptr++;
    wdmod_ = *ptr++;
    wdcr_ = *ptr++;
    for (auto& d : dma_) {
        d.src = 0;
        for (int i = 0; i < 4; ++i) d.src |= static_cast<u32>(*ptr++) << (i * 8);
        d.dst = 0;
        for (int i = 0; i < 4; ++i) d.dst |= static_cast<u32>(*ptr++) << (i * 8);
        d.count = static_cast<u16>(ptr[0] | (ptr[1] << 8));
        ptr += 2;
        d.mode = *ptr++;
    }
    return true;
}

} // namespace cipherngp
