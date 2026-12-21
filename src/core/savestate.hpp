#pragma once

#include "types.hpp"

namespace cipherngp {

class System;

struct SaveState {
    static constexpr u32 kMagic   = 0x50474E43u; // "CNGP"
    static constexpr u32 kVersion = 1;

    static bool save_to_memory(const System& sys, std::vector<u8>& out);
    static bool load_from_memory(System& sys, const std::vector<u8>& data);

    static bool save_to_file(const System& sys, const std::string& path);
    static bool load_from_file(System& sys, const std::string& path);
};

} // namespace cipherngp
