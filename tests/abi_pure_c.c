#include "cipherngp/cipherngp.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    assert(cipherngp_abi_version() == CIPHERNGP_ABI_VERSION);

    cipherngp_handle* h = cipherngp_create();
    assert(h != NULL);
    assert(cipherngp_has_rom(h) == 0);

    /* Minimal valid NGPC ROM */
    uint8_t rom[0x10000];
    memset(rom, 0xFF, sizeof(rom));
    rom[0x1C] = 0x40; rom[0x1D] = 0x00; rom[0x1E] = 0x20; rom[0x1F] = 0x00;
    rom[0x23] = 0x10; /* Color */
    memcpy(&rom[0x24], "ABI_C_TEST  ", 12);
    rom[0x40] = 0x05; /* HALT */

    char err[256] = {0};
    assert(cipherngp_load_rom_memory(h, rom, sizeof(rom), "abi_test.ngc", err, sizeof(err)) == 1);
    assert(cipherngp_has_rom(h) == 1);
    assert(strcmp(cipherngp_get_rom_title(h), "ABI_C_TEST") == 0);
    assert(cipherngp_get_active_mode(h) == CIPHERNGP_MODE_COLOR);

    /* Audio mask & mute */
    assert(cipherngp_set_audio_mask(h, 0x15) == 1);
    assert(cipherngp_get_audio_mask(h) == 0x15);
    cipherngp_set_audio_muted(h, 1);
    assert(cipherngp_is_audio_muted(h) == 1);
    cipherngp_set_audio_muted(h, 0);

    /* ROM cheat patch overlay */
    cipherngp_rom_patch patch = { 0x200100u, 0x55u, 0xFF };
    assert(cipherngp_set_rom_patches(h, &patch, 1) == 1);
    assert(cipherngp_read_memory(h, 0x200100u) == 0x55u);
    assert(cipherngp_set_rom_patches(h, NULL, 0) == 1);
    assert(cipherngp_read_memory(h, 0x200100u) == 0xFFu);

    /* Run 2 frames & inspect video + audio */
    assert(cipherngp_run_frame(h) == 1);
    assert(cipherngp_run_frame(h) == 1);
    assert(cipherngp_frame_count(h) == 2);

    uint32_t w = 0, ht = 0;
    const uint32_t* fb = cipherngp_framebuffer(h, &w, &ht);
    assert(fb != NULL && w == CIPHERNGP_WIDTH && ht == CIPHERNGP_HEIGHT);

    int16_t pcm[256 * 2];
    size_t got = cipherngp_read_audio(h, pcm, 256);
    assert(got > 0);

    /* Save state round-trip through C ABI */
    size_t st_sz = cipherngp_state_size(h);
    assert(st_sz > 10000);
    uint8_t* st_buf = (uint8_t*)malloc(st_sz);
    assert(st_buf != NULL);
    assert(cipherngp_save_state(h, st_buf, st_sz) == st_sz);
    assert(cipherngp_load_state(h, st_buf, st_sz, err, sizeof(err)) == 1);
    free(st_buf);

    /* CPU state snapshot */
    cipherngp_cpu_state cpu;
    cipherngp_get_cpu_state(h, &cpu);
    assert(cpu.halted == 1);

    cipherngp_destroy(h);
    printf("[PASS] Pure C ABI shared library test (libcipherngp.so.%u)\n", CIPHERNGP_ABI_VERSION);
    return 0;
}
