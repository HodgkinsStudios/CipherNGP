#include "interrupts.hpp"

namespace cipherngp {

void InterruptController::reset() {
    inte_.fill(0);
    dma_vec_.fill(0);
    pending_mask_ = 0;
    // Default VBlank interrupt enabled at level 4
    inte_[1] = 0x04;
}

u8 InterruptController::read_reg(u8 offset) const {
    if (offset >= 0x70 && offset <= 0x7B) {
        return inte_[offset - 0x70];
    }
    if (offset >= 0x7C && offset <= 0x7F) {
        return dma_vec_[offset - 0x7C];
    }
    return 0;
}

void InterruptController::write_reg(u8 offset, u8 value) {
    if (offset >= 0x70 && offset <= 0x7B) {
        const u8 idx = static_cast<u8>(offset - 0x70);
        // Writing 0 to bit 3 / bit 7 clears the corresponding pending flag in TMP95C061
        inte_[idx] = value;
        // Map INTE registers to clear pending bits when flag bit (bit 3 or bit 7) is written as 0
        if ((value & 0x08) == 0) {
            switch (idx) {
                case 0: clear(IntSource::RTC); break;
                case 1: clear(IntSource::VBlank); break;
                case 3: clear(IntSource::Timer0); break;
                case 4: clear(IntSource::Timer2); break;
                case 8: clear(IntSource::SerialRx); break;
                case 10: clear(IntSource::DMA0); break;
                case 11: clear(IntSource::DMA2); break;
                default: break;
            }
        }
        if ((value & 0x80) == 0) {
            switch (idx) {
                case 1: clear(IntSource::Z80Int); break;
                case 3: clear(IntSource::Timer1); break;
                case 4: clear(IntSource::Timer3); break;
                case 8: clear(IntSource::SerialTx); break;
                case 10: clear(IntSource::DMA1); break;
                case 11: clear(IntSource::DMA3); break;
                default: break;
            }
        }
        return;
    }
    if (offset >= 0x7C && offset <= 0x7F) {
        dma_vec_[offset - 0x7C] = value & 0x1F;
    }
}

void InterruptController::request(IntSource src) {
    const u8 idx = static_cast<u8>(src);
    if (idx >= static_cast<u8>(IntSource::Count)) return;
    pending_mask_ |= (1u << idx);

    // Mirror pending bit into INTE register bit 3 / bit 7
    switch (src) {
        case IntSource::RTC:      inte_[0] |= 0x08; break;
        case IntSource::VBlank:   inte_[1] |= 0x08; break;
        case IntSource::Z80Int:   inte_[1] |= 0x80; break;
        case IntSource::Timer0:   inte_[3] |= 0x08; break;
        case IntSource::Timer1:   inte_[3] |= 0x80; break;
        case IntSource::Timer2:   inte_[4] |= 0x08; break;
        case IntSource::Timer3:   inte_[4] |= 0x80; break;
        case IntSource::SerialRx: inte_[8] |= 0x08; break;
        case IntSource::SerialTx: inte_[8] |= 0x80; break;
        case IntSource::DMA0:     inte_[10] |= 0x08; break;
        case IntSource::DMA1:     inte_[10] |= 0x80; break;
        case IntSource::DMA2:     inte_[11] |= 0x08; break;
        case IntSource::DMA3:     inte_[11] |= 0x80; break;
        default: break;
    }
}

void InterruptController::clear(IntSource src) {
    const u8 idx = static_cast<u8>(src);
    if (idx >= static_cast<u8>(IntSource::Count)) return;
    pending_mask_ &= ~(1u << idx);
    switch (src) {
        case IntSource::RTC:      inte_[0]  &= static_cast<u8>(~0x08); break;
        case IntSource::VBlank:   inte_[1]  &= static_cast<u8>(~0x08); break;
        case IntSource::Z80Int:   inte_[1]  &= static_cast<u8>(~0x80); break;
        case IntSource::Timer0:   inte_[3]  &= static_cast<u8>(~0x08); break;
        case IntSource::Timer1:   inte_[3]  &= static_cast<u8>(~0x80); break;
        case IntSource::Timer2:   inte_[4]  &= static_cast<u8>(~0x08); break;
        case IntSource::Timer3:   inte_[4]  &= static_cast<u8>(~0x80); break;
        case IntSource::SerialRx: inte_[8]  &= static_cast<u8>(~0x08); break;
        case IntSource::SerialTx: inte_[8]  &= static_cast<u8>(~0x80); break;
        case IntSource::DMA0:     inte_[10] &= static_cast<u8>(~0x08); break;
        case IntSource::DMA1:     inte_[10] &= static_cast<u8>(~0x80); break;
        case IntSource::DMA2:     inte_[11] &= static_cast<u8>(~0x08); break;
        case IntSource::DMA3:     inte_[11] &= static_cast<u8>(~0x80); break;
        default: break;
    }
}

bool InterruptController::is_pending(IntSource src) const {
    const u8 idx = static_cast<u8>(src);
    if (idx >= static_cast<u8>(IntSource::Count)) return false;
    return (pending_mask_ & (1u << idx)) != 0;
}

u8 InterruptController::priority_for(IntSource src) const {
    switch (src) {
        case IntSource::RTC:      return inte_[0] & 0x07;
        case IntSource::VBlank:   return inte_[1] & 0x07;
        case IntSource::Z80Int:   return (inte_[1] >> 4) & 0x07;
        case IntSource::Timer0:   return inte_[3] & 0x07;
        case IntSource::Timer1:   return (inte_[3] >> 4) & 0x07;
        case IntSource::Timer2:   return inte_[4] & 0x07;
        case IntSource::Timer3:   return (inte_[4] >> 4) & 0x07;
        case IntSource::SerialRx: return inte_[8] & 0x07;
        case IntSource::SerialTx: return (inte_[8] >> 4) & 0x07;
        case IntSource::DMA0:     return inte_[10] & 0x07;
        case IntSource::DMA1:     return (inte_[10] >> 4) & 0x07;
        case IntSource::DMA2:     return inte_[11] & 0x07;
        case IntSource::DMA3:     return (inte_[11] >> 4) & 0x07;
        default: return 7;
    }
}

u8 InterruptController::vector_offset_for(IntSource src) {
    // Standard NGP/NGPC RAM vector table relative to 0x006FB8:
    //   +0x00 SWI3, +0x04 SWI4, +0x08 SWI5, +0x0C SWI6
    //   +0x10 RTC (INT0), +0x14 VBlank (INT4), +0x18 Z80 (INT5)
    //   +0x20 Timer0, +0x24 Timer1, +0x28 Timer2, +0x2C Timer3
    //   +0x30 SerialTx, +0x34 SerialRx
    //   +0x38 DMA0, +0x3C DMA1, +0x40 DMA2, +0x44 DMA3
    switch (src) {
        case IntSource::SWI3:     return 0x00;
        case IntSource::SWI4:     return 0x04;
        case IntSource::SWI5:     return 0x08;
        case IntSource::SWI6:     return 0x0C;
        case IntSource::RTC:      return 0x10;
        case IntSource::VBlank:   return 0x14;
        case IntSource::Z80Int:   return 0x18;
        case IntSource::Timer0:   return 0x20;
        case IntSource::Timer1:   return 0x24;
        case IntSource::Timer2:   return 0x28;
        case IntSource::Timer3:   return 0x2C;
        case IntSource::SerialTx: return 0x30;
        case IntSource::SerialRx: return 0x34;
        case IntSource::DMA0:     return 0x38;
        case IntSource::DMA1:     return 0x3C;
        case IntSource::DMA2:     return 0x40;
        case IntSource::DMA3:     return 0x44;
        default: return 0x00;
    }
}

bool InterruptController::peek_highest(u8 current_iff, PendingInt& out) const {
    if (pending_mask_ == 0) return false;
    bool found = false;
    u8 best_prio = 0;
    IntSource best_src = IntSource::RTC;

    for (u8 i = static_cast<u8>(IntSource::RTC); i < static_cast<u8>(IntSource::Count); ++i) {
        if ((pending_mask_ & (1u << i)) == 0) continue;
        const IntSource src = static_cast<IntSource>(i);
        const u8 prio = priority_for(src);
        if (prio == 0) continue;
        // Interrupt accepted when priority >= current_iff (and level 7 is non-maskable)
        if (prio >= current_iff && prio >= best_prio) {
            best_prio = prio;
            best_src = src;
            found = true;
        }
    }

    if (found) {
        out.source = best_src;
        out.priority = best_prio;
        out.vector_offset = vector_offset_for(best_src);
    }
    return found;
}

void InterruptController::serialize(std::vector<u8>& out) const {
    out.insert(out.end(), inte_.begin(), inte_.end());
    out.insert(out.end(), dma_vec_.begin(), dma_vec_.end());
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<u8>((pending_mask_ >> (i * 8)) & 0xFF));
}

bool InterruptController::deserialize(const u8*& ptr, const u8* end) {
    const std::size_t need = inte_.size() + dma_vec_.size() + 4;
    if (static_cast<std::size_t>(end - ptr) < need) return false;
    for (auto& v : inte_) v = *ptr++;
    for (auto& v : dma_vec_) v = *ptr++;
    pending_mask_ = 0;
    for (int i = 0; i < 4; ++i) pending_mask_ |= static_cast<u32>(*ptr++) << (i * 8);
    return true;
}

} // namespace cipherngp
