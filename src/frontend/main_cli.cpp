#include "core/system.hpp"
#include "core/logger.hpp"

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>

namespace {
void print_usage(const char* prog) {
    std::cout << "CipherNGP - Neo Geo Pocket / NGPC Emulator (Headless CLI)\n"
              << "Usage: " << prog << " [options] <rom.ngp|rom.ngc>\n\n"
              << "Options:\n"
              << "  --bios <path>       Load real 64 KB NGP/NGPC BIOS ROM\n"
              << "  --frames <N>        Run N frames and exit (default: 60)\n"
              << "  --screenshot <ppm>  Save final framebuffer as PPM image\n"
              << "  --quiet             Reduce logging output\n"
              << "  -h, --help          Show this help\n";
}
} // namespace

int main(int argc, char** argv) {
    std::string rom_path;
    std::string bios_path;
    std::string screenshot_path;
    int frames = 60;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "-h" || arg == "--help") {
            print_usage(argv[0]);
            return 0;
        } else if (arg == "--bios" && i + 1 < argc) {
            bios_path = argv[++i];
        } else if (arg == "--frames" && i + 1 < argc) {
            frames = std::max(1, std::atoi(argv[++i]));
        } else if (arg == "--screenshot" && i + 1 < argc) {
            screenshot_path = argv[++i];
        } else if (arg == "--quiet") {
            cipherngp::Logger::set_level(cipherngp::LogLevel::Error);
        } else if (!arg.empty() && arg[0] != '-') {
            rom_path = arg;
        } else {
            std::cerr << "Unknown option: " << arg << "\n";
            print_usage(argv[0]);
            return 1;
        }
    }

    if (rom_path.empty()) {
        print_usage(argv[0]);
        return 1;
    }

    cipherngp::System sys;
    if (!bios_path.empty()) {
        sys.load_bios(bios_path);
    }
    if (!sys.load_rom(rom_path)) {
        std::cerr << "Failed to load ROM: " << rom_path << "\n";
        return 1;
    }

    const auto start = std::chrono::steady_clock::now();
    for (int f = 0; f < frames; ++f) {
        sys.run_frame();
    }
    const auto end = std::chrono::steady_clock::now();
    const double secs = std::chrono::duration<double>(end - start).count();

    std::cout << "CipherNGP finished " << frames << " frames in "
              << secs << "s (" << (secs > 0 ? frames / secs : 0.0) << " FPS)\n"
              << "Title: " << sys.cartridge().header().title
              << " | PC: 0x" << std::hex << sys.cpu().pc()
              << " | Total cycles: " << std::dec << sys.cpu().total_cycles() << "\n";

    if (!screenshot_path.empty()) {
        if (sys.save_screenshot_ppm(screenshot_path)) {
            std::cout << "Saved screenshot: " << screenshot_path << "\n";
        } else {
            std::cerr << "Failed to save screenshot: " << screenshot_path << "\n";
            return 1;
        }
    }

    return 0;
}
