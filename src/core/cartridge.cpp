#include "cartridge.hpp"
#include "logger.hpp"

#include <fstream>
#include <algorithm>
#include <cstring>

namespace cipherngp {

namespace {
constexpr u32 kNgpHeaderSize = 0x40;
constexpr u32 kFlashSectorSize = 0x10000; // 64 KB sectors
} // namespace

bool Cartridge::load_from_file(const std::string& path) {
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs) {
        CNGP_LOG_ERROR("Cart", "Failed to open ROM file: %s", path.c_str());
        return false;
    }
    const std::streamsize sz = ifs.tellg();
    if (sz <= 0 || sz > 0x800000) { // max 8 MB sanity check
        CNGP_LOG_ERROR("Cart", "Invalid ROM size (%lld bytes): %s",
                       static_cast<long long>(sz), path.c_str());
        return false;
    }
    ifs.seekg(0, std::ios::beg);
    std::vector<u8> buf(static_cast<std::size_t>(sz));
    if (!ifs.read(reinterpret_cast<char*>(buf.data()), sz)) {
        CNGP_LOG_ERROR("Cart", "Failed to read ROM data: %s", path.c_str());
        return false;
    }
    return load_from_memory(buf, path);
}

bool Cartridge::load_from_memory(const std::vector<u8>& data, const std::string& name) {
    if (data.empty()) return false;
    rom_ = data;
    path_ = name;
    dirty_ = false;
    reset_flash_state();
    update_fast_cache();
    parse_header();

    CNGP_LOG_INFO("Cart", "Loaded '%s' (%u bytes, %s, entry=0x%06X)",
                  header_.title.c_str(),
                  header_.rom_size,
                  detected_mode() == ConsoleMode::Color ? "NGPC Color" : "NGP Mono",
                  header_.entry_point);
    return true;
}

void Cartridge::update_fast_cache() {
    rom_ptr_ = rom_.empty() ? nullptr : rom_.data();
    const u32 sz = static_cast<u32>(rom_.size());
    rom_mask_ = (sz > 0 && (sz & (sz - 1u)) == 0) ? (sz - 1u) : 0u;
}

void Cartridge::unload() {
    rom_.clear();
    update_fast_cache();
    path_.clear();
    header_ = CartHeader{};
    dirty_ = false;
    reset_flash_state();
}

void Cartridge::reset_flash_state() {
    flash_mode_ = FlashMode::Read;
    cmd_seq_ = 0;
}

void Cartridge::parse_header() {
    header_ = CartHeader{};
    header_.rom_size = static_cast<u32>(rom_.size());
    if (rom_.size() < kNgpHeaderSize) {
        header_.title = "Homebrew";
        header_.entry_point = 0x200000;
        return;
    }

    // 0x00 - 0x1B: Copyright string (28 bytes)
    auto read_ascii = [&](u32 start, u32 len) {
        std::string s;
        for (u32 i = 0; i < len && start + i < rom_.size(); ++i) {
            const char c = static_cast<char>(rom_[start + i]);
            if (c == '\0') break;
            if (c >= 0x20 && c <= 0x7E) s.push_back(c);
        }
        while (!s.empty() && s.back() == ' ') s.pop_back();
        return s;
    };

    header_.copyright = read_ascii(0x00, 0x1C);

    // 0x1C - 0x1F: Entry point (little-endian 32-bit, masked to 24-bit)
    header_.entry_point = (static_cast<u32>(rom_[0x1C]) |
                          (static_cast<u32>(rom_[0x1D]) << 8) |
                          (static_cast<u32>(rom_[0x1E]) << 16) |
                          (static_cast<u32>(rom_[0x1F]) << 24)) & 0xFFFFFFu;

    // 0x20 - 0x21: Catalog ID, 0x22: Sub-catalog, 0x23: Mode byte
    header_.catalog_id  = static_cast<u16>(rom_[0x20] | (rom_[0x21] << 8));
    header_.sub_catalog = rom_[0x22];
    header_.mode_byte   = rom_[0x23];

    // 0x24 - 0x2F: Game title (12 bytes)
    header_.title = read_ascii(0x24, 12);
    if (header_.title.empty()) header_.title = "Untitled";

    header_.valid = (header_.entry_point >= 0x200000 && header_.entry_point <= 0x9FFFFF);
}

u32 Cartridge::device_id() const {
    if (rom_.size() <= 0x80000)  return 0xAB; // 4 Mbit (512 KB)
    if (rom_.size() <= 0x100000) return 0x2C; // 8 Mbit (1 MB)
    if (rom_.size() <= 0x200000) return 0x2F; // 16 Mbit (2 MB)
    return 0x2F; // 32 Mbit dual-chip uses 2x 16 Mbit
}

u32 Cartridge::map_offset(u32 offset) const {
    if (!rom_ptr_) return 0;
    return rom_mask_ ? (offset & rom_mask_) : (offset % static_cast<u32>(rom_.size()));
}

u8 Cartridge::read8(u32 offset) const {
    if (__builtin_expect(can_fast_read(), 1)) {
        return rom_ptr_[offset & rom_mask_];
    }
    if (rom_.empty()) return 0xFF;

    if (flash_mode_ == FlashMode::Autoselect) {
        switch (offset & 0x03) {
            case 0: return static_cast<u8>(manufacturer_id());
            case 1: return static_cast<u8>(device_id());
            case 2: return 0x00; // Sector unprotected
            case 3: return 0x01;
        }
    }

    const u32 idx = map_offset(offset);
    u8 val = rom_[idx];
    if (!patches_.empty()) {
        const u32 abs_addr = (offset < constants::CART_CS0_SIZE)
            ? (constants::CART_CS0_BASE + offset)
            : (constants::CART_CS1_BASE + (offset - constants::CART_CS0_SIZE));
        for (const auto& p : patches_) {
            if (p.address == abs_addr || p.address == offset) {
                if (p.compare < 0 || val == static_cast<u8>(p.compare)) {
                    val = p.value;
                }
            }
        }
    }
    return val;
}

void Cartridge::write8(u32 offset, u8 value) {
    if (rom_.empty()) return;

    if (flash_mode_ == FlashMode::Program) {
        const u32 idx = map_offset(offset);
        // Flash programming clears bits (AND operation)
        rom_[idx] &= value;
        dirty_ = true;
        flash_mode_ = FlashMode::Read;
        cmd_seq_ = 0;
        return;
    }

    if (value == 0xF0) {
        // Software reset
        reset_flash_state();
        return;
    }

    const u32 addr_low = offset & 0xFFFFu;
    switch (cmd_seq_) {
        case 0:
            if ((addr_low == 0x5555 || addr_low == 0xAAA) && value == 0xAA) {
                cmd_seq_ = 1;
            }
            break;
        case 1:
            if ((addr_low == 0x2AAA || addr_low == 0x555) && value == 0x55) {
                cmd_seq_ = 2;
            } else {
                cmd_seq_ = 0;
            }
            break;
        case 2:
            if (addr_low == 0x5555 || addr_low == 0xAAA) {
                if (value == 0x90) {
                    flash_mode_ = FlashMode::Autoselect;
                    cmd_seq_ = 0;
                } else if (value == 0xA0) {
                    flash_mode_ = FlashMode::Program;
                    cmd_seq_ = 0;
                } else if (value == 0x80) {
                    cmd_seq_ = 3;
                } else {
                    reset_flash_state();
                }
            } else {
                cmd_seq_ = 0;
            }
            break;
        case 3:
            if ((addr_low == 0x5555 || addr_low == 0xAAA) && value == 0xAA) {
                cmd_seq_ = 4;
            } else {
                reset_flash_state();
            }
            break;
        case 4:
            if ((addr_low == 0x2AAA || addr_low == 0x555) && value == 0x55) {
                cmd_seq_ = 5;
            } else {
                reset_flash_state();
            }
            break;
        case 5:
            if (value == 0x10) {
                flash_erase_all();
            } else if (value == 0x30) {
                flash_erase_sector(offset);
            }
            reset_flash_state();
            break;
        default:
            reset_flash_state();
            break;
    }
}

bool Cartridge::flash_write_bytes(u32 offset, const u8* data, u32 len) {
    if (rom_.empty() || !data) return false;
    for (u32 i = 0; i < len; ++i) {
        const u32 idx = map_offset(offset + i);
        rom_[idx] &= data[i];
    }
    dirty_ = true;
    return true;
}

bool Cartridge::flash_erase_sector(u32 offset) {
    if (rom_.empty()) return false;
    const u32 base = (map_offset(offset) / kFlashSectorSize) * kFlashSectorSize;
    const u32 end = std::min<u32>(base + kFlashSectorSize, static_cast<u32>(rom_.size()));
    std::fill(rom_.begin() + base, rom_.begin() + end, 0xFF);
    dirty_ = true;
    return true;
}

bool Cartridge::import_raw(const u8* data, u32 len) {
    if (!data || len != rom_.size()) return false;
    std::memcpy(rom_.data(), data, len);
    dirty_ = false;
    return true;
}

bool Cartridge::flash_erase_all() {
    if (rom_.empty()) return false;
    std::fill(rom_.begin(), rom_.end(), 0xFF);
    dirty_ = true;
    return true;
}

bool Cartridge::save_flash(const std::string& save_path) const {
    if (rom_.empty()) return false;
    std::ofstream ofs(save_path, std::ios::binary | std::ios::trunc);
    if (!ofs) return false;
    const char magic[4] = {'N', 'G', 'F', '1'};
    ofs.write(magic, 4);
    const u32 sz = static_cast<u32>(rom_.size());
    ofs.write(reinterpret_cast<const char*>(&sz), sizeof(sz));
    ofs.write(reinterpret_cast<const char*>(rom_.data()), static_cast<std::streamsize>(rom_.size()));
    return ofs.good();
}

bool Cartridge::load_flash(const std::string& save_path) {
    std::ifstream ifs(save_path, std::ios::binary);
    if (!ifs) return false;
    char magic[4]{};
    ifs.read(magic, 4);
    if (std::memcmp(magic, "NGF1", 4) != 0) return false;
    u32 sz = 0;
    ifs.read(reinterpret_cast<char*>(&sz), sizeof(sz));
    if (sz != rom_.size()) return false;
    ifs.read(reinterpret_cast<char*>(rom_.data()), static_cast<std::streamsize>(rom_.size()));
    dirty_ = false;
    return ifs.good();
}

void Cartridge::serialize(std::vector<u8>& out) const {
    out.push_back(static_cast<u8>(flash_mode_));
    out.push_back(cmd_seq_);
    out.push_back(dirty_ ? 1 : 0);
}

bool Cartridge::deserialize(const u8*& ptr, const u8* end) {
    if (static_cast<std::size_t>(end - ptr) < 3) return false;
    flash_mode_ = static_cast<FlashMode>(*ptr++);
    cmd_seq_ = *ptr++;
    dirty_ = (*ptr++ != 0);
    return true;
}

} // namespace cipherngp
