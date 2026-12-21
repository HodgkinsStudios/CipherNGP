#include "k2ge.hpp"
#include <algorithm>
#include <cstring>

namespace cipherngp {

namespace {
// Key K2GE register offsets relative to 0x8000
constexpr u32 REG_INT_CTRL   = 0x0000; // 0x8000
constexpr u32 REG_WBA_H      = 0x0002; // 0x8002: Window X
constexpr u32 REG_WBA_V      = 0x0003; // 0x8003: Window Y
constexpr u32 REG_WSI_H      = 0x0004; // 0x8004: Window W
constexpr u32 REG_WSI_V      = 0x0005; // 0x8005: Window H
constexpr u32 REG_REF_RATE   = 0x0006; // 0x8006
constexpr u32 REG_RAS_H      = 0x0008; // 0x8008: Raster H
constexpr u32 REG_RAS_V      = 0x0009; // 0x8009: Raster V (current scanline)
constexpr u32 REG_STATUS     = 0x0010; // 0x8010: bit6=VBlank, bit7=CharOver
constexpr u32 REG_OOWC       = 0x0012; // 0x8012: Outside window color
constexpr u32 REG_PO_H       = 0x0020; // 0x8020: Sprite offset X
constexpr u32 REG_PO_V       = 0x0021; // 0x8021: Sprite offset Y
constexpr u32 REG_P1_SO_H    = 0x0032; // 0x8032: Plane 1 scroll X
constexpr u32 REG_P1_SO_V    = 0x0033; // 0x8033: Plane 1 scroll Y
constexpr u32 REG_P2_SO_H    = 0x0034; // 0x8034: Plane 2 scroll X
constexpr u32 REG_P2_SO_V    = 0x0035; // 0x8035: Plane 2 scroll Y
constexpr u32 REG_PF         = 0x0030; // 0x8030: bit7=Plane priority (0=P1 front, 1=P2 front)
constexpr u32 REG_BG_COL     = 0x0118; // 0x8118: BG color control

constexpr u32 OFF_SPR_PAL_MONO = 0x0100; // 0x8100 (8 bytes: 2 palettes x 4 colors)
constexpr u32 OFF_P1_PAL_MONO  = 0x0108; // 0x8108 (8 bytes)
constexpr u32 OFF_P2_PAL_MONO  = 0x0110; // 0x8110 (8 bytes)

constexpr u32 OFF_SPR_PAL_COL  = 0x0200; // 0x8200 (16 palettes x 4 colors x 2 bytes = 128 bytes)
constexpr u32 OFF_P1_PAL_COL   = 0x0280; // 0x8280 (128 bytes)
constexpr u32 OFF_P2_PAL_COL   = 0x0300; // 0x8300 (128 bytes)
constexpr u32 OFF_BG_PAL_COL   = 0x03E0; // 0x83E0 (8 colors x 2 bytes)
constexpr u32 OFF_OOW_PAL_COL  = 0x03F0; // 0x83F0 (8 colors x 2 bytes)

constexpr u32 OFF_SPRITE_RAM   = 0x0800; // 0x8800 (64 sprites x 4 bytes)
constexpr u32 OFF_SPRITE_COLOR = 0x0C00; // 0x8C00 (64 bytes, 1 byte per sprite)
constexpr u32 OFF_SCR1_MAP     = 0x1000; // 0x9000 (32x32 tiles x 2 bytes = 2048 bytes)
constexpr u32 OFF_SCR2_MAP     = 0x1800; // 0x9800 (32x32 tiles x 2 bytes = 2048 bytes)
constexpr u32 OFF_CHAR_RAM     = 0x2000; // 0xA000 (512 tiles x 16 bytes = 8192 bytes)
constexpr u32 REG_K2GE_MODE    = 0x07E2; // 0x87E2: 0x00=NGPC color, 0x80=NGP mono

// Precomputed 4096-entry BGR444 -> ARGB8888 lookup table (fits in L1 cache)
constexpr std::array<u32, 4096> make_bgr444_lut() {
    std::array<u32, 4096> lut{};
    for (u32 c = 0; c < 4096; ++c) {
        const u32 r4 = c & 0x0Fu;
        const u32 g4 = (c >> 4) & 0x0Fu;
        const u32 b4 = (c >> 8) & 0x0Fu;
        lut[c] = 0xFF000000u | (((r4 << 4) | r4) << 16) | (((g4 << 4) | g4) << 8) | ((b4 << 4) | b4);
    }
    return lut;
}
constexpr std::array<u32, 4096> kBgr444Lut = make_bgr444_lut();

// NGP 3-bit grayscale lookup (inverted: 0=brightest white, 7=black)
constexpr std::array<u32, 8> kMonoGrayscale = {
    0xFFF8F8F0u, 0xFFD4D4C8u, 0xFFB0B0A4u, 0xFF8C8C80u,
    0xFF686860u, 0xFF484842u, 0xFF282824u, 0xFF0C0C0Cu
};
} // namespace

void K2GE::reset(ConsoleMode mode) {
    mode_ = mode;
    vram_.fill(0);
    fb_.fill(0xFF101820u);
    current_line_ = 0;

    // Default visible window covers full 160x152 screen
    vram_[REG_WBA_H] = 0;
    vram_[REG_WBA_V] = 0;
    vram_[REG_WSI_H] = static_cast<u8>(constants::SCREEN_WIDTH);
    vram_[REG_WSI_V] = static_cast<u8>(constants::SCREEN_HEIGHT);
    vram_[REG_REF_RATE] = 0xC6;
    vram_[REG_K2GE_MODE] = (mode == ConsoleMode::Color) ? 0x00 : 0x80;
}

u8 K2GE::read8(u32 offset) const {
    const u32 idx = offset & 0x3FFFu;
    if (idx == REG_RAS_V) {
        return static_cast<u8>(current_line_ & 0xFF);
    }
    return vram_[idx];
}

void K2GE::write8(u32 offset, u8 value) {
    const u32 idx = offset & 0x3FFFu;
    // Status bit 6 (VBlank) & RAS_V are read-only
    if (idx == REG_RAS_V || idx == REG_STATUS) return;
    vram_[idx] = value;
}

u32 K2GE::bgr444_to_argb8888(u16 c) {
    return kBgr444Lut[c & 0x0FFFu];
}

u32 K2GE::resolve_bg_color() const {
    const bool is_mono = (mode_ == ConsoleMode::Monochrome) || ((vram_[REG_K2GE_MODE] & 0x80) != 0);
    const u8 bg_ctrl = vram_[REG_BG_COL];
    if (is_mono) {
        if ((bg_ctrl & 0xC0) == 0x80) {
            return kMonoGrayscale[bg_ctrl & 0x07];
        }
        return kMonoGrayscale[0];
    }
    if ((bg_ctrl & 0xC0) == 0x80) {
        const u32 idx = OFF_BG_PAL_COL + (bg_ctrl & 0x07) * 2;
        const u16 c = static_cast<u16>(vram_[idx] | (vram_[idx + 1] << 8));
        return bgr444_to_argb8888(c);
    }
    return 0xFF000000u;
}

u32 K2GE::resolve_oow_color() const {
    const bool is_mono = (mode_ == ConsoleMode::Monochrome) || ((vram_[REG_K2GE_MODE] & 0x80) != 0);
    const u8 oow = vram_[REG_OOWC] & 0x07;
    if (is_mono) {
        return kMonoGrayscale[oow];
    }
    const u32 idx = OFF_OOW_PAL_COL + oow * 2;
    const u16 c = static_cast<u16>(vram_[idx] | (vram_[idx + 1] << 8));
    return bgr444_to_argb8888(c);
}

u32 K2GE::resolve_tile_color(bool is_plane2, u8 pal_idx, u8 color_idx, u8 mono_pal_sel) const {
    const bool is_mono = (mode_ == ConsoleMode::Monochrome) || ((vram_[REG_K2GE_MODE] & 0x80) != 0);
    if (is_mono) {
        const u32 base = is_plane2 ? OFF_P2_PAL_MONO : OFF_P1_PAL_MONO;
        const u8 shade = vram_[base + (mono_pal_sel ? 4 : 0) + (color_idx & 3)] & 0x07;
        return kMonoGrayscale[shade];
    }
    const u32 base = is_plane2 ? OFF_P2_PAL_COL : OFF_P1_PAL_COL;
    const u32 addr = base + ((pal_idx & 0x0F) * 8) + ((color_idx & 3) * 2);
    const u16 c = static_cast<u16>(vram_[addr] | (vram_[addr + 1] << 8));
    return bgr444_to_argb8888(c);
}

u32 K2GE::resolve_sprite_color(u8 pal_idx, u8 color_idx, u8 mono_pal_sel) const {
    const bool is_mono = (mode_ == ConsoleMode::Monochrome) || ((vram_[REG_K2GE_MODE] & 0x80) != 0);
    if (is_mono) {
        const u8 shade = vram_[OFF_SPR_PAL_MONO + (mono_pal_sel ? 4 : 0) + (color_idx & 3)] & 0x07;
        return kMonoGrayscale[shade];
    }
    const u32 addr = OFF_SPR_PAL_COL + ((pal_idx & 0x0F) * 8) + ((color_idx & 3) * 2);
    const u16 c = static_cast<u16>(vram_[addr] | (vram_[addr + 1] << 8));
    return bgr444_to_argb8888(c);
}

void K2GE::begin_scanline(int line) {
    current_line_ = line;
    vram_[REG_RAS_V] = static_cast<u8>(line & 0xFF);
    if (line >= constants::SCREEN_HEIGHT) {
        vram_[REG_STATUS] |= 0x40; // Set VBlank flag
    } else {
        vram_[REG_STATUS] &= static_cast<u8>(~0x40); // Clear VBlank flag
    }
}

void K2GE::render_plane(int line, bool is_plane2,
                        std::array<u32, constants::SCREEN_WIDTH>& line_buf,
                        std::array<u8, constants::SCREEN_WIDTH>& /*opaque_mask*/) {
    const u8 scroll_x = vram_[is_plane2 ? REG_P2_SO_H : REG_P1_SO_H];
    const u8 scroll_y = vram_[is_plane2 ? REG_P2_SO_V : REG_P1_SO_V];
    const u32 map_row_base = (is_plane2 ? OFF_SCR2_MAP : OFF_SCR1_MAP) +
                             static_cast<u32>((((line + scroll_y) & 0xFF) >> 3) * 64);
    const int fine_y = (line + scroll_y) & 7;
    const bool is_mono = (mode_ == ConsoleMode::Monochrome) || ((vram_[REG_K2GE_MODE] & 0x80) != 0);
    const u32 pal_base = is_mono
        ? (is_plane2 ? OFF_P2_PAL_MONO : OFF_P1_PAL_MONO)
        : (is_plane2 ? OFF_P2_PAL_COL : OFF_P1_PAL_COL);

    int x = 0;
    while (x < constants::SCREEN_WIDTH) {
        const int px = (x + scroll_x) & 0xFF;
        const int tile_col = px >> 3;
        const int fine_x = px & 7;
        const int run = std::min(8 - fine_x, constants::SCREEN_WIDTH - x);

        const u32 map_addr = map_row_base + static_cast<u32>(tile_col * 2);
        const u16 entry = static_cast<u16>(vram_[map_addr] | (vram_[map_addr + 1] << 8));
        const u16 tile_num = entry & 0x01FF;
        const int ty = (entry & 0x4000) ? (7 - fine_y) : fine_y;
        const u32 row_addr = OFF_CHAR_RAM + static_cast<u32>(tile_num * 16 + ty * 2);
        const u16 row_data = static_cast<u16>(vram_[row_addr] | (vram_[row_addr + 1] << 8));
        if (row_data == 0) {
            x += run;
            continue;
        }

        const bool hflip = (entry & 0x8000) != 0;
        u32 pal_cols[4];
        if (is_mono) {
            const u32 pbase = pal_base + ((entry & 0x2000) ? 4u : 0u);
            pal_cols[1] = kMonoGrayscale[vram_[pbase + 1] & 0x07];
            pal_cols[2] = kMonoGrayscale[vram_[pbase + 2] & 0x07];
            pal_cols[3] = kMonoGrayscale[vram_[pbase + 3] & 0x07];
        } else {
            const u32 pbase = pal_base + (((entry >> 9) & 0x0Fu) * 8u);
            for (u32 c = 1; c < 4; ++c) {
                const u16 bgr = static_cast<u16>(vram_[pbase + c * 2] | (vram_[pbase + c * 2 + 1] << 8));
                pal_cols[c] = kBgr444Lut[bgr & 0x0FFFu];
            }
        }

        for (int i = 0; i < run; ++i) {
            const int tx = hflip ? (7 - (fine_x + i)) : (fine_x + i);
            const u8 ci = static_cast<u8>((row_data >> ((7 - tx) * 2)) & 0x03);
            if (ci != 0) line_buf[x + i] = pal_cols[ci];
        }
        x += run;
    }
}

void K2GE::render_sprites(int line, int target_prio,
                          std::array<u32, constants::SCREEN_WIDTH>& line_buf) {
    const u8 spr_off_x = vram_[REG_PO_H];
    const u8 spr_off_y = vram_[REG_PO_V];

    int chain_x = 0;
    int chain_y = 0;

    // Draw from sprite 63 down to 0 so lower-indexed sprites appear on top
    std::array<int, 64> sx_arr{};
    std::array<int, 64> sy_arr{};

    for (int i = 0; i < 64; ++i) {
        const u32 base = OFF_SPRITE_RAM + static_cast<u32>(i * 4);
        const u8 attr1 = vram_[base + 1];
        const int rx = vram_[base + 2];
        const int ry = vram_[base + 3];

        const bool h_chain = (attr1 & 0x04) != 0;
        const bool v_chain = (attr1 & 0x02) != 0;

        chain_x = h_chain ? (chain_x + rx) : rx;
        chain_y = v_chain ? (chain_y + ry) : ry;

        sx_arr[i] = (chain_x + spr_off_x) & 0xFF;
        sy_arr[i] = (chain_y + spr_off_y) & 0xFF;
    }

    for (int i = 63; i >= 0; --i) {
        const u32 base = OFF_SPRITE_RAM + static_cast<u32>(i * 4);
        const u8 attr0 = vram_[base + 0];
        const u8 attr1 = vram_[base + 1];

        const int prio = (attr1 >> 3) & 0x03; // 0=hidden, 1=behind both, 2=between, 3=front
        if (prio != target_prio) continue;

        const int sy = sy_arr[i];
        int fine_y = (line - sy) & 0xFF;
        if (fine_y < 0 || fine_y >= 8) continue;

        const int sx = sx_arr[i];
        const u16 tile_num = static_cast<u16>(attr0 | ((attr1 & 0x01) << 8));
        const bool hflip = (attr1 & 0x80) != 0;
        const bool vflip = (attr1 & 0x40) != 0;
        const u8 mono_sel = (attr1 >> 5) & 0x01;
        const u8 pal_idx = vram_[OFF_SPRITE_COLOR + static_cast<u32>(i)] & 0x0F;

        const int ty = vflip ? (7 - fine_y) : fine_y;
        const u32 row_addr = OFF_CHAR_RAM + static_cast<u32>(tile_num * 16 + ty * 2);
        const u16 row_data = static_cast<u16>(vram_[row_addr] | (vram_[row_addr + 1] << 8));

        for (int tx_i = 0; tx_i < 8; ++tx_i) {
            const int px = (sx + tx_i) & 0xFF;
            if (px >= constants::SCREEN_WIDTH) continue;

            const int tx = hflip ? (7 - tx_i) : tx_i;
            const u8 shift = static_cast<u8>((7 - tx) * 2);
            const u8 color_idx = static_cast<u8>((row_data >> shift) & 0x03);
            if (color_idx == 0) continue;

            line_buf[px] = resolve_sprite_color(pal_idx, color_idx, mono_sel);
        }
    }
}

void K2GE::render_scanline(int line) {
    if (line < 0 || line >= constants::SCREEN_HEIGHT) return;

    const int wx = vram_[REG_WBA_H];
    const int wy = vram_[REG_WBA_V];
    const int ww = vram_[REG_WSI_H];
    const int wh = vram_[REG_WSI_V];
    const bool y_inside = (line >= wy && line < wy + wh);
    u32* dst = &fb_[static_cast<std::size_t>(line * constants::SCREEN_WIDTH)];

    if (!y_inside || ww == 0) {
        const u32 oow = resolve_oow_color();
        std::fill_n(dst, constants::SCREEN_WIDTH, oow);
        return;
    }

    std::array<u32, constants::SCREEN_WIDTH> line_buf;
    std::array<u8, constants::SCREEN_WIDTH> opaque_mask{};
    line_buf.fill(resolve_bg_color());

    // Precompute sprite chain positions and bucket active sprites by priority once per scanline
    const u8 spr_off_x = vram_[REG_PO_H];
    const u8 spr_off_y = vram_[REG_PO_V];
    const bool is_mono = (mode_ == ConsoleMode::Monochrome) || ((vram_[REG_K2GE_MODE] & 0x80) != 0);
    int chain_x = 0, chain_y = 0;
    struct ActiveSpr { u8 idx, sx, fine_y; };
    std::array<std::array<ActiveSpr, 64>, 4> buckets;
    std::array<int, 4> bucket_cnt{};
    for (int i = 0; i < 64; ++i) {
        const u32 base = OFF_SPRITE_RAM + static_cast<u32>(i * 4);
        const u8 attr1 = vram_[base + 1];
        const int rx = vram_[base + 2];
        const int ry = vram_[base + 3];
        chain_x = (attr1 & 0x04) ? (chain_x + rx) : rx;
        chain_y = (attr1 & 0x02) ? (chain_y + ry) : ry;
        const int prio = (attr1 >> 3) & 0x03;
        if (prio == 0) continue;
        const int sy = (chain_y + spr_off_y) & 0xFF;
        const int fy = (line - sy) & 0xFF;
        if (fy >= 8) continue;
        const int sx = (chain_x + spr_off_x) & 0xFF;
        buckets[prio][bucket_cnt[prio]++] = {static_cast<u8>(i), static_cast<u8>(sx), static_cast<u8>(fy)};
    }

    auto draw_bucket = [&](int prio) {
        const int cnt = bucket_cnt[prio];
        for (int k = cnt - 1; k >= 0; --k) {
            const ActiveSpr s = buckets[prio][k];
            const u32 base = OFF_SPRITE_RAM + static_cast<u32>(s.idx * 4);
            const u8 attr0 = vram_[base];
            const u8 attr1 = vram_[base + 1];
            const u16 tile_num = static_cast<u16>(attr0 | ((attr1 & 0x01) << 8));
            const int ty = (attr1 & 0x40) ? (7 - s.fine_y) : s.fine_y;
            const u32 row_addr = OFF_CHAR_RAM + static_cast<u32>(tile_num * 16 + ty * 2);
            const u16 row_data = static_cast<u16>(vram_[row_addr] | (vram_[row_addr + 1] << 8));
            if (row_data == 0) continue;

            const bool hflip = (attr1 & 0x80) != 0;
            u32 pal_cols[4];
            if (is_mono) {
                const u32 pbase = OFF_SPR_PAL_MONO + ((attr1 & 0x20) ? 4u : 0u);
                pal_cols[1] = kMonoGrayscale[vram_[pbase + 1] & 0x07];
                pal_cols[2] = kMonoGrayscale[vram_[pbase + 2] & 0x07];
                pal_cols[3] = kMonoGrayscale[vram_[pbase + 3] & 0x07];
            } else {
                const u32 pbase = OFF_SPR_PAL_COL + ((vram_[OFF_SPRITE_COLOR + s.idx] & 0x0Fu) * 8u);
                for (u32 c = 1; c < 4; ++c) {
                    const u16 bgr = static_cast<u16>(vram_[pbase + c * 2] | (vram_[pbase + c * 2 + 1] << 8));
                    pal_cols[c] = kBgr444Lut[bgr & 0x0FFFu];
                }
            }
            for (int tx_i = 0; tx_i < 8; ++tx_i) {
                const int px = (s.sx + tx_i) & 0xFF;
                if (px >= constants::SCREEN_WIDTH) continue;
                const int tx = hflip ? (7 - tx_i) : tx_i;
                const u8 ci = static_cast<u8>((row_data >> ((7 - tx) * 2)) & 0x03);
                if (ci != 0) line_buf[px] = pal_cols[ci];
            }
        }
    };

    const bool p2_in_front = (vram_[REG_PF] & 0x80) != 0;
    draw_bucket(1);
    render_plane(line, !p2_in_front, line_buf, opaque_mask);
    draw_bucket(2);
    render_plane(line, p2_in_front, line_buf, opaque_mask);
    draw_bucket(3);

    // Fast-path full-width window copy
    if (wx == 0 && ww >= constants::SCREEN_WIDTH) {
        std::memcpy(dst, line_buf.data(), constants::SCREEN_WIDTH * sizeof(u32));
    } else {
        const u32 oow = resolve_oow_color();
        for (int x = 0; x < constants::SCREEN_WIDTH; ++x) {
            dst[x] = (x >= wx && x < wx + ww) ? line_buf[x] : oow;
        }
    }
}

void K2GE::end_scanline(int line, bool& vblank_triggered, bool& hblank_triggered) {
    vblank_triggered = false;
    hblank_triggered = false;

    if (line < constants::SCREEN_HEIGHT) {
        hblank_triggered = true;
    }
    if (line == constants::SCREEN_HEIGHT) {
        vram_[REG_STATUS] |= 0x40;
        if (vram_[REG_INT_CTRL] & 0x80) {
            vblank_triggered = true;
        } else {
            // Still deliver VBlank interrupt to TLCS-900/H if INTE45 enables it
            vblank_triggered = true;
        }
    }
}

void K2GE::serialize(std::vector<u8>& out) const {
    out.push_back(static_cast<u8>(mode_));
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<u8>((current_line_ >> (i * 8)) & 0xFF));
    out.insert(out.end(), vram_.begin(), vram_.end());
}

bool K2GE::deserialize(const u8*& ptr, const u8* end) {
    if (static_cast<std::size_t>(end - ptr) < 5 + vram_.size()) return false;
    mode_ = static_cast<ConsoleMode>(*ptr++);
    current_line_ = 0;
    for (int i = 0; i < 4; ++i) current_line_ |= static_cast<int>(*ptr++) << (i * 8);
    std::copy(ptr, ptr + vram_.size(), vram_.begin());
    ptr += vram_.size();
    return true;
}

} // namespace cipherngp
