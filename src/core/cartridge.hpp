#pragma once

#include "types.hpp"

namespace cipherngp {

struct CartHeader {
    std::string copyright;
    std::string title;
    u32 entry_point  = 0x200040;
    u16 catalog_id   = 0;
    u8  sub_catalog  = 0;
    u8  mode_byte    = 0x10; // 0x00 = NGP mono, 0x10 = NGPC color
    u32 rom_size     = 0;
    bool valid       = false;
};

class Cartridge {
public:
    enum class FlashMode : u8 {
        Read,
        Command,
        Autoselect,
        Program,
        Erase
    };

    bool load_from_file(const std::string& path);
    bool load_from_memory(const std::vector<u8>& data, const std::string& name = "memory.ngp");
    void unload();
    void reset_flash_state();

    bool is_loaded() const { return !rom_.empty(); }
    const CartHeader& header() const { return header_; }
    const std::string& path() const { return path_; }
    ConsoleMode detected_mode() const {
        return (header_.mode_byte == 0x10) ? ConsoleMode::Color : ConsoleMode::Monochrome;
    }

    // Offset relative to cartridge base (0x000000 - 0x3FFFFF)
    u8 read8(u32 offset) const;
    void write8(u32 offset, u8 value);

    // Inline fast-path state for Bus multi-byte/fetch reads
    bool can_fast_read() const {
        return flash_mode_ == FlashMode::Read && patches_.empty() && rom_mask_ != 0;
    }
    u8 fast_read8(u32 offset) const { return rom_ptr_[offset & rom_mask_]; }
    u32 rom_mask() const { return rom_mask_; }
    const u8* rom_ptr() const { return rom_ptr_; }

    // Direct access helpers for HLE BIOS flash routines
    bool flash_write_bytes(u32 offset, const u8* data, u32 len);
    bool flash_erase_sector(u32 offset);
    bool flash_erase_all();

    // Save/load modified flash sectors (.ngf)
    bool save_flash(const std::string& save_path) const;
    bool load_flash(const std::string& save_path);
    bool import_raw(const u8* data, u32 len);

    struct RomPatch { u32 address; u8 value; s16 compare; };
    void set_rom_patches(std::vector<RomPatch> patches) { patches_ = std::move(patches); }
    void clear_rom_patches() { patches_.clear(); }
    bool is_dirty() const { return dirty_; }
    void clear_dirty() { dirty_ = false; }

    u32 size() const { return static_cast<u32>(rom_.size()); }
    const u8* data() const { return rom_.data(); }

    void serialize(std::vector<u8>& out) const;
    bool deserialize(const u8*& ptr, const u8* end);

private:
    void update_fast_cache();
    void parse_header();
    u32 manufacturer_id() const { return 0x98; } // Toshiba / AMD compatible
    u32 device_id() const;
    u32 map_offset(u32 offset) const;

    std::vector<u8> rom_;
    const u8* rom_ptr_ = nullptr;
    u32 rom_mask_ = 0;
    CartHeader header_;
    std::string path_;

    // AMD Flash command state machine
    mutable FlashMode flash_mode_ = FlashMode::Read;
    u8 cmd_seq_ = 0;
    bool dirty_ = false;
    std::vector<RomPatch> patches_;
};

} // namespace cipherngp
