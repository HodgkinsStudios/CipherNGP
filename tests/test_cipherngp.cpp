#include "core/system.hpp"
#include "core/logger.hpp"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <vector>

using namespace cipherngp;

namespace {

int g_tests_run = 0;
int g_tests_passed = 0;

#define CHECK(cond, msg) do { \
    if (!(cond)) { \
        std::cerr << "FAIL: " << msg << " (line " << __LINE__ << ")\n"; \
        return false; \
    } \
} while (0)

#define RUN_TEST(fn) do { \
    ++g_tests_run; \
    if (fn()) { \
        ++g_tests_passed; \
        std::cout << "[PASS] " << #fn << "\n"; \
    } else { \
        std::cout << "[FAIL] " << #fn << "\n"; \
    } \
} while (0)

std::vector<u8> make_test_rom(const std::string& title, u8 mode_byte = 0x10, std::size_t size = 0x10000) {
    std::vector<u8> rom(size, 0xFF);
    const char* copyright = " LICENSED BY CIPHERNGP";
    std::memcpy(rom.data(), copyright, std::strlen(copyright));
    // Entry point = 0x200040 (little-endian)
    rom[0x1C] = 0x40; rom[0x1D] = 0x00; rom[0x1E] = 0x20; rom[0x1F] = 0x00;
    rom[0x20] = 0x34; rom[0x21] = 0x12; // Catalog ID 0x1234
    rom[0x22] = 0x01;                   // Sub-catalog
    rom[0x23] = mode_byte;              // 0x10 = NGPC Color, 0x00 = NGP Mono
    std::memset(&rom[0x24], ' ', 12);
    std::memcpy(&rom[0x24], title.data(), std::min<std::size_t>(12, title.size()));
    return rom;
}

bool test_cartridge_header_and_flash() {
    Cartridge cart;
    auto rom = make_test_rom("CIPHERTEST", 0x10, 0x80000);
    // Put a writable byte at 0x200
    rom[0x200] = 0xFF;
    CHECK(cart.load_from_memory(rom, "test.ngc"), "load_from_memory");
    CHECK(cart.header().valid, "header valid");
    CHECK(cart.header().title == "CIPHERTEST", "title match");
    CHECK(cart.header().entry_point == 0x200040, "entry point match");
    CHECK(cart.header().catalog_id == 0x1234, "catalog id match");
    CHECK(cart.detected_mode() == ConsoleMode::Color, "detected color mode");

    // AMD Flash autoselect sequence
    cart.write8(0x5555, 0xAA);
    cart.write8(0x2AAA, 0x55);
    cart.write8(0x5555, 0x90);
    CHECK(cart.read8(0x00) == 0x98, "flash manufacturer id");
    CHECK(cart.read8(0x01) == 0xAB, "flash device id 4Mbit");
    cart.write8(0x00, 0xF0); // Reset to Read mode
    CHECK(cart.read8(0x200) == 0xFF, "back to read mode");

    // AMD Flash byte program
    cart.write8(0x5555, 0xAA);
    cart.write8(0x2AAA, 0x55);
    cart.write8(0x5555, 0xA0);
    cart.write8(0x200, 0x5A);
    CHECK(cart.read8(0x200) == 0x5A, "flash byte program");
    CHECK(cart.is_dirty(), "flash dirty flag set");

    // Sector erase restores 0xFF
    cart.write8(0x5555, 0xAA);
    cart.write8(0x2AAA, 0x55);
    cart.write8(0x5555, 0x80);
    cart.write8(0x5555, 0xAA);
    cart.write8(0x2AAA, 0x55);
    cart.write8(0x200, 0x30);
    CHECK(cart.read8(0x200) == 0xFF, "flash sector erase");
    return true;
}

bool test_bus_and_shared_ram() {
    System sys;
    auto rom = make_test_rom("BUStest");
    sys.load_rom_memory(rom);

    // Main RAM 16/32-bit read/write
    sys.bus().write32(0x004100, 0xDEADBEEFu);
    CHECK(sys.bus().read32(0x004100) == 0xDEADBEEFu, "Main RAM 32-bit RW");
    CHECK(sys.bus().read16(0x004100) == 0xBEEFu, "Main RAM little-endian low");
    CHECK(sys.bus().read16(0x004102) == 0xDEADu, "Main RAM little-endian high");

    // Shared Z80 RAM bridge
    sys.bus().write8(0x007042, 0x77);
    CHECK(sys.bus().z80_read8(0x0042) == 0x77, "TLCS -> Z80 shared RAM");
    sys.bus().z80_write8(0x0043, 0x99);
    CHECK(sys.bus().read8(0x007043) == 0x99, "Z80 -> TLCS shared RAM");

    // Input register mapping
    sys.set_button(Button::A, true);
    sys.set_button(Button::Right, true);
    const u8 in = sys.bus().read8(0x00B0);
    CHECK((in & static_cast<u8>(Button::A)) != 0, "Button A bit");
    CHECK((in & static_cast<u8>(Button::Right)) != 0, "Button Right bit");

    // Z80 comm latch
    sys.bus().write8(0x00BC, 0xC3);
    CHECK(sys.bus().z80_read8(0x8000) == 0xC3, "Z80 comm latch TLCS->Z80");
    return true;
}

bool test_tlcs900h_cpu() {
    System sys;
    auto rom = make_test_rom("TLCS900");
    // Program at 0x200040:
    u32 o = 0x40;
    rom[o++] = 0x21; rom[o++] = 0x10;                         // LD A, 0x10
    rom[o++] = 0xC9; rom[o++] = 0xC8; rom[o++] = 0x05;        // ADD A, 0x05 -> A=0x15
    rom[o++] = 0x30; rom[o++] = 0x34; rom[o++] = 0x12;        // LD WA, 0x1234
    rom[o++] = 0x28;                                          // PUSH WA
    rom[o++] = 0x49;                                          // POP BC -> BC=0x1234
    rom[o++] = 0x1C; rom[o++] = 0x80; rom[o++] = 0x00;        // CALL 0x0080 (skip)
    // Better: LD XHL, 0x004000; LD XDE, 0x004010; LD BC, 4; then check CALL/RET
    o = 0x40;
    rom[o++] = 0x21; rom[o++] = 0x10;                         // LD A, 0x10
    rom[o++] = 0xC9; rom[o++] = 0xC8; rom[o++] = 0x05;        // ADD A, 0x05 -> A=0x15
    rom[o++] = 0x30; rom[o++] = 0x34; rom[o++] = 0x12;        // LD WA, 0x1234
    rom[o++] = 0x28;                                          // PUSH WA
    rom[o++] = 0x49;                                          // POP BC -> BC=0x1234
    rom[o++] = 0x1D; rom[o++] = 0x60; rom[o++] = 0x00; rom[o++] = 0x20; // CALL 0x200060
    rom[o++] = 0x05;                                          // HALT
    // Subroutine at 0x200060:
    rom[0x60] = 0x40; rom[0x61] = 0x78; rom[0x62] = 0x56; rom[0x63] = 0x34; rom[0x64] = 0x12; // LD XWA, 0x12345678
    rom[0x65] = 0x0E;                                         // RET

    sys.load_rom_memory(rom);
    for (int i = 0; i < 20 && !sys.cpu().is_halted(); ++i) {
        sys.cpu().step();
    }
    CHECK(sys.cpu().is_halted(), "CPU halted cleanly after subroutine");
    CHECK(sys.cpu().reg16(1) == 0x1234, "PUSH WA / POP BC");
    CHECK(sys.cpu().xwa() == 0x12345678u, "CALL/RET executed LD XWA");
    CHECK(sys.cpu().pc() == 0x20004Fu, "PC at HALT+1");

    // Register bank switch (LDF 1)
    sys.cpu().set_pc(0x200080);
    sys.bus().write8(0x004200, 0x17); // LDF #1
    sys.bus().write8(0x004201, 0x01);
    sys.cpu().set_pc(0x004200);
    sys.cpu().wake_from_halt();
    sys.cpu().step();
    CHECK(sys.cpu().rfp() == 1, "LDF switched to bank 1");
    CHECK(sys.cpu().xwa() == 0u, "Bank 1 XWA starts at 0");
    return true;
}

bool test_z80_cpu() {
    System sys;
    auto rom = make_test_rom("Z80TEST");
    sys.load_rom_memory(rom);

    // Put a Z80 program in shared RAM (0x0000 - 0x00FF)
    u16 p = 0;
    auto emit = [&](u8 b) { sys.bus().z80_write8(p++, b); };
    emit(0x3E); emit(0x42);             // LD A, 0x42
    emit(0xC6); emit(0x0E);             // ADD A, 0x0E -> A = 0x50
    emit(0x21); emit(0x80); emit(0x00); // LD HL, 0x0080
    emit(0x11); emit(0x90); emit(0x00); // LD DE, 0x0090
    emit(0x01); emit(0x04); emit(0x00); // LD BC, 0x0004
    emit(0xED); emit(0xB0);             // LDIR
    emit(0xCB); emit(0xC7);             // SET 0, A -> A = 0x51
    emit(0x76);                         // HALT

    // Source bytes at 0x0080
    sys.bus().z80_write8(0x0080, 0x11);
    sys.bus().z80_write8(0x0081, 0x22);
    sys.bus().z80_write8(0x0082, 0x33);
    sys.bus().z80_write8(0x0083, 0x44);

    sys.z80().reset();
    for (int i = 0; i < 40 && !sys.z80().is_halted(); ++i) {
        sys.z80().step();
    }
    CHECK(sys.z80().is_halted(), "Z80 halted cleanly");
    CHECK((sys.z80().af() >> 8) == 0x51, "Z80 ADD + CB SET 0,A");
    CHECK(sys.bus().z80_read8(0x0090) == 0x11, "Z80 LDIR byte 0");
    CHECK(sys.bus().z80_read8(0x0093) == 0x44, "Z80 LDIR byte 3");
    CHECK(sys.z80().bc() == 0, "Z80 LDIR BC=0");

    // Test NMI jump to 0x0066
    sys.z80().trigger_nmi();
    sys.z80().step();
    CHECK(sys.z80().pc() == 0x0066, "Z80 NMI vector 0x0066");
    return true;
}

bool test_k2ge_color_and_sprite_render() {
    K2GE k2ge;
    k2ge.reset(ConsoleMode::Color);

    // Background color: palette 0 = pure red (BGR444: 0x000F)
    k2ge.write8(0x0118, 0x80); // enable BG color
    k2ge.write8(0x03E0, 0x0F); k2ge.write8(0x03E1, 0x00);

    // Plane 1 Palette 0, color 1 = bright green (BGR444: 0x00F0)
    k2ge.write8(0x0282, 0xF0); k2ge.write8(0x0283, 0x00);

    // Tile #1: solid color 1 (0x5555 = 01 01 01 01 01 01 01 01 per row)
    for (u32 row = 0; row < 8; ++row) {
        k2ge.write8(0x2010 + row * 2, 0x55);
        k2ge.write8(0x2010 + row * 2 + 1, 0x55);
    }
    // Place Tile #1 at Plane 1 (col 2, row 1) -> pixel (16..23, 8..15)
    const u32 map_addr = 0x1000 + (1 * 32 + 2) * 2;
    k2ge.write8(map_addr, 0x01);
    k2ge.write8(map_addr + 1, 0x00);

    // Sprite 0: Tile #1, color 2 = pure blue (BGR444: 0x0F00) at (40, 20), priority 3 (front)
    k2ge.write8(0x0204, 0x00); k2ge.write8(0x0205, 0x0F); // Sprite pal 0 color 2 = blue
    for (u32 row = 0; row < 8; ++row) {
        k2ge.write8(0x2020 + row * 2, 0xAA); // Tile #2 solid color 2
        k2ge.write8(0x2020 + row * 2 + 1, 0xAA);
    }
    k2ge.write8(0x0800, 0x02); // tile 2
    k2ge.write8(0x0801, 0x18); // priority 3 (bits 4-3 = 11)
    k2ge.write8(0x0802, 40);   // X
    k2ge.write8(0x0803, 20);   // Y
    k2ge.write8(0x0C00, 0x00); // palette 0

    for (int y = 0; y < constants::SCREEN_HEIGHT; ++y) {
        k2ge.begin_scanline(y);
        k2ge.render_scanline(y);
    }

    const u32* fb = k2ge.framebuffer();
    CHECK(fb[0] == 0xFFFF0000u, "BG pixel is red");
    CHECK(fb[10 * constants::SCREEN_WIDTH + 18] == 0xFF00FF00u, "Plane 1 tile pixel is green");
    CHECK(fb[22 * constants::SCREEN_WIDTH + 42] == 0xFF0000FFu, "Sprite pixel is blue");
    return true;
}

bool test_apu_psg_and_dac() {
    Apu apu;
    apu.reset();

    // Tone ch 0 on right/left, volume = 0 (loudest), period = 0x040
    apu.write_right(0x80 | 0x00); // latch ch0 tone low = 0
    apu.write_right(0x04);        // high 6 bits = 4 -> period = 64
    apu.write_right(0x90 | 0x00); // right ch0 vol = 0 (max)
    apu.write_left(0x90 | 0x00);  // left ch0 vol = 0 (max)

    // Step 1 frame of cycles
    apu.step(constants::CYCLES_PER_FRAME);
    CHECK(apu.samples_available() > 600, "APU produced ~735 stereo frames");

    std::vector<s16> pcm(1024 * 2, 0);
    const std::size_t got = apu.read_samples(pcm.data(), 1024);
    CHECK(got > 600, "read_samples returned expected frames");

    bool has_nonzero = false;
    for (std::size_t i = 0; i < got * 2; ++i) {
        if (pcm[i] != 0) { has_nonzero = true; break; }
    }
    CHECK(has_nonzero, "APU generated non-silent audio waveform");

    // Verify mute silences output
    apu.set_muted(true);
    apu.step(10000);
    const std::size_t m_got = apu.read_samples(pcm.data(), 256);
    CHECK(m_got > 0, "muted frames generated");
    CHECK(pcm[0] == 0 && pcm[1] == 0, "muted audio is silent");
    return true;
}

bool test_timers_and_interrupts() {
    Timers timers;
    InterruptController ints;
    timers.reset();
    ints.reset();

    // Enable Timer 0 external HBlank mode (T01MOD=0), compare=5, TRUN=0x01
    timers.write_reg(0x24, 0x00); // T0 external
    timers.write_reg(0x22, 5);    // TREG0 = 5
    timers.write_reg(0x20, 0x01); // run T0

    // Set Timer 0 interrupt priority to 5 (INTET01 = 0x73)
    ints.write_reg(0x73, 0x05);

    for (int i = 0; i < 4; ++i) {
        timers.pulse_hblank(ints);
        CHECK(!ints.is_pending(IntSource::Timer0), "T0 not yet triggered before compare");
    }
    timers.pulse_hblank(ints);
    CHECK(ints.is_pending(IntSource::Timer0), "T0 triggered on 5th HBlank");

    InterruptController::PendingInt pending{};
    CHECK(ints.peek_highest(0, pending), "Timer0 visible when IFF=0");
    CHECK(pending.source == IntSource::Timer0, "Highest source is Timer0");
    CHECK(pending.priority == 5, "Priority matches");
    CHECK(!ints.peek_highest(6, pending), "Timer0 masked when IFF=6");
    return true;
}

bool test_savestate_roundtrip() {
    System sys;
    auto rom = make_test_rom("SAVESTATE");
    sys.load_rom_memory(rom);

    sys.cpu().set_xwa(0xCAFEBABEu);
    sys.bus().write32(0x004500, 0x11223344u);
    sys.k2ge().write8(0x0032, 0x77);
    sys.set_frame_count(42);

    std::vector<u8> blob;
    CHECK(SaveState::save_to_memory(sys, blob), "save_to_memory succeeded");
    CHECK(blob.size() > 16000, "savestate blob has full state");

    // Mutate everything
    sys.cpu().set_xwa(0);
    sys.bus().write32(0x004500, 0);
    sys.k2ge().write8(0x0032, 0);
    sys.set_frame_count(0);

    CHECK(SaveState::load_from_memory(sys, blob), "load_from_memory succeeded");
    CHECK(sys.cpu().xwa() == 0xCAFEBABEu, "CPU XWA restored");
    CHECK(sys.bus().read32(0x004500) == 0x11223344u, "Main RAM restored");
    CHECK(sys.k2ge().read8(0x0032) == 0x77, "K2GE VRAM restored");
    CHECK(sys.frame_count() == 42, "Frame count restored");
    return true;
}

bool test_end_to_end_system_and_ppm() {
    System sys;
    auto rom = make_test_rom("E2E_DEMO", 0x10);
    // Tiny program that calls HLE BIOS SYSFONTSET (0xFFFE14), enables BG color, loops with HALT
    u32 o = 0x40;
    rom[o++] = 0x21; rom[o++] = 0x01;                               // LD A, 1 (fg color 1)
    rom[o++] = 0x1D; rom[o++] = 0x14; rom[o++] = 0xFE; rom[o++] = 0xFF; // CALL 0xFFFE14 (SYSFONTSET)
    rom[o++] = 0x05;                                                // HALT

    sys.load_rom_memory(rom);
    // Run 3 frames
    for (int f = 0; f < 3; ++f) {
        sys.run_frame();
    }
    CHECK(sys.frame_count() == 3, "3 frames executed");
    // Verify built-in font was loaded into Character RAM (0xA000+) by checking '!' glyph at tile 1 (0xA010)
    CHECK(sys.bus().read8(0xA010) != 0 || sys.bus().read8(0xA011) != 0, "SYSFONTSET loaded glyphs into VRAM");

    CHECK(sys.save_screenshot_ppm("/tmp/cipherngp_test.ppm"), "PPM screenshot saved");
    return true;
}

} // namespace

int main() {
    Logger::set_level(LogLevel::Warn);
    std::cout << "=== CipherNGP Test Suite ===\n";
    RUN_TEST(test_cartridge_header_and_flash);
    RUN_TEST(test_bus_and_shared_ram);
    RUN_TEST(test_tlcs900h_cpu);
    RUN_TEST(test_z80_cpu);
    RUN_TEST(test_k2ge_color_and_sprite_render);
    RUN_TEST(test_apu_psg_and_dac);
    RUN_TEST(test_timers_and_interrupts);
    RUN_TEST(test_savestate_roundtrip);
    RUN_TEST(test_end_to_end_system_and_ppm);
    std::cout << "Summary: " << g_tests_passed << "/" << g_tests_run << " tests passed.\n";
    return (g_tests_passed == g_tests_run) ? 0 : 1;
}
