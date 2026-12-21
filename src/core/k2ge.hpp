#pragma once

#include "types.hpp"

namespace cipherngp {

// Neo Geo Pocket K2GE Video Display Processor (160x152, NGP mono + NGPC 12-bit color)
class K2GE {
public:
    void reset(ConsoleMode mode);
    void set_mode(ConsoleMode mode) { mode_ = mode; }
    ConsoleMode mode() const { return mode_; }

    // Memory-mapped 0x008000 - 0x00BFFF (16 KB)
    u8 read8(u32 offset) const;
    void write8(u32 offset, u8 value);

    // Render one scanline (0..151 visible; 152..198 VBlank)
    void begin_scanline(int line);
    void render_scanline(int line);
    void end_scanline(int line, bool& vblank_triggered, bool& hblank_triggered);

    // 160x152 ARGB8888 framebuffer
    const u32* framebuffer() const { return fb_.data(); }
    u32* mutable_framebuffer() { return fb_.data(); }

    // Raw VRAM pointer (for BIOS HLE font loading and inspection)
    u8* vram() { return vram_.data(); }
    const u8* vram() const { return vram_.data(); }

    int current_line() const { return current_line_; }
    bool in_vblank() const { return current_line_ >= constants::SCREEN_HEIGHT; }

    void serialize(std::vector<u8>& out) const;
    bool deserialize(const u8*& ptr, const u8* end);

private:
    static u32 bgr444_to_argb8888(u16 c);
    u32 resolve_bg_color() const;
    u32 resolve_oow_color() const;
    u32 resolve_tile_color(bool is_plane2, u8 pal_idx, u8 color_idx, u8 mono_pal_sel) const;
    u32 resolve_sprite_color(u8 pal_idx, u8 color_idx, u8 mono_pal_sel) const;

    void render_plane(int line, bool is_plane2, std::array<u32, constants::SCREEN_WIDTH>& line_buf,
                      std::array<u8, constants::SCREEN_WIDTH>& opaque_mask);
    void render_sprites(int line, int target_prio,
                        std::array<u32, constants::SCREEN_WIDTH>& line_buf);

    ConsoleMode mode_ = ConsoleMode::Color;
    std::array<u8, constants::VRAM_SIZE> vram_{}; // 0x0000 - 0x3FFF (mapped 0x8000 - 0xBFFF)
    std::array<u32, constants::SCREEN_WIDTH * constants::SCREEN_HEIGHT> fb_{};
    int current_line_ = 0;
};

} // namespace cipherngp
