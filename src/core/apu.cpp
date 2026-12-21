#include "apu.hpp"
#include <algorithm>
#include <cmath>

namespace cipherngp {

namespace {
// SN76489 16-step 2dB logarithmic attenuation table (max amplitude scaled safely for mixing)
constexpr std::array<int, 16> kVolTable = {
    2400, 1906, 1514, 1203, 955, 759, 603, 479,
    380,  302,  240,  191,  151, 120, 95,  0
};
constexpr u64 kPsgClockHz = static_cast<u64>(constants::Z80_CLOCK_HZ / 16); // ~192 kHz tick rate
constexpr u64 kMasterHz   = static_cast<u64>(constants::MASTER_CLOCK_HZ);
constexpr u64 kPsgStepFP  = (kPsgClockHz << 32) / kMasterHz;
constexpr u64 kSampStepFP = (static_cast<u64>(constants::AUDIO_SAMPLE_RATE) << 32) / kMasterHz;
} // namespace

void Apu::reset() {
    auto reset_chip = [](Chip& c) {
        c.tone_reg.fill(0);
        c.volume.fill(0x0F); // muted
        c.counter.fill(0);
        c.output.fill(1);
        c.lfsr = 0x8000;
        c.latched_reg = 0;
    };
    reset_chip(right_chip_);
    reset_chip(left_chip_);
    dac_left_ = 0x80;
    dac_right_ = 0x80;
    psg_accum_fp_ = 0;
    sample_accum_fp_ = 0;
    clear_buffer();
}

void Apu::write_chip(Chip& c, u8 value, bool is_right) {
    if (value & 0x80) {
        // Latch + low 4 bits of data
        const u8 reg = (value >> 4) & 0x07;
        c.latched_reg = reg;
        const u8 ch = (reg >> 1) & 0x03;
        if (reg & 0x01) {
            c.volume[ch] = value & 0x0F;
        } else {
            if (ch == 3) {
                c.tone_reg[3] = value & 0x07;
                c.lfsr = 0x8000;
            } else {
                c.tone_reg[ch] = static_cast<u16>((c.tone_reg[ch] & 0x3F0) | (value & 0x0F));
                // T6W28 shares tone frequencies across stereo halves
                if (is_right) {
                    left_chip_.tone_reg[ch] = c.tone_reg[ch];
                }
            }
        }
    } else {
        // Data byte: upper 6 bits for tone, or 4 bits for volume/noise
        const u8 reg = c.latched_reg;
        const u8 ch = (reg >> 1) & 0x03;
        if (reg & 0x01) {
            c.volume[ch] = value & 0x0F;
        } else if (ch == 3) {
            c.tone_reg[3] = value & 0x07;
            c.lfsr = 0x8000;
        } else {
            c.tone_reg[ch] = static_cast<u16>((c.tone_reg[ch] & 0x00F) | ((value & 0x3F) << 4));
            if (is_right) {
                left_chip_.tone_reg[ch] = c.tone_reg[ch];
            }
        }
    }
}

void Apu::write_right(u8 value) {
    write_chip(right_chip_, value, true);
}

void Apu::write_left(u8 value) {
    write_chip(left_chip_, value, false);
}

void Apu::write_dac_right(u8 value) {
    dac_right_ = value;
}

void Apu::write_dac_left(u8 value) {
    dac_left_ = value;
}

void Apu::clock_chip(Chip& c, int psg_ticks) {
    // Tone channels 0, 1, 2 (bulk advance when counter > remaining ticks)
    for (int ch = 0; ch < 3; ++ch) {
        int rem = psg_ticks;
        const u16 reg = c.tone_reg[ch];
        const int period = reg ? static_cast<int>(reg) : 1;
        while (rem > 0) {
            if (c.counter[ch] > rem) {
                c.counter[ch] -= rem;
                break;
            }
            rem -= (c.counter[ch] > 0) ? c.counter[ch] : 1;
            c.counter[ch] = period;
            c.output[ch] = (reg <= 1) ? 1 : -c.output[ch];
        }
    }

    // Noise channel 3
    const u8 nctrl = static_cast<u8>(c.tone_reg[3] & 0x07);
    const int nreload = (nctrl & 0x03) == 0 ? 16 :
                        (nctrl & 0x03) == 1 ? 32 :
                        (nctrl & 0x03) == 2 ? 64 :
                        (c.tone_reg[2] ? static_cast<int>(c.tone_reg[2]) : 1);
    const bool white_noise = (nctrl & 0x04) != 0;
    int rem = psg_ticks;
    while (rem > 0) {
        if (c.counter[3] > rem) {
            c.counter[3] -= rem;
            break;
        }
        rem -= (c.counter[3] > 0) ? c.counter[3] : 1;
        c.counter[3] = nreload;
        c.output[3] = (c.lfsr & 1) ? 1 : -1;
        const u16 feedback = white_noise
            ? static_cast<u16>((c.lfsr ^ (c.lfsr >> 3)) & 1)
            : static_cast<u16>(c.lfsr & 1);
        c.lfsr = static_cast<u16>((c.lfsr >> 1) | (feedback << 15));
    }
}

s16 Apu::sample_chip(const Chip& c) const {
    int mix = 0;
    for (int ch = 0; ch < 4; ++ch) {
        if ((channel_mask_ & (1u << ch)) == 0) continue;
        mix += c.output[ch] * kVolTable[c.volume[ch] & 0x0F];
    }
    return static_cast<s16>(std::clamp(mix, -32768, 32767));
}

void Apu::push_sample(s16 left, s16 right) {
    if (count_ >= kRingFrames) {
        read_pos_ = (read_pos_ + 1) & kRingMask;
        --count_;
    }
    ring_[write_pos_ * 2]     = left;
    ring_[write_pos_ * 2 + 1] = right;
    write_pos_ = (write_pos_ + 1) & kRingMask;
    ++count_;
}

void Apu::step(int master_cycles) {
    psg_accum_fp_ += static_cast<u64>(master_cycles) * kPsgStepFP;
    const int psg_ticks = static_cast<int>(psg_accum_fp_ >> 32);
    if (psg_ticks > 0) {
        psg_accum_fp_ &= 0xFFFFFFFFull;
        clock_chip(right_chip_, psg_ticks);
        clock_chip(left_chip_, psg_ticks);
    }

    sample_accum_fp_ += static_cast<u64>(master_cycles) * kSampStepFP;
    if (sample_accum_fp_ >= (1ull << 32)) {
        const bool dac_on = (channel_mask_ & 0x10u) != 0;
        const int dl = dac_on ? (static_cast<int>(dac_left_) - 128) * 64 : 0;
        const int dr = dac_on ? (static_cast<int>(dac_right_) - 128) * 64 : 0;
        const s16 ls = muted_ ? 0 : static_cast<s16>(std::clamp(static_cast<int>(sample_chip(left_chip_)) + dl, -32768, 32767));
        const s16 rs = muted_ ? 0 : static_cast<s16>(std::clamp(static_cast<int>(sample_chip(right_chip_)) + dr, -32768, 32767));
        do {
            sample_accum_fp_ -= (1ull << 32);
            push_sample(ls, rs);
        } while (sample_accum_fp_ >= (1ull << 32));
    }
}

std::size_t Apu::samples_available() const {
    return count_;
}

std::size_t Apu::read_samples(s16* dst, std::size_t max_stereo_frames) {
    const std::size_t to_read = std::min(count_, max_stereo_frames);
    for (std::size_t i = 0; i < to_read; ++i) {
        dst[i * 2]     = ring_[read_pos_ * 2];
        dst[i * 2 + 1] = ring_[read_pos_ * 2 + 1];
        read_pos_ = (read_pos_ + 1) & kRingMask;
    }
    count_ -= to_read;
    return to_read;
}

void Apu::clear_buffer() {
    read_pos_ = 0;
    write_pos_ = 0;
    count_ = 0;
    ring_.fill(0);
}

void Apu::serialize(std::vector<u8>& out) const {
    auto save_chip = [&](const Chip& c) {
        for (u16 v : c.tone_reg) {
            out.push_back(static_cast<u8>(v & 0xFF));
            out.push_back(static_cast<u8>((v >> 8) & 0xFF));
        }
        out.insert(out.end(), c.volume.begin(), c.volume.end());
        for (int v : c.counter) {
            for (int i = 0; i < 4; ++i) out.push_back(static_cast<u8>((v >> (i * 8)) & 0xFF));
        }
        for (int v : c.output) {
            out.push_back(static_cast<u8>(v > 0 ? 1 : 0));
        }
        out.push_back(static_cast<u8>(c.lfsr & 0xFF));
        out.push_back(static_cast<u8>((c.lfsr >> 8) & 0xFF));
        out.push_back(c.latched_reg);
    };
    save_chip(right_chip_);
    save_chip(left_chip_);
    out.push_back(dac_left_);
    out.push_back(dac_right_);
}

bool Apu::deserialize(const u8*& ptr, const u8* end) {
    constexpr std::size_t kChipBytes = 8 + 4 + 16 + 4 + 2 + 1; // 35 bytes
    if (static_cast<std::size_t>(end - ptr) < kChipBytes * 2 + 2) return false;
    auto load_chip = [&](Chip& c) {
        for (u16& v : c.tone_reg) {
            v = static_cast<u16>(ptr[0] | (ptr[1] << 8));
            ptr += 2;
        }
        for (u8& v : c.volume) v = *ptr++;
        for (int& v : c.counter) {
            v = 0;
            for (int i = 0; i < 4; ++i) v |= static_cast<int>(*ptr++) << (i * 8);
        }
        for (int& v : c.output) v = (*ptr++ != 0) ? 1 : -1;
        c.lfsr = static_cast<u16>(ptr[0] | (ptr[1] << 8));
        ptr += 2;
        c.latched_reg = *ptr++;
    };
    load_chip(right_chip_);
    load_chip(left_chip_);
    dac_left_ = *ptr++;
    dac_right_ = *ptr++;
    return true;
}

} // namespace cipherngp
