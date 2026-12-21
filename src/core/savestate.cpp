#include "savestate.hpp"
#include "system.hpp"
#include <fstream>
#include <cstring>

namespace cipherngp {

bool SaveState::save_to_memory(const System& sys, std::vector<u8>& out) {
    out.clear();
    out.reserve(65536);

    auto w32 = [&](u32 v) {
        for (int i = 0; i < 4; ++i) out.push_back(static_cast<u8>((v >> (i * 8)) & 0xFF));
    };

    w32(kMagic);
    w32(kVersion);
    w32(static_cast<u32>(sys.frame_count() & 0xFFFFFFFFu));
    w32(static_cast<u32>((sys.frame_count() >> 32) & 0xFFFFFFFFu));

    sys.cpu().serialize(out);
    sys.z80().serialize(out);
    sys.bus().serialize(out);
    sys.k2ge().serialize(out);
    sys.apu().serialize(out);
    sys.timers().serialize(out);
    sys.interrupts().serialize(out);
    sys.rtc().serialize(out);
    sys.cartridge().serialize(out);
    return true;
}

bool SaveState::load_from_memory(System& sys, const std::vector<u8>& data) {
    if (data.size() < 16) return false;
    const u8* ptr = data.data();
    const u8* end = ptr + data.size();

    auto r32 = [&]() -> u32 {
        u32 v = 0;
        for (int i = 0; i < 4; ++i) v |= static_cast<u32>(*ptr++) << (i * 8);
        return v;
    };

    const u32 magic = r32();
    const u32 version = r32();
    if (magic != kMagic || version != kVersion) return false;

    const u32 fc_lo = r32();
    const u32 fc_hi = r32();
    sys.set_frame_count(static_cast<u64>(fc_lo) | (static_cast<u64>(fc_hi) << 32));

    if (!sys.cpu().deserialize(ptr, end)) return false;
    if (!sys.z80().deserialize(ptr, end)) return false;
    if (!sys.bus().deserialize(ptr, end)) return false;
    if (!sys.k2ge().deserialize(ptr, end)) return false;
    if (!sys.apu().deserialize(ptr, end)) return false;
    if (!sys.timers().deserialize(ptr, end)) return false;
    if (!sys.interrupts().deserialize(ptr, end)) return false;
    if (!sys.rtc().deserialize(ptr, end)) return false;
    if (!sys.cartridge().deserialize(ptr, end)) return false;
    return true;
}

bool SaveState::save_to_file(const System& sys, const std::string& path) {
    std::vector<u8> buf;
    if (!save_to_memory(sys, buf)) return false;
    std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
    if (!ofs) return false;
    ofs.write(reinterpret_cast<const char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
    return ofs.good();
}

bool SaveState::load_from_file(System& sys, const std::string& path) {
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs) return false;
    const auto sz = ifs.tellg();
    if (sz < 16 || sz > 16 * 1024 * 1024) return false;
    ifs.seekg(0, std::ios::beg);
    std::vector<u8> buf(static_cast<std::size_t>(sz));
    if (!ifs.read(reinterpret_cast<char*>(buf.data()), sz)) return false;
    return load_from_memory(sys, buf);
}

} // namespace cipherngp
