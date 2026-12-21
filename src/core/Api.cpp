#include "cipherngp/cipherngp.h"
#include "core/system.hpp"
#include "core/savestate.hpp"

#include <cstring>
#include <cstdio>
#include <new>
#include <vector>

struct cipherngp_handle {
    cipherngp::System sys;
    bool paused = false;
    int mode_override = CIPHERNGP_MODE_AUTO;
};

namespace {
void write_err(char* dst, size_t cap, const char* msg) {
    if (!dst || cap == 0) return;
    std::snprintf(dst, cap, "%s", msg ? msg : "error");
}
} // namespace

extern "C" {

uint32_t cipherngp_abi_version(void) {
    return CIPHERNGP_ABI_VERSION;
}

cipherngp_handle* cipherngp_create(void) {
    return new (std::nothrow) cipherngp_handle();
}

void cipherngp_destroy(cipherngp_handle* h) {
    delete h;
}

void cipherngp_reset(cipherngp_handle* h) {
    if (!h) return;
    h->sys.reset();
}

int cipherngp_load_rom(cipherngp_handle* h, const char* utf8_path,
                       char* error, size_t error_len) {
    if (!h || !utf8_path || !*utf8_path) {
        write_err(error, error_len, "Invalid ROM path");
        return 0;
    }
    if (!h->sys.load_rom(utf8_path)) {
        write_err(error, error_len, "Failed to load ROM file");
        return 0;
    }
    h->sys.cartridge().clear_rom_patches();
    return 1;
}

int cipherngp_load_rom_memory(cipherngp_handle* h, const uint8_t* data, size_t size,
                              const char* name, char* error, size_t error_len) {
    if (!h || !data || size == 0) {
        write_err(error, error_len, "Invalid ROM buffer");
        return 0;
    }
    std::vector<cipherngp::u8> buf(data, data + size);
    if (!h->sys.load_rom_memory(buf, (name && *name) ? name : "memory.ngp")) {
        write_err(error, error_len, "Failed to load ROM from memory");
        return 0;
    }
    h->sys.cartridge().clear_rom_patches();
    return 1;
}

int cipherngp_load_bios(cipherngp_handle* h, const char* utf8_path,
                        char* error, size_t error_len) {
    if (!h || !utf8_path || !*utf8_path) {
        write_err(error, error_len, "Invalid BIOS path");
        return 0;
    }
    if (!h->sys.load_bios(utf8_path)) {
        write_err(error, error_len, "Failed to load 64 KiB NGP BIOS");
        return 0;
    }
    return 1;
}

int cipherngp_has_rom(const cipherngp_handle* h) {
    return (h && h->sys.is_rom_loaded()) ? 1 : 0;
}

int cipherngp_has_bios(const cipherngp_handle* h) {
    return (h && h->sys.bus().has_real_bios()) ? 1 : 0;
}

const char* cipherngp_get_rom_title(const cipherngp_handle* h) {
    if (!h || !h->sys.is_rom_loaded()) return "";
    return h->sys.cartridge().header().title.c_str();
}

uint16_t cipherngp_get_rom_catalog_id(const cipherngp_handle* h) {
    if (!h || !h->sys.is_rom_loaded()) return 0;
    return h->sys.cartridge().header().catalog_id;
}

uint32_t cipherngp_get_rom_entry_point(const cipherngp_handle* h) {
    if (!h || !h->sys.is_rom_loaded()) return 0;
    return h->sys.cartridge().header().entry_point;
}

size_t cipherngp_get_rom_size(const cipherngp_handle* h) {
    if (!h || !h->sys.is_rom_loaded()) return 0;
    return h->sys.cartridge().size();
}

int cipherngp_set_console_mode(cipherngp_handle* h, int mode) {
    if (!h) return 0;
    if (mode != CIPHERNGP_MODE_AUTO && mode != CIPHERNGP_MODE_MONO && mode != CIPHERNGP_MODE_COLOR) {
        return 0;
    }
    h->mode_override = mode;
    if (mode == CIPHERNGP_MODE_AUTO) {
        h->sys.clear_console_mode_override();
    } else {
        h->sys.set_console_mode_override(
            mode == CIPHERNGP_MODE_COLOR ? cipherngp::ConsoleMode::Color
                                         : cipherngp::ConsoleMode::Monochrome);
    }
    h->sys.reset();
    return 1;
}

int cipherngp_get_console_mode(const cipherngp_handle* h) {
    return h ? h->mode_override : CIPHERNGP_MODE_AUTO;
}

int cipherngp_get_active_mode(const cipherngp_handle* h) {
    if (!h) return CIPHERNGP_MODE_COLOR;
    return h->sys.k2ge().mode() == cipherngp::ConsoleMode::Color
        ? CIPHERNGP_MODE_COLOR : CIPHERNGP_MODE_MONO;
}

int cipherngp_set_audio_mask(cipherngp_handle* h, unsigned mask) {
    if (!h) return 0;
    h->sys.apu().set_channel_mask(static_cast<cipherngp::u8>(mask & 0x1Fu));
    return 1;
}

unsigned cipherngp_get_audio_mask(const cipherngp_handle* h) {
    return h ? static_cast<unsigned>(h->sys.apu().channel_mask()) : 0x1Fu;
}

void cipherngp_set_audio_muted(cipherngp_handle* h, int muted) {
    if (!h) return;
    h->sys.set_audio_muted(muted != 0);
}

int cipherngp_is_audio_muted(const cipherngp_handle* h) {
    return (h && h->sys.is_audio_muted()) ? 1 : 0;
}

int cipherngp_set_rom_patches(cipherngp_handle* h,
                              const cipherngp_rom_patch* patches,
                              size_t count) {
    if (!h) return 0;
    std::vector<cipherngp::Cartridge::RomPatch> list;
    if (patches && count > 0) {
        list.reserve(count);
        for (size_t i = 0; i < count; ++i) {
            list.push_back({patches[i].address, patches[i].value, patches[i].compare});
        }
    }
    h->sys.cartridge().set_rom_patches(std::move(list));
    return 1;
}

void cipherngp_set_paused(cipherngp_handle* h, int paused) {
    if (!h) return;
    h->paused = (paused != 0);
}

int cipherngp_get_paused(const cipherngp_handle* h) {
    return (h && h->paused) ? 1 : 0;
}

void cipherngp_set_button(cipherngp_handle* h, int button, int pressed) {
    if (!h || button < 0 || button > 7) return;
    h->sys.set_button(static_cast<cipherngp::Button>(1u << button), pressed != 0);
}

void cipherngp_set_input_state(cipherngp_handle* h, uint8_t mask) {
    if (!h) return;
    h->sys.set_input_state(mask);
}

uint8_t cipherngp_get_input_state(const cipherngp_handle* h) {
    return h ? h->sys.input().state() : 0;
}

void cipherngp_clear_inputs(cipherngp_handle* h) {
    if (!h) return;
    h->sys.set_input_state(0);
}

int cipherngp_step_cpu(cipherngp_handle* h) {
    if (!h) return 0;
    return h->sys.cpu().step();
}

int cipherngp_run_frame(cipherngp_handle* h) {
    if (!h || h->paused) return 0;
    h->sys.run_frame();
    return 1;
}

uint64_t cipherngp_frame_count(const cipherngp_handle* h) {
    return h ? h->sys.frame_count() : 0;
}

const uint32_t* cipherngp_framebuffer(const cipherngp_handle* h,
                                      uint32_t* width, uint32_t* height) {
    if (width) *width = CIPHERNGP_WIDTH;
    if (height) *height = CIPHERNGP_HEIGHT;
    if (!h) return nullptr;
    return h->sys.framebuffer();
}

size_t cipherngp_audio_available(const cipherngp_handle* h) {
    return h ? h->sys.apu().samples_available() : 0;
}

size_t cipherngp_read_audio(cipherngp_handle* h, int16_t* output,
                            size_t max_stereo_frames) {
    if (!h || !output || max_stereo_frames == 0) return 0;
    return h->sys.read_audio(output, max_stereo_frames);
}

size_t cipherngp_state_size(const cipherngp_handle* h) {
    if (!h) return 0;
    std::vector<cipherngp::u8> tmp;
    if (!cipherngp::SaveState::save_to_memory(h->sys, tmp)) return 0;
    return tmp.size();
}

size_t cipherngp_save_state(const cipherngp_handle* h, uint8_t* output, size_t capacity) {
    if (!h || !output || capacity == 0) return 0;
    std::vector<cipherngp::u8> tmp;
    if (!cipherngp::SaveState::save_to_memory(h->sys, tmp)) return 0;
    if (tmp.size() > capacity) return 0;
    std::memcpy(output, tmp.data(), tmp.size());
    return tmp.size();
}

int cipherngp_load_state(cipherngp_handle* h, const uint8_t* input, size_t size,
                         char* error, size_t error_capacity) {
    if (!h || !input || size == 0) {
        write_err(error, error_capacity, "Invalid save state buffer");
        return 0;
    }
    std::vector<cipherngp::u8> tmp(input, input + size);
    if (!cipherngp::SaveState::load_from_memory(h->sys, tmp)) {
        write_err(error, error_capacity, "Corrupt or incompatible save state");
        return 0;
    }
    return 1;
}

size_t cipherngp_sram_size(const cipherngp_handle* h) {
    if (!h || !h->sys.is_rom_loaded()) return 0;
    return h->sys.cartridge().size();
}

size_t cipherngp_copy_sram(const cipherngp_handle* h, uint8_t* out, size_t capacity) {
    if (!h || !out || !h->sys.is_rom_loaded()) return 0;
    const size_t sz = h->sys.cartridge().size();
    if (capacity < sz) return 0;
    std::memcpy(out, h->sys.cartridge().data(), sz);
    return sz;
}

int cipherngp_import_sram(cipherngp_handle* h, const uint8_t* data, size_t length) {
    if (!h || !data || !h->sys.is_rom_loaded()) return 0;
    if (length != h->sys.cartridge().size()) return 0;
    return h->sys.cartridge().import_raw(data, static_cast<cipherngp::u32>(length)) ? 1 : 0;
}

uint8_t cipherngp_read_memory(const cipherngp_handle* h, uint32_t address) {
    return h ? h->sys.bus().read8(address) : 0xFF;
}

void cipherngp_write_memory(cipherngp_handle* h, uint32_t address, uint8_t value) {
    if (!h) return;
    h->sys.bus().write8(address, value);
}

void cipherngp_get_cpu_state(const cipherngp_handle* h, cipherngp_cpu_state* output) {
    if (!h || !output) return;
    const auto& c = h->sys.cpu();
    output->pc = c.pc();
    output->sp = c.xsp();
    output->xwa = c.xwa();
    output->xbc = c.xbc();
    output->xde = c.xde();
    output->xhl = c.xhl();
    output->xix = c.xix();
    output->xiy = c.xiy();
    output->xiz = c.xiz();
    output->sr = c.sr();
    output->halted = c.is_halted() ? 1 : 0;
    output->reserved = 0;
    output->total_cycles = c.total_cycles();
}

} // extern "C"
