#include "tlcs900h.hpp"
#include "bus.hpp"
#include "interrupts.hpp"
#include "bios_hle.hpp"
#include <utility>

namespace cipherngp {

namespace {
inline u32 mask_for(int sz) {
    if (sz == 0) return 0xFFu;
    if (sz == 1) return 0xFFFFu;
    return 0xFFFFFFFFu;
}
inline u32 sign_bit(int sz) {
    if (sz == 0) return 0x80u;
    if (sz == 1) return 0x8000u;
    return 0x80000000u;
}
inline int bits_for(int sz) {
    if (sz == 0) return 8;
    if (sz == 1) return 16;
    return 32;
}
} // namespace

Tlcs900h::Tlcs900h(Bus& bus, InterruptController& ints, BiosHle& bios)
    : bus_(bus), ints_(ints), bios_(bios) {}

void Tlcs900h::reset(u32 entry_pc) {
    for (auto& b : bank_) b.fill(0);
    ix_ = 0x00009800u;
    iy_ = 0;
    iz_ = 0;
    sp_ = 0x006C00; // Default top of Main RAM stack
    pc_ = entry_pc & 0xFFFFFFu;
    sr_ = 0xF800;   // SYSM=1, IFF=7, MAX=1, RFP=0
    f_prime_ = 0;
    halted_ = false;
    total_cycles_ = 0;
}

u32 Tlcs900h::reg32(int idx) const {
    switch (idx & 7) {
        case 0: case 1: case 2: case 3: return bank_[rfp()][idx & 3];
        case 4: return ix_;
        case 5: return iy_;
        case 6: return iz_;
        case 7: return sp_;
    }
    return 0;
}

void Tlcs900h::set_reg32(int idx, u32 val) {
    switch (idx & 7) {
        case 0: case 1: case 2: case 3: bank_[rfp()][idx & 3] = val; break;
        case 4: ix_ = val; break;
        case 5: iy_ = val; break;
        case 6: iz_ = val; break;
        case 7: sp_ = val; break;
    }
}

u16 Tlcs900h::reg16(int idx) const {
    return static_cast<u16>(reg32(idx) & 0xFFFFu);
}

void Tlcs900h::set_reg16(int idx, u16 val) {
    set_reg32(idx, (reg32(idx) & 0xFFFF0000u) | val);
}

// 3-bit short register code mapping (TLCS-900/H spec: 0=W, 1=A, 2=B, 3=C, 4=D, 5=E, 6=H, 7=L):
// even=high (W,B,D,H), odd=low (A,C,E,L) — matches get_ext_reg / set_ext_reg.
u8 Tlcs900h::get_r8_code(u8 code) const {
    const int pair = (code >> 1) & 3;
    const bool is_lo = (code & 1) == 1;
    const u16 w = reg16(pair);
    return is_lo ? static_cast<u8>(w & 0xFF) : static_cast<u8>(w >> 8);
}

void Tlcs900h::set_r8_code(u8 code, u8 val) {
    const int pair = (code >> 1) & 3;
    const bool is_lo = (code & 1) == 1;
    u16 w = reg16(pair);
    if (is_lo) w = static_cast<u16>((w & 0xFF00u) | val);
    else       w = static_cast<u16>((w & 0x00FFu) | (static_cast<u16>(val) << 8));
    set_reg16(pair, w);
}

u8 Tlcs900h::reg8(int idx) const { return get_r8_code(static_cast<u8>(idx & 7)); }
void Tlcs900h::set_reg8(int idx, u8 val) { set_r8_code(static_cast<u8>(idx & 7), val); }

u32 Tlcs900h::get_reg_sized(int r, Size sz) const {
    if (sz == Byte) return get_r8_code(static_cast<u8>(r & 7));
    if (sz == Word) return reg16(r & 7);
    return reg32(r & 7);
}

void Tlcs900h::set_reg_sized(int r, Size sz, u32 val) {
    if (sz == Byte) set_r8_code(static_cast<u8>(r & 7), static_cast<u8>(val));
    else if (sz == Word) set_reg16(r & 7, static_cast<u16>(val));
    else set_reg32(r & 7, val);
}

u8 Tlcs900h::fetch8() {
    const u8 v = bus_.read8(pc_);
    pc_ = (pc_ + 1) & 0xFFFFFFu;
    return v;
}

u16 Tlcs900h::fetch16() {
    const u16 v = bus_.read16(pc_);
    pc_ = (pc_ + 2u) & 0xFFFFFFu;
    return v;
}

u32 Tlcs900h::fetch24() {
    const u32 v = bus_.read32(pc_) & 0xFFFFFFu;
    pc_ = (pc_ + 3u) & 0xFFFFFFu;
    return v;
}

u32 Tlcs900h::fetch32() {
    const u32 v = bus_.read32(pc_);
    pc_ = (pc_ + 4u) & 0xFFFFFFu;
    return v;
}

void Tlcs900h::push8(u8 v)   { sp_ = (sp_ - 1) & 0xFFFFFFu; bus_.write8(sp_, v); }
void Tlcs900h::push16(u16 v) { sp_ = (sp_ - 2) & 0xFFFFFFu; bus_.write16(sp_, v); }
void Tlcs900h::push32(u32 v) { sp_ = (sp_ - 4) & 0xFFFFFFu; bus_.write32(sp_, v); }

u8  Tlcs900h::pop8()  { const u8 v = bus_.read8(sp_); sp_ = (sp_ + 1) & 0xFFFFFFu; return v; }
u16 Tlcs900h::pop16() { const u16 v = bus_.read16(sp_); sp_ = (sp_ + 2) & 0xFFFFFFu; return v; }
u32 Tlcs900h::pop32() { const u32 v = bus_.read32(sp_); sp_ = (sp_ + 4) & 0xFFFFFFu; return v; }

u32 Tlcs900h::read_sized(u32 addr, Size sz) const {
    if (sz == Byte) return bus_.read8(addr);
    if (sz == Word) return bus_.read16(addr);
    return bus_.read32(addr);
}

void Tlcs900h::write_sized(u32 addr, Size sz, u32 val) {
    if (sz == Byte) bus_.write8(addr, static_cast<u8>(val));
    else if (sz == Word) bus_.write16(addr, static_cast<u16>(val));
    else bus_.write32(addr, val);
}

void Tlcs900h::set_flag(u8 mask, bool on) {
    if (on) sr_ |= mask;
    else    sr_ &= static_cast<u16>(~mask);
}

bool Tlcs900h::parity8(u8 v) {
    v ^= v >> 4;
    v ^= v >> 2;
    v ^= v >> 1;
    return (v & 1) == 0;
}

bool Tlcs900h::eval_cond(u8 cc) const {
    const u8 fl = f();
    const bool s = (fl & FS) != 0;
    const bool z = (fl & FZ) != 0;
    const bool v = (fl & FV) != 0;
    const bool c = (fl & FC) != 0;
    switch (cc & 0x0F) {
        case 0x0: return false;          // F
        case 0x1: return s != v;         // LT
        case 0x2: return z || (s != v);  // LE
        case 0x3: return c || z;         // ULE
        case 0x4: return v;              // OV / PE
        case 0x5: return s;              // MI
        case 0x6: return z;              // Z / EQ
        case 0x7: return c;              // C / ULT
        case 0x8: return true;           // T
        case 0x9: return s == v;         // GE
        case 0xA: return !z && (s == v); // GT
        case 0xB: return !c && !z;       // UGT
        case 0xC: return !v;             // NOV / PO
        case 0xD: return !s;             // PL
        case 0xE: return !z;             // NZ / NE
        case 0xF: return !c;             // NC / UGE
    }
    return false;
}

void Tlcs900h::set_sz_flags(u32 val, Size sz) {
    const u32 m = mask_for(sz);
    val &= m;
    set_flag(FZ, val == 0);
    set_flag(FS, (val & sign_bit(sz)) != 0);
}

u32 Tlcs900h::do_add(u32 a, u32 b, Size sz, bool carry_in) {
    const u32 m = mask_for(sz);
    const u32 sb = sign_bit(sz);
    a &= m; b &= m;
    const u64 cin = carry_in ? 1u : 0u;
    const u64 full = static_cast<u64>(a) + b + cin;
    const u32 r = static_cast<u32>(full) & m;

    set_flag(FC, full > m);
    set_flag(FZ, r == 0);
    set_flag(FS, (r & sb) != 0);
    set_flag(FN, false);
    set_flag(FV, ((a ^ r) & (b ^ r) & sb) != 0);
    set_flag(FH, ((a & 0x0Fu) + (b & 0x0Fu) + cin) > 0x0Fu);
    return r;
}

u32 Tlcs900h::do_sub(u32 a, u32 b, Size sz, bool carry_in) {
    const u32 m = mask_for(sz);
    const u32 sb = sign_bit(sz);
    a &= m; b &= m;
    const u64 cin = carry_in ? 1u : 0u;
    const u64 full = static_cast<u64>(a) - b - cin;
    const u32 r = static_cast<u32>(full) & m;

    set_flag(FC, static_cast<u64>(a) < static_cast<u64>(b) + cin);
    set_flag(FZ, r == 0);
    set_flag(FS, (r & sb) != 0);
    set_flag(FN, true);
    set_flag(FV, ((a ^ b) & (a ^ r) & sb) != 0);
    set_flag(FH, (a & 0x0Fu) < (b & 0x0Fu) + cin);
    return r;
}

u32 Tlcs900h::do_and(u32 a, u32 b, Size sz) {
    const u32 r = (a & b) & mask_for(sz);
    set_sz_flags(r, sz);
    set_flag(FC, false);
    set_flag(FN, false);
    set_flag(FH, true);
    set_flag(FV, parity8(static_cast<u8>(r)));
    return r;
}

u32 Tlcs900h::do_xor(u32 a, u32 b, Size sz) {
    const u32 r = (a ^ b) & mask_for(sz);
    set_sz_flags(r, sz);
    set_flag(FC, false);
    set_flag(FN, false);
    set_flag(FH, false);
    set_flag(FV, parity8(static_cast<u8>(r)));
    return r;
}

u32 Tlcs900h::do_or(u32 a, u32 b, Size sz) {
    const u32 r = (a | b) & mask_for(sz);
    set_sz_flags(r, sz);
    set_flag(FC, false);
    set_flag(FN, false);
    set_flag(FH, false);
    set_flag(FV, parity8(static_cast<u8>(r)));
    return r;
}

u32 Tlcs900h::do_inc(u32 a, u32 amt, Size sz) {
    if (sz == Long) return (a + amt) & 0xFFFFFFFFu;
    const bool saved_c = (f() & FC) != 0;
    const u32 r = do_add(a, amt, sz, false);
    set_flag(FC, saved_c);
    return r;
}

u32 Tlcs900h::do_dec(u32 a, u32 amt, Size sz) {
    if (sz == Long) return (a - amt) & 0xFFFFFFFFu;
    const bool saved_c = (f() & FC) != 0;
    const u32 r = do_sub(a, amt, sz, false);
    set_flag(FC, saved_c);
    return r;
}

u32 Tlcs900h::do_shift(u8 subop, u32 val, int count, Size sz) {
    const u32 m = mask_for(sz);
    const u32 sb = sign_bit(sz);
    const int nb = bits_for(sz);
    val &= m;
    if (count == 0) {
        set_sz_flags(val, sz);
        return val;
    }
    bool carry = (f() & FC) != 0;
    for (int i = 0; i < count; ++i) {
        switch (subop & 7) {
            case 0: // RLC
                carry = (val & sb) != 0;
                val = ((val << 1) | (carry ? 1u : 0u)) & m;
                break;
            case 1: // RRC
                carry = (val & 1u) != 0;
                val = ((val >> 1) | (carry ? sb : 0u)) & m;
                break;
            case 2: { // RL
                const bool old_c = carry;
                carry = (val & sb) != 0;
                val = ((val << 1) | (old_c ? 1u : 0u)) & m;
                break;
            }
            case 3: { // RR
                const bool old_c = carry;
                carry = (val & 1u) != 0;
                val = ((val >> 1) | (old_c ? sb : 0u)) & m;
                break;
            }
            case 4: // SLA
                carry = (val & sb) != 0;
                val = (val << 1) & m;
                break;
            case 5: { // SRA
                const u32 s = val & sb;
                carry = (val & 1u) != 0;
                val = ((val >> 1) | s) & m;
                break;
            }
            case 6: // SLL
                carry = (val & sb) != 0;
                val = (val << 1) & m;
                break;
            case 7: // SRL
                carry = (val & 1u) != 0;
                val = (val >> 1) & m;
                break;
        }
    }
    (void)nb;
    set_sz_flags(val, sz);
    set_flag(FC, carry);
    set_flag(FN, false);
    set_flag(FH, false);
    set_flag(FV, parity8(static_cast<u8>(val)));
    return val;
}

int Tlcs900h::exec_alu_op(u8 alu_id, int r, Size sz, u32 rhs) {
    const u32 lhs = get_reg_sized(r, sz);
    switch (alu_id & 7) {
        case 0: set_reg_sized(r, sz, do_add(lhs, rhs, sz, false)); break;
        case 1: set_reg_sized(r, sz, do_add(lhs, rhs, sz, (f() & FC) != 0)); break;
        case 2: set_reg_sized(r, sz, do_sub(lhs, rhs, sz, false)); break;
        case 3: set_reg_sized(r, sz, do_sub(lhs, rhs, sz, (f() & FC) != 0)); break;
        case 4: set_reg_sized(r, sz, do_and(lhs, rhs, sz)); break;
        case 5: set_reg_sized(r, sz, do_xor(lhs, rhs, sz)); break;
        case 6: set_reg_sized(r, sz, do_or(lhs, rhs, sz)); break;
        case 7: do_sub(lhs, rhs, sz, false); break; // CP
    }
    return 4;
}

u32 Tlcs900h::decode_ea(u8 prefix) {
    const u8 mode = prefix & 0x07;
    const bool has_d8 = (prefix & 0x08) != 0;
    const u8 hi = prefix & 0xF0;
    if (hi == 0x80 || hi == 0x90 || hi == 0xA0 || hi == 0xB0) {
        u32 base = reg32(mode);
        if (has_d8) {
            const s8 d = static_cast<s8>(fetch8());
            base = static_cast<u32>(static_cast<s32>(base) + d);
        }
        return base & 0xFFFFFFu;
    }
    if (hi == 0xC0 || hi == 0xD0 || hi == 0xE0 || hi == 0xF0) {
        switch (mode) {
            case 0: return fetch8();
            case 1: return fetch16();
            case 2: return fetch24();
            case 3: {
                const u8 ext = fetch8();
                if (ext == 0x03) {
                    const u8 rbase_code = fetch8();
                    const u8 ridx_code = fetch8();
                    const u32 rbase = get_ext_reg(rbase_code, Long);
                    const s32 ridx = static_cast<s8>(get_ext_reg(ridx_code, Byte));
                    return static_cast<u32>(static_cast<s32>(rbase) + ridx) & 0xFFFFFFu;
                }
                if (ext == 0x07) {
                    const u8 rbase_code = fetch8();
                    const u8 ridx_code = fetch8();
                    const u32 rbase = get_ext_reg(rbase_code, Long);
                    const s32 ridx = static_cast<s16>(get_ext_reg(ridx_code, Word));
                    return static_cast<u32>(static_cast<s32>(rbase) + ridx) & 0xFFFFFFu;
                }
                if ((ext & 0x03) == 0x01) {
                    const u32 r = get_ext_reg(static_cast<u8>(ext & 0xFC), Long);
                    const s16 d = static_cast<s16>(fetch16());
                    return static_cast<u32>(static_cast<s32>(r) + d) & 0xFFFFFFu;
                }
                return get_ext_reg(static_cast<u8>(ext & 0xFC), Long) & 0xFFFFFFu;
            }
            case 4: { // (-R) pre-decrement; step size encoded in r&3 (0=1, 1=2, 2=4 bytes)
                const u8 r = fetch8();
                const int step_sz = 1 << (r & 3);
                const u32 full = get_ext_reg(static_cast<u8>(r & 0xFC), Long) - static_cast<u32>(step_sz);
                set_ext_reg(static_cast<u8>(r & 0xFC), Long, full);
                return full & 0xFFFFFFu;
            }
            case 5: { // (R+) post-increment; step size encoded in r&3 (0=1, 1=2, 2=4 bytes)
                const u8 r = fetch8();
                const int step_sz = 1 << (r & 3);
                const u32 full = get_ext_reg(static_cast<u8>(r & 0xFC), Long);
                set_ext_reg(static_cast<u8>(r & 0xFC), Long, full + static_cast<u32>(step_sz));
                return full & 0xFFFFFFu;
            }
            default:
                return 0;
        }
    }
    return 0;
}

u32 Tlcs900h::get_ext_reg(u8 code, Size sz) const {
    if (sz == Byte) {
        if (code < 0x40) {
            const int bank = (code >> 4) & 3;
            const int pair = (code >> 2) & 3;
            const int shift = (code & 3) * 8;
            return (bank_[bank][pair] >> shift) & 0xFFu;
        }
        if (code >= 0xD0 && code <= 0xDF) {
            const int bank = (rfp() - 1) & 3;
            const int pair = (code >> 2) & 3;
            const int shift = (code & 3) * 8;
            return (bank_[bank][pair] >> shift) & 0xFFu;
        }
        if (code >= 0xE0 && code <= 0xEF) {
            const int pair = (code >> 2) & 3;
            const int shift = (code & 3) * 8;
            return (reg32(pair) >> shift) & 0xFFu;
        }
        if (code >= 0xF0) {
            const int idx = ((code >> 2) & 3) + 4;
            const int shift = (code & 3) * 8;
            return (reg32(idx) >> shift) & 0xFFu;
        }
        return get_r8_code(code & 7);
    }
    if (sz == Word) {
        if (code < 0x40) {
            const int bank = (code >> 4) & 3;
            const int pair = (code >> 2) & 3;
            const int shift = (code & 2) ? 16 : 0;
            return (bank_[bank][pair] >> shift) & 0xFFFFu;
        }
        if (code >= 0xD0 && code <= 0xDF) {
            const int bank = (rfp() - 1) & 3;
            const int pair = (code >> 2) & 3;
            const int shift = (code & 2) ? 16 : 0;
            return (bank_[bank][pair] >> shift) & 0xFFFFu;
        }
        if (code >= 0xE0 && code <= 0xEF) {
            const int pair = (code >> 2) & 3;
            const int shift = (code & 2) ? 16 : 0;
            return (reg32(pair) >> shift) & 0xFFFFu;
        }
        if (code >= 0xF0) {
            const int idx = ((code >> 2) & 3) + 4;
            const int shift = (code & 2) ? 16 : 0;
            return (reg32(idx) >> shift) & 0xFFFFu;
        }
        return reg16(code & 7);
    }
    // Long
    if (code < 0x40) {
        return bank_[(code >> 4) & 3][(code >> 2) & 3];
    }
    if (code >= 0xD0 && code <= 0xDF) return bank_[(rfp() - 1) & 3][(code >> 2) & 3];
    if (code >= 0xE0 && code <= 0xEF) return reg32((code >> 2) & 3);
    if (code >= 0xF0) return reg32(((code >> 2) & 3) + 4);
    return reg32(code & 7);
}

void Tlcs900h::set_ext_reg(u8 code, Size sz, u32 val) {
    if (sz == Byte) {
        val &= 0xFFu;
        if (code < 0x40) {
            const int bank = (code >> 4) & 3;
            const int pair = (code >> 2) & 3;
            const int shift = (code & 3) * 8;
            const u32 m = ~(0xFFu << shift);
            bank_[bank][pair] = (bank_[bank][pair] & m) | ((val & 0xFFu) << shift);
            return;
        }
        if (code >= 0xD0 && code <= 0xDF) {
            const int bank = (rfp() - 1) & 3;
            const int pair = (code >> 2) & 3;
            const int shift = (code & 3) * 8;
            const u32 m = ~(0xFFu << shift);
            bank_[bank][pair] = (bank_[bank][pair] & m) | ((val & 0xFFu) << shift);
            return;
        }
        if (code >= 0xE0 && code <= 0xEF) {
            const int pair = (code >> 2) & 3;
            const int shift = (code & 3) * 8;
            const u32 m = ~(0xFFu << shift);
            set_reg32(pair, (reg32(pair) & m) | ((val & 0xFFu) << shift));
            return;
        }
        if (code >= 0xF0) {
            const int idx = ((code >> 2) & 3) + 4;
            const int shift = (code & 3) * 8;
            const u32 m = ~(0xFFu << shift);
            set_reg32(idx, (reg32(idx) & m) | ((val & 0xFFu) << shift));
            return;
        }
        set_r8_code(code & 7, static_cast<u8>(val));
        return;
    }
    if (sz == Word) {
        val &= 0xFFFFu;
        if (code < 0x40) {
            const int bank = (code >> 4) & 3;
            const int pair = (code >> 2) & 3;
            const int shift = (code & 2) ? 16 : 0;
            const u32 m = ~(0xFFFFu << shift);
            bank_[bank][pair] = (bank_[bank][pair] & m) | (val << shift);
            return;
        }
        if (code >= 0xD0 && code <= 0xDF) {
            const int bank = (rfp() - 1) & 3;
            const int pair = (code >> 2) & 3;
            const int shift = (code & 2) ? 16 : 0;
            const u32 m = ~(0xFFFFu << shift);
            bank_[bank][pair] = (bank_[bank][pair] & m) | (val << shift);
            return;
        }
        if (code >= 0xE0 && code <= 0xEF) {
            const int pair = (code >> 2) & 3;
            const int shift = (code & 2) ? 16 : 0;
            const u32 m = ~(0xFFFFu << shift);
            set_reg32(pair, (reg32(pair) & m) | (val << shift));
            return;
        }
        if (code >= 0xF0) {
            const int idx = ((code >> 2) & 3) + 4;
            const int shift = (code & 2) ? 16 : 0;
            const u32 m = ~(0xFFFFu << shift);
            set_reg32(idx, (reg32(idx) & m) | (val << shift));
            return;
        }
        set_reg16(code & 7, static_cast<u16>(val));
        return;
    }
    // Long
    if (code < 0x40) {
        bank_[(code >> 4) & 3][(code >> 2) & 3] = val;
        return;
    }
    if (code >= 0xD0 && code <= 0xDF) { bank_[(rfp() - 1) & 3][(code >> 2) & 3] = val; return; }
    if (code >= 0xE0 && code <= 0xEF) { set_reg32((code >> 2) & 3, val); return; }
    if (code >= 0xF0) { set_reg32(((code >> 2) & 3) + 4, val); return; }
    set_reg32(code & 7, val);
}

int Tlcs900h::exec_reg_prefix(u8 prefix) {
    const Size sz = (prefix < 0xD0) ? Byte : (prefix < 0xE0 ? Word : Long);
    const u8 r = prefix & 7;
    const u8 op = fetch8();
    return exec_reg_body(sz, false, r, op);
}

int Tlcs900h::exec_ext_reg_prefix(u8 prefix) {
    const Size sz = (prefix == 0xC7) ? Byte : (prefix == 0xD7 ? Word : Long);
    const u8 code = fetch8();
    const u8 op = fetch8();
    return exec_reg_body(sz, true, code, op);
}

int Tlcs900h::exec_reg_body(Size sz, bool use_ext, u8 code_or_r, u8 op) {
    const int r = code_or_r & 7;
    auto rd = [&]() -> u32 { return use_ext ? get_ext_reg(code_or_r, sz) : get_reg_sized(r, sz); };
    auto wr = [&](u32 v) { if (use_ext) set_ext_reg(code_or_r, sz, v); else set_reg_sized(r, sz, v); };
    // LDC cr, r (0x2E) / LDC r, cr (0x2F)
    if (op == 0x2E || op == 0x2F) {
        (void)fetch8(); // control register ID (DMA0..3, etc.)
        return 6;
    }
    // DJNZ r, d8 (0x1C)
    if (op == 0x1C) {
        const s8 d = static_cast<s8>(fetch8());
        const u32 nv = (rd() - 1u) & mask_for(sz);
        wr(nv);
        if (nv != 0) pc_ = static_cast<u32>(static_cast<s32>(pc_) + d) & 0xFFFFFFu;
        return 8;
    }

    // PUSH r / POP r
    if (op == 0x04) {
        if (sz == Byte) push8(static_cast<u8>(rd()));
        else if (sz == Word) push16(static_cast<u16>(rd()));
        else push32(rd());
        return 6;
    }
    if (op == 0x05) {
        if (sz == Byte) wr(pop8());
        else if (sz == Word) wr(pop16());
        else wr(pop32());
        return 6;
    }

    // LD r, #imm
    if (op == 0x03) {
        const u32 imm = (sz == Byte) ? fetch8() : (sz == Word ? fetch16() : fetch32());
        wr(imm);
        return 4;
    }

    // CPL / NEG / EXTZ / EXTS / DAA
    if (op == 0x06) { // CPL
        wr(~rd());
        set_flag(FH, true); set_flag(FN, true);
        return 4;
    }
    if (op == 0x07) { // NEG
        wr(do_sub(0, rd(), sz, false));
        return 4;
    }
    if (op == 0x10 && sz == Byte) { // DAA
        u8 a = static_cast<u8>(get_reg_sized(r, Byte));
        u8 adj = 0;
        bool c = (f() & FC) != 0;
        if ((f() & FH) || ((a & 0x0F) > 9)) adj |= 0x06;
        if (c || a > 0x99) { adj |= 0x60; c = true; }
        a = (f() & FN) ? static_cast<u8>(a - adj) : static_cast<u8>(a + adj);
        set_reg_sized(r, Byte, a);
        set_sz_flags(a, Byte);
        set_flag(FC, c);
        return 4;
    }
    if (op == 0x12) { // EXTZ
        if (sz == Word) wr(rd() & 0xFFu);
        else if (sz == Long) wr(rd() & 0xFFFFu);
        return 4;
    }
    if (op == 0x13) { // EXTS
        if (sz == Word) wr(static_cast<u16>(static_cast<s16>(static_cast<s8>(rd() & 0xFFu))));
        else if (sz == Long) wr(static_cast<u32>(static_cast<s32>(static_cast<s16>(rd() & 0xFFFFu))));
        return 4;
    }

    // MUL (0x08), MULS (0x09), DIV (0x0A), DIVS (0x0B) with immediate operand
    // and MUL/MULS/DIV/DIVS R, r (0x40..0x47, 0x48..0x4F, 0x50..0x57, 0x58..0x5F)
    auto do_mul_div = [&](int kind, int dst_r, u32 a, u32 b) {
        if (kind == 0) { // MUL
            if (sz == Byte) set_reg16(dst_r, static_cast<u16>((a & 0xFFu) * (b & 0xFFu)));
            else if (sz == Word) set_reg32(dst_r, (a & 0xFFFFu) * (b & 0xFFFFu));
            else set_reg32(dst_r, a * b);
        } else if (kind == 1) { // MULS
            if (sz == Byte) set_reg16(dst_r, static_cast<u16>(static_cast<s8>(a) * static_cast<s8>(b)));
            else if (sz == Word) set_reg32(dst_r, static_cast<u32>(static_cast<s16>(a) * static_cast<s16>(b)));
            else set_reg32(dst_r, static_cast<u32>(static_cast<s32>(a) * static_cast<s32>(b)));
        } else if (kind == 2) { // DIV
            if (b == 0) { set_flag(FV, true); }
            else if (sz == Byte) {
                const u16 num = reg16(dst_r);
                const u8 q = static_cast<u8>(num / b);
                const u8 rem = static_cast<u8>(num % b);
                set_reg16(dst_r, static_cast<u16>(q | (static_cast<u16>(rem) << 8)));
                set_flag(FV, (num / b) > 0xFFu);
            } else if (sz == Word) {
                const u32 num = reg32(dst_r);
                const u16 q = static_cast<u16>(num / b);
                const u16 rem = static_cast<u16>(num % b);
                set_reg32(dst_r, static_cast<u32>(q) | (static_cast<u32>(rem) << 16));
                set_flag(FV, (num / b) > 0xFFFFu);
            } else {
                set_reg32(dst_r, a / b);
                set_flag(FV, false);
            }
        } else if (kind == 3) { // DIVS
            if (b == 0) { set_flag(FV, true); }
            else if (sz == Byte) {
                const s16 num = static_cast<s16>(reg16(dst_r));
                const s8 den = static_cast<s8>(b);
                if (den != 0) {
                    const s16 q = num / den;
                    const s16 rem = num % den;
                    set_reg16(dst_r, static_cast<u16>(static_cast<u8>(q) | (static_cast<u16>(static_cast<u8>(rem)) << 8)));
                    set_flag(FV, q < -128 || q > 127);
                }
            } else if (sz == Word) {
                const s32 num = static_cast<s32>(reg32(dst_r));
                const s16 den = static_cast<s16>(b);
                if (den != 0) {
                    const s32 q = num / den;
                    const s32 rem = num % den;
                    set_reg32(dst_r, static_cast<u32>(static_cast<u16>(q)) | (static_cast<u32>(static_cast<u16>(rem)) << 16));
                    set_flag(FV, q < -32768 || q > 32767);
                }
            } else if (static_cast<s32>(b) != 0) {
                set_reg32(dst_r, static_cast<u32>(static_cast<s32>(a) / static_cast<s32>(b)));
                set_flag(FV, false);
            }
        }
    };
    if (op >= 0x08 && op <= 0x0B) {
        const u32 b = (sz == Byte) ? fetch8() : (sz == Word ? fetch16() : fetch32());
        const int dst_r = (sz == Byte) ? (r >> 1) : r;
        do_mul_div(op - 0x08, dst_r, rd(), b);
        return 12;
    }
    if (op >= 0x40 && op <= 0x5F) {
        const int kind = (op - 0x40) >> 3;
        const int R = op & 7;
        const int dst_r = (sz == Byte) ? (R >> 1) : R;
        const u32 a = (sz == Byte) ? get_r8_code(R) : reg32(dst_r);
        do_mul_div(kind, dst_r, a, rd());
        return 12;
    }

    // INC #3, r (0x60..0x67) / DEC #3, r (0x68..0x6F)
    if (op >= 0x60 && op <= 0x67) {
        const u32 amt = (op & 7) ? (op & 7) : 8u;
        wr(do_inc(rd(), amt, sz));
        return 4;
    }
    if (op >= 0x68 && op <= 0x6F) {
        const u32 amt = (op & 7) ? (op & 7) : 8u;
        wr(do_dec(rd(), amt, sz));
        return 4;
    }

    // SCC cc, r (0x70..0x7F)
    if (op >= 0x70 && op <= 0x7F) {
        wr(eval_cond(op & 0x0F) ? 1u : 0u);
        return 4;
    }

    // ADD/ADC/SUB/SBC/CP/AND/XOR/OR r, #imm (0xC8..0xCF)
    if (op >= 0xC8 && op <= 0xCF) {
        const u32 imm = (sz == Byte) ? fetch8() : (sz == Word ? fetch16() : fetch32());
        if (!use_ext) return exec_alu_op(op & 7, r, sz, imm);
        switch (op & 7) {
            case 0: wr(do_add(rd(), imm, sz, false)); break;
            case 1: wr(do_add(rd(), imm, sz, (f() & FC) != 0)); break;
            case 2: wr(do_sub(rd(), imm, sz, false)); break;
            case 3: wr(do_sub(rd(), imm, sz, (f() & FC) != 0)); break;
            case 4: wr(do_and(rd(), imm, sz)); break;
            case 5: wr(do_xor(rd(), imm, sz)); break;
            case 6: wr(do_or(rd(), imm, sz)); break;
            case 7: do_sub(rd(), imm, sz, false); break;
        }
        return 4;
    }

    // ADD R, r (0x80..0x87) / ADC R, r (0x90..0x97) / SUB R, r (0xA0..0xA7) / SBC R, r (0xB0..0xB7)
    if (op >= 0x80 && op <= 0x87) return exec_alu_op(0, op & 7, sz, rd());
    if (op >= 0x90 && op <= 0x97) return exec_alu_op(1, op & 7, sz, rd());
    if (op >= 0xA0 && op <= 0xA7) return exec_alu_op(2, op & 7, sz, rd());
    if (op >= 0xB0 && op <= 0xB7) return exec_alu_op(3, op & 7, sz, rd());

    // LD r, R (0x88..0x8F) / LD R, r (0x98..0x9F)
    if (op >= 0x88 && op <= 0x8F) {
        set_reg_sized(op & 7, sz, rd());
        return 4;
    }
    if (op >= 0x98 && op <= 0x9F) {
        wr(get_reg_sized(op & 7, sz));
        return 4;
    }

    // AND/XOR/OR/CP R, r (0xC0..0xC7=AND, 0xD0..0xD7=XOR, 0xE0..0xE7=OR, 0xF0..0xF7=CP)
    if (op >= 0xC0 && op <= 0xC7) return exec_alu_op(4, op & 7, sz, rd());
    if (op >= 0xD0 && op <= 0xD7) return exec_alu_op(5, op & 7, sz, rd());
    if (op >= 0xE0 && op <= 0xE7) return exec_alu_op(6, op & 7, sz, rd());
    if (op >= 0xF0 && op <= 0xF7) return exec_alu_op(7, op & 7, sz, rd());

    // Shifts & rotates: 0xE8..0xEF (with immediate count), 0xF8..0xFF (count in A)
    if (op >= 0xE8 && op <= 0xEF) {
        const u8 imm = fetch8();
        const int cnt = (imm & 0x1F) ? (imm & 0x1F) : 16;
        wr(do_shift(op & 7, rd(), cnt, sz));
        return 6;
    }
    if (op >= 0xF8) {
        const int cnt = (reg8(1) & 0x1F) ? (reg8(1) & 0x1F) : 16;
        wr(do_shift(op & 7, rd(), cnt, sz));
        return 6;
    }

    // Carry-flag bit ops: ANDCF/ORCF/XORCF/LDCF/STCF #4, r (0x20..0x24) and A, r (0x28..0x2C)
    if ((op >= 0x20 && op <= 0x24) || (op >= 0x28 && op <= 0x2C)) {
        const bool is_imm = (op <= 0x24);
        const int kind = is_imm ? (op - 0x20) : (op - 0x28);
        const u8 raw_bit = is_imm ? fetch8() : reg8(1);
        const u8 bit = static_cast<u8>(raw_bit & (sz == Byte ? 7 : 15));
        const u32 mask = 1u << bit;
        const u32 v = rd();
        const bool b = (v & mask) != 0;
        const bool c = (f() & FC) != 0;
        switch (kind) {
            case 0: set_flag(FC, c && b); break;                              // ANDCF
            case 1: set_flag(FC, c || b); break;                              // ORCF
            case 2: set_flag(FC, c != b); break;                              // XORCF
            case 3: set_flag(FC, b); break;                                   // LDCF
            case 4: wr(c ? (v | mask) : (v & ~mask)); break;                  // STCF
        }
        return is_imm ? 4 : 6;
    }

    // Bit operations: BIT/RES/SET/CHG/TSET r, #bit
    if (op == 0x30 || op == 0x31 || op == 0x32 || op == 0x33 || op == 0x34) {
        const u8 bit = fetch8() & (sz == Byte ? 7 : 15);
        u32 v = rd();
        const u32 mask = 1u << bit;
        if (op == 0x30) wr(v & ~mask);       // RES
        else if (op == 0x31) wr(v | mask);   // SET
        else if (op == 0x32) wr(v ^ mask);   // CHG
        else if (op == 0x33) {                                  // BIT
            set_flag(FZ, (v & mask) == 0);
            set_flag(FH, true);
            set_flag(FN, false);
        } else if (op == 0x34) {                                // TSET
            set_flag(FZ, (v & mask) == 0);
            set_flag(FH, true);
            set_flag(FN, false);
            wr(v | mask);
        }
        return 4;
    }

    // Modulo inc/dec: MINC1/2/4 (0x38/0x39/0x3A) and MDEC1/2/4 (0x3C/0x3D/0x3E)
    if (op == 0x38 || op == 0x39 || op == 0x3A || op == 0x3C || op == 0x3D || op == 0x3E) {
        const u16 mod_mask = fetch16();
        const int step = (op == 0x38) ? 1 : (op == 0x39) ? 2 : (op == 0x3A) ? 4 :
                         (op == 0x3C) ? -1 : (op == 0x3D) ? -2 : -4;
        const u16 cur = static_cast<u16>(rd() & 0xFFFFu);
        const u16 nxt = static_cast<u16>((cur & ~mod_mask) | ((cur + step) & mod_mask));
        wr(nxt);
        return 6;
    }

    // EX R, r (0xB8..0xBF)
    if (op >= 0xB8 && op <= 0xBF) {
        const int r2 = op & 7;
        const u32 tmp = rd();
        wr(get_reg_sized(r2, sz));
        set_reg_sized(r2, sz, tmp);
        return 4;
    }

    // CP r, #3 (0xD8..0xDF)
    if (op >= 0xD8 && op <= 0xDF) {
        do_sub(rd(), op & 7, sz, false);
        return 4;
    }

    // LD r, #3 (0xA8..0xAF)
    if (op >= 0xA8 && op <= 0xAF) {
        wr(op & 7);
        return 4;
    }

    return 4;
}

int Tlcs900h::exec_src_mem_prefix(u8 prefix) {
    // 0x80..0x87 / 0xC0..0xC5 = Byte
    // 0x90..0x97 / 0xD0..0xD5 = Word
    // 0xA0..0xA7 / 0xE0..0xE5 = Long
    const u8 hi = prefix & 0xF0;
    const Size sz = (hi == 0x80 || hi == 0xC0) ? Byte :
                    ((hi == 0x90 || hi == 0xD0) ? Word : Long);
    const u32 ea = decode_ea(prefix);
    const u8 op = fetch8();

    // LD (#8), (mem) (0x18) / LD (#16), (mem) (0x19) / LD (#24), (mem) (0x1A)
    if (op == 0x18 || op == 0x19 || op == 0x1A) {
        const u32 dst = (op == 0x18) ? fetch8() : (op == 0x19 ? fetch16() : fetch24());
        write_sized(dst, sz, read_sized(ea, sz));
        return 10;
    }
    // LD R, (mem) (0x20..0x27)
    if (op >= 0x20 && op <= 0x27) {
        set_reg_sized(op & 7, sz, read_sized(ea, sz));
        return 6;
    }
    // PUSH (mem) (0x04)
    if (op == 0x04) {
        const u32 v = read_sized(ea, sz);
        if (sz == Byte) push8(static_cast<u8>(v));
        else if (sz == Word) push16(static_cast<u16>(v));
        else push32(v);
        return 8;
    }
    // POP (mem) (0x06)
    if (op == 0x06) {
        const u32 v = (sz == Byte) ? pop8() : (sz == Word ? pop16() : pop32());
        write_sized(ea, sz, v);
        return 8;
    }
    // Block transfer: LDI (0x10), LDIR (0x11), LDD (0x12), LDDR (0x13)
    // prefix & 7 == 3 (0x83/0x93): src=(XHL), dst=(XDE)
    // prefix & 7 == 5 (0x85/0x95): src=(XIY), dst=(XIX)
    if (op >= 0x10 && op <= 0x13) {
        const int step_sz = (sz == Byte) ? 1 : (sz == Word ? 2 : 4);
        const bool inc = (op == 0x10 || op == 0x11);
        const bool rep = (op == 0x11 || op == 0x13);
        const bool use_ixiy = ((prefix & 0x07) == 5);
        do {
            const u32 src_addr = (use_ixiy ? iy_ : xhl()) & 0xFFFFFFu;
            const u32 dst_addr = (use_ixiy ? ix_ : xde()) & 0xFFFFFFu;
            const u32 val = read_sized(src_addr, sz);
            write_sized(dst_addr, sz, val);
            if (use_ixiy) {
                iy_ = inc ? (iy_ + step_sz) : (iy_ - step_sz);
                ix_ = inc ? (ix_ + step_sz) : (ix_ - step_sz);
            } else {
                set_xhl(inc ? (xhl() + step_sz) : (xhl() - step_sz));
                set_xde(inc ? (xde() + step_sz) : (xde() - step_sz));
            }
            set_xbc((xbc() & 0xFFFF0000u) | ((xbc() - 1u) & 0xFFFFu));
        } while (rep && (xbc() & 0xFFFFu) != 0);
        set_flag(FV, (xbc() & 0xFFFFu) != 0);
        set_flag(FN, false);
        set_flag(FH, false);
        return 10;
    }
    // Block compare: CPI (0x14), CPIR (0x15), CPD (0x16), CPDR (0x17)
    // Always read from advancing pointer register (XHL/XIX/XIY), never frozen ea.
    if (op >= 0x14 && op <= 0x17) {
        const int step_sz = (sz == Byte) ? 1 : (sz == Word ? 2 : 4);
        const bool inc = (op == 0x14 || op == 0x15);
        const bool rep = (op == 0x15 || op == 0x17);
        const int rptr = prefix & 7;
        const u32 acc = (sz == Byte) ? static_cast<u8>(xwa() & 0xFFu) : reg16(0);
        do {
            const u32 full = reg32(rptr);
            const u32 addr = full & 0xFFFFFFu;
            do_sub(acc, read_sized(addr, sz), sz, false);
            set_reg32(rptr, inc ? (full + step_sz) : (full - step_sz));
            set_xbc((xbc() & 0xFFFF0000u) | ((xbc() - 1u) & 0xFFFFu));
        } while (rep && (xbc() & 0xFFFFu) != 0 && (f() & FZ) == 0);
        set_flag(FV, (xbc() & 0xFFFFu) != 0);
        return 10;
    }
    // EX (mem), R (0x30..0x37)
    if (op >= 0x30 && op <= 0x37) {
        const int r = op & 7;
        const u32 mem_v = read_sized(ea, sz);
        write_sized(ea, sz, get_reg_sized(r, sz));
        set_reg_sized(r, sz, mem_v);
        return 8;
    }
    // INC #3, (mem) (0x60..0x67) / DEC #3, (mem) (0x68..0x6F)
    if (op >= 0x60 && op <= 0x67) {
        const u32 amt = (op & 7) ? (op & 7) : 8u;
        write_sized(ea, sz, do_inc(read_sized(ea, sz), amt, sz));
        return 8;
    }
    if (op >= 0x68 && op <= 0x6F) {
        const u32 amt = (op & 7) ? (op & 7) : 8u;
        write_sized(ea, sz, do_dec(read_sized(ea, sz), amt, sz));
        return 8;
    }
    // ALU R, (mem) (bit3=0: 0x80..0x87, 0x90..0x97, ...)
    // ALU (mem), R (bit3=1: 0x88..0x8F, 0x98..0x9F, ...)
    if (op >= 0x80) {
        const u8 alu = (op >> 4) & 7;
        const int r = op & 7;
        if ((op & 0x08) == 0) {
            return exec_alu_op(alu, r, sz, read_sized(ea, sz)) + 2;
        } else {
            const u32 cur = read_sized(ea, sz);
            const u32 rhs = get_reg_sized(r, sz);
            u32 res = cur;
            switch (alu) {
                case 0: res = do_add(cur, rhs, sz, false); break;
                case 1: res = do_add(cur, rhs, sz, (f() & FC) != 0); break;
                case 2: res = do_sub(cur, rhs, sz, false); break;
                case 3: res = do_sub(cur, rhs, sz, (f() & FC) != 0); break;
                case 4: res = do_and(cur, rhs, sz); break;
                case 5: res = do_xor(cur, rhs, sz); break;
                case 6: res = do_or(cur, rhs, sz); break;
                case 7: do_sub(cur, rhs, sz, false); return 8;
            }
            write_sized(ea, sz, res);
            return 8;
        }
    }
    // ADD/SUB/CP (mem), #imm (0x38..0x3F)
    if (op >= 0x38 && op <= 0x3F) {
        const u32 imm = (sz == Byte) ? fetch8() : fetch16();
        const u32 cur = read_sized(ea, sz);
        u32 res = cur;
        switch (op & 7) {
            case 0: res = do_add(cur, imm, sz, false); break;
            case 1: res = do_add(cur, imm, sz, (f() & FC) != 0); break;
            case 2: res = do_sub(cur, imm, sz, false); break;
            case 3: res = do_sub(cur, imm, sz, (f() & FC) != 0); break;
            case 4: res = do_and(cur, imm, sz); break;
            case 5: res = do_xor(cur, imm, sz); break;
            case 6: res = do_or(cur, imm, sz); break;
            case 7: do_sub(cur, imm, sz, false); return 8;
        }
        write_sized(ea, sz, res);
        return 8;
    }
    return 6;
}

int Tlcs900h::exec_dst_mem_prefix(u8 prefix) {
    // 0xB0..0xB7 / 0xF0..0xF5: destination memory ops
    const u32 ea = decode_ea(prefix);
    const u8 op = fetch8();

    // LD (mem), #8 (0x00) / LDW (mem), #16 (0x02)
    if (op == 0x00) { bus_.write8(ea, fetch8()); return 6; }
    if (op == 0x02) { bus_.write16(ea, fetch16()); return 8; }

    // POP (mem) (0x04) / POPW (mem) (0x06)
    if (op == 0x04) { bus_.write8(ea, pop8()); return 8; }
    if (op == 0x06) { bus_.write16(ea, pop16()); return 8; }

    // LD (mem), (#16) (0x14) / LDW (mem), (#16) (0x16)
    if (op == 0x14) { const u32 s = fetch16(); bus_.write8(ea, bus_.read8(s)); return 10; }
    if (op == 0x16) { const u32 s = fetch16(); bus_.write16(ea, bus_.read16(s)); return 10; }

    // LDA R, mem (0x20..0x27 = 16-bit, 0x30..0x37 = 32-bit)
    if (op >= 0x20 && op <= 0x27) { set_reg16(op & 7, static_cast<u16>(ea)); return 6; }
    if (op >= 0x30 && op <= 0x37) { set_reg32(op & 7, ea); return 6; }

    // LD (mem), R (0x40..0x47 Byte, 0x50..0x57 Word, 0x60..0x67 Long)
    if (op >= 0x40 && op <= 0x47) { bus_.write8(ea, get_r8_code(op & 7)); return 6; }
    if (op >= 0x50 && op <= 0x57) { bus_.write16(ea, reg16(op & 7)); return 6; }
    if (op >= 0x60 && op <= 0x67) { bus_.write32(ea, reg32(op & 7)); return 8; }

    // ANDCF/ORCF/XORCF/LDCF/STCF #3, (mem) (0x80..0xA7)
    if (op >= 0x80 && op <= 0xA7) {
        const u8 bit = op & 7;
        const u8 mask = static_cast<u8>(1u << bit);
        const u8 v = bus_.read8(ea);
        const bool b = (v & mask) != 0;
        const bool c = (f() & FC) != 0;
        if (op <= 0x87) {        // ANDCF
            set_flag(FC, c && b);
        } else if (op <= 0x8F) { // ORCF
            set_flag(FC, c || b);
        } else if (op <= 0x97) { // XORCF
            set_flag(FC, c != b);
        } else if (op <= 0x9F) { // LDCF
            set_flag(FC, b);
        } else {                 // STCF
            bus_.write8(ea, static_cast<u8>(c ? (v | mask) : (v & ~mask)));
        }
        return 6;
    }

    // TSET/RES/SET/CHG/BIT #3, (mem) (0xA8..0xCF)
    if (op >= 0xA8 && op <= 0xCF) {
        const u8 bit = op & 7;
        const u8 mask = static_cast<u8>(1u << bit);
        const u8 v = bus_.read8(ea);
        if (op <= 0xAF) {        // TSET
            set_flag(FZ, (v & mask) == 0);
            set_flag(FH, true); set_flag(FN, false);
            bus_.write8(ea, static_cast<u8>(v | mask));
        } else if (op <= 0xB7) { // RES
            bus_.write8(ea, static_cast<u8>(v & ~mask));
        } else if (op <= 0xBF) { // SET
            bus_.write8(ea, static_cast<u8>(v | mask));
        } else if (op <= 0xC7) { // CHG
            bus_.write8(ea, static_cast<u8>(v ^ mask));
        } else {                 // BIT
            set_flag(FZ, (v & mask) == 0);
            set_flag(FH, true); set_flag(FN, false);
        }
        return 6;
    }

    // JP cc, ea (0xD0..0xDF)
    if (op >= 0xD0 && op <= 0xDF) {
        if (eval_cond(op & 0x0F)) pc_ = ea;
        return 6;
    }
    // CALL cc, ea (0xE0..0xEF)
    if (op >= 0xE0 && op <= 0xEF) {
        if (eval_cond(op & 0x0F)) {
            push32(pc_);
            pc_ = ea;
            return 10;
        }
        return 6;
    }
    // RET cc (0xF0..0xFF, encoded with dst prefix e.g. 0xB0 0xF6 = RET Z, 0xB0 0xFE = RET NZ)
    if (op >= 0xF0) {
        if (eval_cond(op & 0x0F)) {
            pc_ = pop32() & 0xFFFFFFu;
            return 10;
        }
        return 6;
    }

    return 6;
}

bool Tlcs900h::check_interrupts() {
    InterruptController::PendingInt pending{};
    if (!ints_.peek_highest(iff(), pending)) return false;

    // Fetch 32-bit handler address from RAM vector table (0x006FB8 + offset) or BIOS table (0xFFFF00 + offset)
    const u32 ram_vec = 0x006FB8u + pending.vector_offset;
    const u32 rom_vec = 0xFFFF00u + pending.vector_offset;
    u32 handler = bus_.read32(ram_vec) & 0xFFFFFFu;
    if (handler == 0 && bus_.has_real_bios()) {
        handler = bus_.read32(rom_vec) & 0xFFFFFFu;
    }
    // Always clear pending request and wake from HALT; if no valid handler is
    // installed yet, do NOT push PC/SR (which would leak 6 stack bytes per IRQ).
    ints_.clear(pending.source);
    halted_ = false;
    if (handler == 0 || handler == 0xFFFFFFu) {
        return false;
    }

    // Push PC (32-bit) and SR (16-bit)
    push32(pc_);
    push16(sr_);

    // Update IFF to accepted priority + 1 (clamped to 7), preserving SYSM bit 15
    const u8 new_iff = static_cast<u8>(pending.priority < 7 ? pending.priority + 1 : 7);
    sr_ = static_cast<u16>((sr_ & 0x8FFFu) | (static_cast<u16>(new_iff) << 12));
    pc_ = handler;
    return true;
}

int Tlcs900h::step() {
    if (check_interrupts()) {
        total_cycles_ += 16;
        return 16;
    }

    // Intercept HLE BIOS syscalls if no real BIOS dump is loaded
    if (!bus_.has_real_bios() && pc_ >= 0xFFFE00u && pc_ <= 0xFFFF00u) {
        if (bios_.handle_call(pc_, *this, bus_)) {
            total_cycles_ += 12;
            return 12;
        }
    }

    if (halted_) {
        total_cycles_ += 4;
        return 4;
    }

    const u8 op = fetch8();
    int cycles = 4;

    // Extended register-prefix instructions: 0xC7 (byte), 0xD7 (word), 0xE7 (long)
    if (op == 0xC7 || op == 0xD7 || op == 0xE7) {
        cycles = exec_ext_reg_prefix(op);
        total_cycles_ += cycles;
        return cycles;
    }

    // LDX (#8), #8 (0xF7 00 addr 00 val 00)
    if (op == 0xF7) {
        (void)fetch8();
        const u8 addr = fetch8();
        (void)fetch8();
        const u8 val = fetch8();
        (void)fetch8();
        bus_.write8(addr, val);
        total_cycles_ += 10;
        return 10;
    }

    // Register-prefix instructions: 0xC8..0xCF (byte), 0xD8..0xDF (word), 0xE8..0xEF (long)
    if ((op >= 0xC8 && op <= 0xCF) || (op >= 0xD8 && op <= 0xDF) || (op >= 0xE8 && op <= 0xEF)) {
        cycles = exec_reg_prefix(op);
        total_cycles_ += cycles;
        return cycles;
    }

    // Source memory-prefix instructions: (R) and (R+d8), plus (#8/#16/#24/ext/-R/R+)
    if ((op >= 0x80 && op <= 0x8F) || (op >= 0x90 && op <= 0x9F) || (op >= 0xA0 && op <= 0xAF) ||
        (op >= 0xC0 && op <= 0xC5) || (op >= 0xD0 && op <= 0xD5) || (op >= 0xE0 && op <= 0xE5)) {
        cycles = exec_src_mem_prefix(op);
        total_cycles_ += cycles;
        return cycles;
    }

    // Destination memory-prefix instructions: (R) and (R+d8), plus (#8/#16/#24/ext/-R/R+)
    if ((op >= 0xB0 && op <= 0xBF) || (op >= 0xF0 && op <= 0xF5)) {
        cycles = exec_dst_mem_prefix(op);
        total_cycles_ += cycles;
        return cycles;
    }

    // Base opcodes
    switch (op) {
        case 0x00: cycles = 2; break; // NOP
        case 0x01: cycles = 2; break; // NORMAL
        case 0x02: push16(sr_); cycles = 4; break; // PUSH SR
        case 0x03: sr_ = pop16(); cycles = 4; break; // POP SR
        case 0x04: sr_ |= 0x0800u; cycles = 2; break; // MAX
        case 0x05: halted_ = true; cycles = 4; break; // HALT
        case 0x06: { // EI #num (sets IFF)
            const u8 imm = fetch8() & 0x07;
            sr_ = static_cast<u16>((sr_ & 0x8FFFu) | (static_cast<u16>(imm) << 12));
            cycles = 4;
            break;
        }
        case 0x07: // RETI
            sr_ = pop16();
            pc_ = pop32() & 0xFFFFFFu;
            cycles = 12;
            break;
        case 0x08: { // LD (#8), #8
            const u8 addr = fetch8();
            bus_.write8(addr, fetch8());
            cycles = 6;
            break;
        }
        case 0x09: push8(fetch8()); cycles = 4; break; // PUSH #8
        case 0x0A: { // LDW (#8), #16
            const u8 addr = fetch8();
            bus_.write16(addr, fetch16());
            cycles = 8;
            break;
        }
        case 0x0B: push16(fetch16()); cycles = 6; break; // PUSH #16
        case 0x0C: { // INCF (increment register bank RFP)
            const u8 bank = static_cast<u8>(((sr_ >> 8) + 1u) & 0x03u);
            sr_ = static_cast<u16>((sr_ & 0xFCFFu) | (static_cast<u16>(bank) << 8));
            cycles = 2;
            break;
        }
        case 0x0D: { // DECF (decrement register bank RFP)
            const u8 bank = static_cast<u8>(((sr_ >> 8) - 1u) & 0x03u);
            sr_ = static_cast<u16>((sr_ & 0xFCFFu) | (static_cast<u16>(bank) << 8));
            cycles = 2;
            break;
        }
        case 0x0E: pc_ = pop32() & 0xFFFFFFu; cycles = 8; break; // RET
        case 0x0F: { // RETD d16
            const s16 d = static_cast<s16>(fetch16());
            pc_ = pop32() & 0xFFFFFFu;
            sp_ = static_cast<u32>(static_cast<s32>(sp_) + d) & 0xFFFFFFu;
            cycles = 10;
            break;
        }

        case 0x10: set_flag(FC, false); cycles = 2; break; // RCF
        case 0x11: set_flag(FC, true);  cycles = 2; break; // SCF
        case 0x12: set_flag(FC, (f() & FC) == 0); cycles = 2; break; // CCF
        case 0x13: set_flag(FC, (f() & FZ) != 0); cycles = 2; break; // ZCF
        case 0x14: push8(reg8(1)); cycles = 4; break; // PUSH A
        case 0x15: set_reg8(1, pop8()); cycles = 4; break; // POP A
        case 0x16: { // EX F, F'
            const u8 cur = f();
            set_f(f_prime_);
            f_prime_ = cur;
            cycles = 2;
            break;
        }
        case 0x17: { // LDF #3 (select register bank)
            const u8 bank = fetch8() & 0x03;
            sr_ = static_cast<u16>((sr_ & 0xFCFFu) | (static_cast<u16>(bank) << 8));
            cycles = 4;
            break;
        }
        case 0x18: push8(f()); cycles = 4; break; // PUSH F
        case 0x19: set_f(pop8()); cycles = 4; break; // POP F
        case 0x1A: pc_ = fetch16(); cycles = 6; break; // JP #16
        case 0x1B: pc_ = fetch24(); cycles = 8; break; // JP #24
        case 0x1C: { // CALL #16
            const u16 addr = fetch16();
            push32(pc_);
            pc_ = addr;
            cycles = 10;
            break;
        }
        case 0x1D: { // CALL #24
            const u32 addr = fetch24();
            push32(pc_);
            pc_ = addr;
            cycles = 12;
            break;
        }
        case 0x1E: { // CALR d16
            const s16 d = static_cast<s16>(fetch16());
            push32(pc_);
            pc_ = static_cast<u32>(static_cast<s32>(pc_) + d) & 0xFFFFFFu;
            cycles = 10;
            break;
        }

        // LD r, #8 (0x20..0x27)
        case 0x20: case 0x21: case 0x22: case 0x23:
        case 0x24: case 0x25: case 0x26: case 0x27:
            set_r8_code(op & 7, fetch8());
            cycles = 4;
            break;

        // PUSH rr (0x28..0x2F)
        case 0x28: case 0x29: case 0x2A: case 0x2B:
        case 0x2C: case 0x2D: case 0x2E: case 0x2F:
            push16(reg16(op & 7));
            cycles = 4;
            break;

        // LD rr, #16 (0x30..0x37)
        case 0x30: case 0x31: case 0x32: case 0x33:
        case 0x34: case 0x35: case 0x36: case 0x37:
            set_reg16(op & 7, fetch16());
            cycles = 4;
            break;

        // PUSH Xrr (0x38..0x3F)
        case 0x38: case 0x39: case 0x3A: case 0x3B:
        case 0x3C: case 0x3D: case 0x3E: case 0x3F:
            push32(reg32(op & 7));
            cycles = 6;
            break;

        // LD Xrr, #32 (0x40..0x47)
        case 0x40: case 0x41: case 0x42: case 0x43:
        case 0x44: case 0x45: case 0x46: case 0x47:
            set_reg32(op & 7, fetch32());
            cycles = 6;
            break;

        // POP rr (0x48..0x4F)
        case 0x48: case 0x49: case 0x4A: case 0x4B:
        case 0x4C: case 0x4D: case 0x4E: case 0x4F:
            set_reg16(op & 7, pop16());
            cycles = 4;
            break;

        // POP Xrr (0x58..0x5F)
        case 0x58: case 0x59: case 0x5A: case 0x5B:
        case 0x5C: case 0x5D: case 0x5E: case 0x5F:
            set_reg32(op & 7, pop32());
            cycles = 6;
            break;

        // JR cc, d8 (0x60..0x6F)
        case 0x60: case 0x61: case 0x62: case 0x63:
        case 0x64: case 0x65: case 0x66: case 0x67:
        case 0x68: case 0x69: case 0x6A: case 0x6B:
        case 0x6C: case 0x6D: case 0x6E: case 0x6F: {
            const s8 d = static_cast<s8>(fetch8());
            if (eval_cond(op & 0x0F)) {
                pc_ = static_cast<u32>(static_cast<s32>(pc_) + d) & 0xFFFFFFu;
                cycles = 6;
            } else {
                cycles = 4;
            }
            break;
        }

        // JRL cc, d16 (0x70..0x7F)
        case 0x70: case 0x71: case 0x72: case 0x73:
        case 0x74: case 0x75: case 0x76: case 0x77:
        case 0x78: case 0x79: case 0x7A: case 0x7B:
        case 0x7C: case 0x7D: case 0x7E: case 0x7F: {
            const s16 d = static_cast<s16>(fetch16());
            if (eval_cond(op & 0x0F)) {
                pc_ = static_cast<u32>(static_cast<s32>(pc_) + d) & 0xFFFFFFu;
                cycles = 8;
            } else {
                cycles = 4;
            }
            break;
        }

        // SWI #0..7 (0xF8..0xFF)
        case 0xF8: case 0xF9: case 0xFA: case 0xFB:
        case 0xFC: case 0xFD: case 0xFE: case 0xFF: {
            const u8 num = op & 7;
            if (!bus_.has_real_bios() && bios_.handle_swi(num, *this, bus_)) {
                cycles = 12;
            } else if (bus_.has_real_bios()) {
                push32(pc_);
                push16(sr_);
                const u32 vec = bus_.read32(0xFFFF00u + num * 4u) & 0xFFFFFFu;
                if (vec != 0 && vec != 0xFFFFFFu) pc_ = vec;
                cycles = 16;
            } else {
                cycles = 8;
            }
            break;
        }

        default:
            cycles = 4;
            break;
    }

    total_cycles_ += cycles;
    return cycles;
}

void Tlcs900h::serialize(std::vector<u8>& out) const {
    auto w16 = [&](u16 v) { out.push_back(static_cast<u8>(v & 0xFF)); out.push_back(static_cast<u8>(v >> 8)); };
    auto w32 = [&](u32 v) { for (int i = 0; i < 4; ++i) out.push_back(static_cast<u8>((v >> (i * 8)) & 0xFF)); };
    for (const auto& b : bank_) {
        for (u32 r : b) w32(r);
    }
    w32(ix_); w32(iy_); w32(iz_); w32(sp_); w32(pc_);
    w16(sr_);
    out.push_back(f_prime_);
    out.push_back(halted_ ? 1 : 0);
}

bool Tlcs900h::deserialize(const u8*& ptr, const u8* end) {
    constexpr std::size_t kNeed = 16 * 4 + 5 * 4 + 2 + 2;
    if (static_cast<std::size_t>(end - ptr) < kNeed) return false;
    auto r16 = [&]() -> u16 { const u16 v = static_cast<u16>(ptr[0] | (ptr[1] << 8)); ptr += 2; return v; };
    auto r32 = [&]() -> u32 {
        u32 v = 0;
        for (int i = 0; i < 4; ++i) v |= static_cast<u32>(*ptr++) << (i * 8);
        return v;
    };
    for (auto& b : bank_) {
        for (u32& r : b) r = r32();
    }
    ix_ = r32(); iy_ = r32(); iz_ = r32(); sp_ = r32(); pc_ = r32();
    sr_ = r16();
    f_prime_ = *ptr++;
    halted_ = (*ptr++ != 0);
    return true;
}

} // namespace cipherngp
