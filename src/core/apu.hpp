#pragma once

#include "types.hpp"

namespace cipherngp {

// Neo Geo Pocket T6W28 stereo PSG (SN76489 derivative) + Dual 8-bit DACs
class Apu {
public:
    void reset();
    void set_muted(bool muted) { muted_ = muted; }
    bool is_muted() const { return muted_; }
    // Host audio audition mask: bit0..2=tone 0..2, bit3=noise, bit4=DACs
    void set_channel_mask(u8 mask) { channel_mask_ = mask & 0x1Fu; }
    u8 channel_mask() const { return channel_mask_; }

    // Port 0x00A0 (Right/Tone) and 0x00A1 (Left/Noise)
    void write_right(u8 value);
    void write_left(u8 value);

    // Direct 8-bit PCM DACs: 0x00A2 (Right), 0x00A3 (Left)
    void write_dac_right(u8 value);
    void write_dac_left(u8 value);

    // Advance by master TLCS-900/H cycles (6.144 MHz)
    void step(int master_cycles);

    // Audio ring buffer consumption (interleaved stereo int16_t: L, R, L, R...)
    std::size_t samples_available() const;
    std::size_t read_samples(s16* dst, std::size_t max_stereo_frames);
    void clear_buffer();

    void serialize(std::vector<u8>& out) const;
    bool deserialize(const u8*& ptr, const u8* end);

private:
    struct Chip {
        std::array<u16, 4> tone_reg{};   // 10-bit period (ch0-2), noise ctrl (ch3)
        std::array<u8, 4>  volume{};     // 4-bit attenuation (0=loudest, 15=silent)
        std::array<int, 4> counter{};    // countdown timer
        std::array<int, 4> output{};     // +1 or -1
        u16 lfsr = 0x8000;
        u8  latched_reg = 0;
    };

    void write_chip(Chip& c, u8 value, bool is_right);
    void clock_chip(Chip& c, int psg_ticks);
    s16 sample_chip(const Chip& c) const;
    void push_sample(s16 left, s16 right);

    Chip right_chip_; // Port 0x00A0 (controls tone periods + right volumes)
    Chip left_chip_;  // Port 0x00A1 (controls noise ctrl + left volumes)

    u8 dac_left_  = 0x80;
    u8 dac_right_ = 0x80;

    u64 psg_accum_fp_    = 0;
    u64 sample_accum_fp_ = 0;
    bool muted_ = false;
    u8 channel_mask_ = 0x1F;

    static constexpr std::size_t kRingFrames = 8192; // power of 2
    static constexpr std::size_t kRingMask   = kRingFrames - 1;
    std::array<s16, kRingFrames * 2> ring_{};
    std::size_t read_pos_  = 0;
    std::size_t write_pos_ = 0;
    std::size_t count_     = 0;
};

} // namespace cipherngp
