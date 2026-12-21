#pragma once
#include "cipherngp/cipherngp.h"
#include "DataPaths.hpp"
#include <zlib.h>
#include <algorithm>
#include <cstdlib>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>
#include <unistd.h>

namespace ngpui {
namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;

inline Bytes readFile(const fs::path& p, size_t limit = 64 * 1024 * 1024) {
    std::error_code ec;
    auto n = fs::file_size(p, ec);
    if (ec || !n || n > limit) return {};
    Bytes b(static_cast<size_t>(n));
    std::ifstream f(p, std::ios::binary);
    if (!f.read(reinterpret_cast<char*>(b.data()), static_cast<std::streamsize>(b.size()))) return {};
    return b;
}

inline bool atomicWrite(const fs::path& p, const Bytes& b) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    if (ec) return false;
    std::string tmp = p.string() + ".tmp-XXXXXX";
    int fd = mkstemp(tmp.data());
    if (fd < 0) return false;
    FILE* f = fdopen(fd, "wb");
    bool ok = false;
    if (f) {
        bool written = fwrite(b.data(), 1, b.size(), f) == b.size();
        bool flushed = fflush(f) == 0;
        bool closed = fclose(f) == 0;
        ok = written && flushed && closed;
    } else {
        close(fd);
    }
    if (ok) {
        fs::rename(tmp, p, ec);
        ok = !ec;
    }
    if (!ok) fs::remove(tmp, ec);
    return ok;
}

inline bool atomicText(const fs::path& p, const std::string& t) {
    return atomicWrite(p, Bytes(t.begin(), t.end()));
}

inline std::string hex(unsigned x, int width) {
    std::ostringstream o;
    o << std::hex << std::uppercase << std::setw(width) << std::setfill('0') << x;
    return o.str();
}

inline std::string safeName(std::string s) {
    for (char& c : s) {
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '-' && c != '_') c = '_';
    }
    if (s.size() > 96) s.resize(96);
    return s.empty() ? "NGP" : s;
}

inline std::string romIdentity(const fs::path& p) {
    auto b = readFile(p);
    if (b.empty()) return safeName(p.stem().string());
    return safeName(p.stem().string()) + "-" + hex(static_cast<unsigned>(::crc32(0, b.data(), b.size())), 8);
}

inline Bytes snapshot(cipherngp_handle* h) {
    size_t n = cipherngp_state_size(h);
    if (!n || n > 8 * 1024 * 1024) return {};
    Bytes b(n);
    size_t got = cipherngp_save_state(h, b.data(), b.size());
    if (!got) return {};
    b.resize(got);
    return b;
}

inline bool restore(cipherngp_handle* h, const Bytes& b, std::string& err) {
    char e[512]{};
    bool ok = !b.empty() && cipherngp_load_state(h, b.data(), b.size(), e, sizeof(e));
    err = ok ? "" : (*e ? e : "Invalid or missing state");
    return ok;
}

inline void put32(Bytes& b, uint32_t v) {
    for (int i = 0; i < 4; ++i) b.push_back(static_cast<uint8_t>(v >> (8 * i)));
}

inline uint32_t get32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

inline bool hexNumber(const std::string& s, unsigned& value) {
    if (s.empty() || s.size() > 8) return false;
    value = 0;
    for (unsigned char c : s) {
        unsigned d = (c >= '0' && c <= '9') ? c - '0' :
                     (c >= 'a' && c <= 'f') ? c - 'a' + 10 :
                     (c >= 'A' && c <= 'F') ? c - 'A' + 10 : 16;
        if (d > 15) return false;
        value = (value << 4) | d;
    }
    return true;
}

struct Cheat {
    bool ram = false;
    uint32_t address = 0;
    uint8_t value = 0;
    int compare = -1;
};

// Format: AAAAAA:VV (or AAAAAA:VV:CC for compare ROM patch)
inline bool parseCheat(std::string s, Cheat& c) {
    s.erase(std::remove_if(s.begin(), s.end(), [](unsigned char ch) { return ch == ' ' || ch == '-'; }), s.end());
    std::vector<std::string> parts;
    std::stringstream ss(s);
    std::string tok;
    while (std::getline(ss, tok, ':')) parts.push_back(tok);
    if (parts.size() != 2 && parts.size() != 3) return false;
    unsigned addr = 0, val = 0, cmp = 0;
    if (!hexNumber(parts[0], addr) || !hexNumber(parts[1], val)) return false;
    c = {};
    c.address = addr & 0xFFFFFFu;
    c.value = static_cast<uint8_t>(val & 0xFFu);
    c.ram = (c.address >= 0x004000u && c.address < 0x008000u);
    if (parts.size() == 3) {
        if (!hexNumber(parts[2], cmp)) return false;
        c.compare = static_cast<int>(cmp & 0xFFu);
    }
    return true;
}

struct HistoryEntry {
    Bytes state;
    size_t raw = 0;
    size_t cursor = 0;
};

// Zlib-compressed rewind ring buffer owned entirely by the frontend
class History {
    std::deque<HistoryEntry> q;
    size_t bytes = 0;
    static constexpr size_t limit = 64 * 1024 * 1024;
    static size_t cost(const HistoryEntry& e) { return e.state.size() + sizeof(e); }
public:
    size_t size() const { return q.size(); }
    void clear() { q.clear(); bytes = 0; }
    void push(cipherngp_handle* h, size_t cursor) {
        auto raw = snapshot(h);
        if (raw.empty()) return;
        HistoryEntry e;
        e.raw = raw.size();
        e.cursor = cursor;
        uLongf cap = compressBound(static_cast<uLong>(raw.size()));
        e.state.resize(cap);
        if (compress2(e.state.data(), &cap, raw.data(), static_cast<uLong>(raw.size()), 1) != Z_OK) return;
        e.state.resize(cap);
        e.state.shrink_to_fit();
        bytes += cost(e);
        q.push_back(std::move(e));
        while (q.size() > 600 || bytes > limit) {
            bytes -= cost(q.front());
            q.pop_front();
        }
    }
    bool pop(cipherngp_handle* h, size_t& cursor) {
        if (q.size() < 2) return false;
        auto& e = q[q.size() - 2];
        Bytes raw(e.raw);
        uLongf n = static_cast<uLongf>(e.raw);
        std::string err;
        if (uncompress(raw.data(), &n, e.state.data(), static_cast<uLong>(e.state.size())) != Z_OK ||
            n != e.raw || !restore(h, raw, err)) {
            clear();
            return false;
        }
        cursor = e.cursor;
        bytes -= cost(q.back());
        q.pop_back();
        return true;
    }
};

// TAS Movie recording/playback (CNGPTAS1 format with CRC32)
struct Movie {
    Bytes start;
    std::vector<uint8_t> frames; // 1 byte NGP input state per frame
};

inline Bytes encodeMovie(const Movie& m) {
    Bytes b{'C', 'N', 'G', 'P', 'T', 'A', 'S', '1'};
    put32(b, static_cast<uint32_t>(m.start.size()));
    put32(b, static_cast<uint32_t>(m.frames.size()));
    b.insert(b.end(), m.start.begin(), m.start.end());
    b.insert(b.end(), m.frames.begin(), m.frames.end());
    put32(b, static_cast<uint32_t>(::crc32(0, b.data(), b.size())));
    return b;
}

inline bool decodeMovie(const Bytes& b, Movie& m) {
    if (b.size() < 20 || std::string(reinterpret_cast<const char*>(b.data()), 8) != "CNGPTAS1") return false;
    uint32_t n = get32(b.data() + 8);
    uint32_t f = get32(b.data() + 12);
    if (!n || n > 8 * 1024 * 1024 || f > 1000000) return false;
    if (uint64_t(n) + uint64_t(f) + 20 != b.size()) return false;
    if (get32(b.data() + b.size() - 4) != static_cast<uint32_t>(::crc32(0, b.data(), b.size() - 4))) return false;
    Movie v;
    v.start.assign(b.begin() + 16, b.begin() + 16 + n);
    v.frames.assign(b.begin() + 16 + n, b.end() - 4);
    m = std::move(v);
    return true;
}

// Lightweight ZIP ROM extractor using zlib (handles stored + deflated .ngp/.ngc/.npc)
inline bool readRomFromZip(const fs::path& zipPath, Bytes& outBytes, std::string& outName) {
    auto data = readFile(zipPath, 32 * 1024 * 1024);
    if (data.size() < 22) return false;
    size_t pos = 0;
    while (pos + 30 <= data.size()) {
        if (get32(&data[pos]) != 0x04034B50u) break; // Local file header signature
        const uint16_t method = uint16_t(data[pos + 8] | (data[pos + 9] << 8));
        const uint32_t compSz = get32(&data[pos + 18]);
        const uint32_t uncompSz = get32(&data[pos + 22]);
        const uint16_t nameLen = uint16_t(data[pos + 26] | (data[pos + 27] << 8));
        const uint16_t extraLen = uint16_t(data[pos + 28] | (data[pos + 29] << 8));
        const size_t nameOff = pos + 30;
        const size_t dataOff = nameOff + nameLen + extraLen;
        if (dataOff + compSz > data.size()) break;
        std::string fname(reinterpret_cast<const char*>(&data[nameOff]), nameLen);
        std::string lower = fname;
        std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        if (lower.size() > 4 && (lower.ends_with(".ngp") || lower.ends_with(".ngc") || lower.ends_with(".npc"))) {
            outName = fname;
            if (method == 0) {
                outBytes.assign(data.begin() + dataOff, data.begin() + dataOff + compSz);
                return true;
            }
            if (method == 8 && uncompSz > 0 && uncompSz <= 8 * 1024 * 1024) {
                outBytes.resize(uncompSz);
                z_stream zs{};
                zs.next_in = &data[dataOff];
                zs.avail_in = compSz;
                zs.next_out = outBytes.data();
                zs.avail_out = uncompSz;
                if (inflateInit2(&zs, -MAX_WBITS) == Z_OK) {
                    int rc = inflate(&zs, Z_FINISH);
                    inflateEnd(&zs);
                    if (rc == Z_STREAM_END) return true;
                }
            }
            return false;
        }
        pos = dataOff + compSz;
    }
    return false;
}

} // namespace ngpui
