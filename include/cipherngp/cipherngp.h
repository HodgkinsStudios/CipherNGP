#ifndef CIPHERNGP_C_API_H
#define CIPHERNGP_C_API_H

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32) && defined(CIPHERNGP_BUILD)
#  define CIPHERNGP_API __declspec(dllexport)
#elif defined(_WIN32)
#  define CIPHERNGP_API __declspec(dllimport)
#elif defined(__GNUC__)
#  define CIPHERNGP_API __attribute__((visibility("default")))
#else
#  define CIPHERNGP_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Public ABI v1: opaque handles and fixed-width C types only. */
#define CIPHERNGP_ABI_VERSION 1u
#define CIPHERNGP_WIDTH       160u
#define CIPHERNGP_HEIGHT      152u
#define CIPHERNGP_AUDIO_RATE  44100u

typedef struct cipherngp_handle cipherngp_handle;

enum cipherngp_button {
    CIPHERNGP_UP     = 0,
    CIPHERNGP_DOWN   = 1,
    CIPHERNGP_LEFT   = 2,
    CIPHERNGP_RIGHT  = 3,
    CIPHERNGP_A      = 4,
    CIPHERNGP_B      = 5,
    CIPHERNGP_OPTION = 6,
    CIPHERNGP_POWER  = 7
};

enum cipherngp_console_mode {
    CIPHERNGP_MODE_AUTO  = -1,
    CIPHERNGP_MODE_MONO  =  0,
    CIPHERNGP_MODE_COLOR =  1
};

typedef struct cipherngp_cpu_state {
    uint32_t pc;
    uint32_t sp;
    uint32_t xwa, xbc, xde, xhl;
    uint32_t xix, xiy, xiz;
    uint16_t sr;
    uint8_t  halted;
    uint8_t  reserved;
    uint64_t total_cycles;
} cipherngp_cpu_state;

typedef struct cipherngp_rom_patch {
    uint32_t address; /* Full 24-bit cart address (e.g. 0x200000+) or cart offset */
    uint8_t  value;
    int16_t  compare; /* -1 to always apply, or 0..255 to match original byte */
} cipherngp_rom_patch;

/* Lifecycle */
CIPHERNGP_API uint32_t          cipherngp_abi_version(void);
CIPHERNGP_API cipherngp_handle* cipherngp_create(void);
CIPHERNGP_API void              cipherngp_destroy(cipherngp_handle* h);
CIPHERNGP_API void              cipherngp_reset(cipherngp_handle* h);

/* ROM & BIOS loading */
CIPHERNGP_API int cipherngp_load_rom(cipherngp_handle* h, const char* utf8_path,
                                     char* error, size_t error_len);
CIPHERNGP_API int cipherngp_load_rom_memory(cipherngp_handle* h, const uint8_t* data, size_t size,
                                            const char* name, char* error, size_t error_len);
CIPHERNGP_API int cipherngp_load_bios(cipherngp_handle* h, const char* utf8_path,
                                      char* error, size_t error_len);
CIPHERNGP_API int cipherngp_has_rom(const cipherngp_handle* h);
CIPHERNGP_API int cipherngp_has_bios(const cipherngp_handle* h);

/* Cartridge metadata */
CIPHERNGP_API const char* cipherngp_get_rom_title(const cipherngp_handle* h);
CIPHERNGP_API uint16_t    cipherngp_get_rom_catalog_id(const cipherngp_handle* h);
CIPHERNGP_API uint32_t    cipherngp_get_rom_entry_point(const cipherngp_handle* h);
CIPHERNGP_API size_t      cipherngp_get_rom_size(const cipherngp_handle* h);

/* Hardware mode override (AUTO=-1, MONO=0, COLOR=1). Resets machine on change. */
CIPHERNGP_API int cipherngp_set_console_mode(cipherngp_handle* h, int mode);
CIPHERNGP_API int cipherngp_get_console_mode(const cipherngp_handle* h);
CIPHERNGP_API int cipherngp_get_active_mode(const cipherngp_handle* h); /* 0=Mono, 1=Color */

/* Host audio mask: bit0=Tone0, bit1=Tone1, bit2=Tone2, bit3=Noise, bit4=DACs. */
CIPHERNGP_API int      cipherngp_set_audio_mask(cipherngp_handle* h, unsigned mask);
CIPHERNGP_API unsigned cipherngp_get_audio_mask(const cipherngp_handle* h);
CIPHERNGP_API void     cipherngp_set_audio_muted(cipherngp_handle* h, int muted);
CIPHERNGP_API int      cipherngp_is_audio_muted(const cipherngp_handle* h);

/* Host cheat patches (cartridge ROM reads only; cleared on ROM load; not serialized). */
CIPHERNGP_API int cipherngp_set_rom_patches(cipherngp_handle* h,
                                            const cipherngp_rom_patch* patches,
                                            size_t count);

/* Pause & Input */
CIPHERNGP_API void    cipherngp_set_paused(cipherngp_handle* h, int paused);
CIPHERNGP_API int     cipherngp_get_paused(const cipherngp_handle* h);
CIPHERNGP_API void    cipherngp_set_button(cipherngp_handle* h, int button, int pressed);
CIPHERNGP_API void    cipherngp_set_input_state(cipherngp_handle* h, uint8_t mask);
CIPHERNGP_API uint8_t cipherngp_get_input_state(const cipherngp_handle* h);
CIPHERNGP_API void    cipherngp_clear_inputs(cipherngp_handle* h);

/* Execution */
CIPHERNGP_API int      cipherngp_step_cpu(cipherngp_handle* h);
CIPHERNGP_API int      cipherngp_run_frame(cipherngp_handle* h);
CIPHERNGP_API uint64_t cipherngp_frame_count(const cipherngp_handle* h);

/* Video: 160x152 ARGB8888 (0xAARRGGBB), library-owned pointer. */
CIPHERNGP_API const uint32_t* cipherngp_framebuffer(const cipherngp_handle* h,
                                                    uint32_t* width, uint32_t* height);

/* Audio: 44100 Hz interleaved stereo int16_t (L, R, L, R...). Count is stereo frames. */
CIPHERNGP_API size_t cipherngp_audio_available(const cipherngp_handle* h);
CIPHERNGP_API size_t cipherngp_read_audio(cipherngp_handle* h, int16_t* output,
                                          size_t max_stereo_frames);

/* Save States (binary snapshot, ROM bytes not embedded). */
CIPHERNGP_API size_t cipherngp_state_size(const cipherngp_handle* h);
CIPHERNGP_API size_t cipherngp_save_state(const cipherngp_handle* h,
                                          uint8_t* output, size_t capacity);
CIPHERNGP_API int    cipherngp_load_state(cipherngp_handle* h, const uint8_t* input, size_t size,
                                          char* error, size_t error_capacity);

/* Flash SRAM/ROM persistence export & import (frontends own file I/O). */
CIPHERNGP_API size_t cipherngp_sram_size(const cipherngp_handle* h);
CIPHERNGP_API size_t cipherngp_copy_sram(const cipherngp_handle* h,
                                         uint8_t* out, size_t capacity);
CIPHERNGP_API int    cipherngp_import_sram(cipherngp_handle* h,
                                           const uint8_t* data, size_t length);

/* Direct Memory & CPU Inspection */
CIPHERNGP_API uint8_t cipherngp_read_memory(const cipherngp_handle* h, uint32_t address);
CIPHERNGP_API void    cipherngp_write_memory(cipherngp_handle* h, uint32_t address, uint8_t value);
CIPHERNGP_API void    cipherngp_get_cpu_state(const cipherngp_handle* h,
                                              cipherngp_cpu_state* output);

#ifdef __cplusplus
}
#endif

#endif /* CIPHERNGP_C_API_H */
