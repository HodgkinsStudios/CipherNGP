#include "z80.hpp"
#include "bus.hpp"
#include <utility>

namespace cipherngp {

Z80::Z80(Bus& bus) : bus_(bus) {}

void Z80::reset() {
    a_ = f_ = b_ = c_ = d_ = e_ = h_ = l_ = 0;
    a2_ = f2_ = b2_ = c2_ = d2_ = e2_ = h2_ = l2_ = 0;
    ix_ = iy_ = 0;
    sp_ = 0x0FF0;
    pc_ = 0x0000;
    i_ = r_ = 0;
    im_ = 0;
    iff1_ = iff2_ = false;
    halted_ = false;
    nmi_pending_ = false;
    int_pending_ = false;
    int_vec_ = 0xFF;
}

void Z80::trigger_nmi() {
    nmi_pending_ = true;
}

void Z80::trigger_int(u8 vector) {
    int_pending_ = true;
    int_vec_ = vector;
}

void Z80::clear_int() {
    int_pending_ = false;
}

u8 Z80::read8(u16 addr) const { return bus_.z80_read8(addr); }
void Z80::write8(u16 addr, u8 val) { bus_.z80_write8(addr, val); }

u16 Z80::read16(u16 addr) const {
    return static_cast<u16>(read8(addr) | (read8(static_cast<u16>(addr + 1)) << 8));
}

void Z80::write16(u16 addr, u16 val) {
    write8(addr, static_cast<u8>(val & 0xFF));
    write8(static_cast<u16>(addr + 1), static_cast<u8>((val >> 8) & 0xFF));
}

u8 Z80::fetch8() {
    r_ = static_cast<u8>((r_ & 0x80) | ((r_ + 1) & 0x7F));
    return read8(pc_++);
}

u16 Z80::fetch16() {
    const u16 lo = fetch8();
    const u16 hi = fetch8();
    return static_cast<u16>(lo | (hi << 8));
}

void Z80::push16(u16 val) {
    sp_ = static_cast<u16>(sp_ - 2);
    write16(sp_, val);
}

u16 Z80::pop16() {
    const u16 val = read16(sp_);
    sp_ = static_cast<u16>(sp_ + 2);
    return val;
}

bool Z80::parity(u8 v) {
    v ^= v >> 4;
    v ^= v >> 2;
    v ^= v >> 1;
    return (v & 1) == 0;
}

u8 Z80::szp(u8 v) {
    u8 f = 0;
    if (v & 0x80) f |= FS;
    if (v == 0)   f |= FZ;
    if (parity(v)) f |= FP;
    f |= (v & (F3 | F5));
    return f;
}

u8 Z80::add8(u8 a, u8 b, bool carry_in) {
    const u8 cin = carry_in ? 1 : 0;
    const u16 res = static_cast<u16>(a) + b + cin;
    const u8 r = static_cast<u8>(res);
    u8 f = szp(r) & static_cast<u8>(~FP);
    if ((a ^ b ^ 0x80) & (a ^ r) & 0x80) f |= FP;
    if ((a & 0x0F) + (b & 0x0F) + cin > 0x0F) f |= FH;
    if (res > 0xFF) f |= FC;
    f_ = f;
    return r;
}

u8 Z80::sub8(u8 a, u8 b, bool carry_in) {
    const u8 cin = carry_in ? 1 : 0;
    const int res = static_cast<int>(a) - static_cast<int>(b) - cin;
    const u8 r = static_cast<u8>(res);
    u8 f = FN | (szp(r) & static_cast<u8>(~FP));
    if ((a ^ b) & (a ^ r) & 0x80) f |= FP;
    if ((a & 0x0F) < (b & 0x0F) + cin) f |= FH;
    if (res < 0) f |= FC;
    f_ = f;
    return r;
}

void Z80::and8(u8 v) {
    a_ &= v;
    f_ = szp(a_) | FH;
}

void Z80::xor8(u8 v) {
    a_ ^= v;
    f_ = szp(a_);
}

void Z80::or8(u8 v) {
    a_ |= v;
    f_ = szp(a_);
}

void Z80::cp8(u8 v) {
    sub8(a_, v, false);
    f_ = static_cast<u8>((f_ & static_cast<u8>(~(F3 | F5))) | (v & (F3 | F5)));
}

u8 Z80::inc8(u8 v) {
    const u8 r = static_cast<u8>(v + 1);
    u8 f = (f_ & FC) | (szp(r) & static_cast<u8>(~FP));
    if ((v & 0x0F) == 0x0F) f |= FH;
    if (v == 0x7F) f |= FP;
    f_ = f;
    return r;
}

u8 Z80::dec8(u8 v) {
    const u8 r = static_cast<u8>(v - 1);
    u8 f = (f_ & FC) | FN | (szp(r) & static_cast<u8>(~FP));
    if ((v & 0x0F) == 0x00) f |= FH;
    if (v == 0x80) f |= FP;
    f_ = f;
    return r;
}

u16 Z80::add16(u16 a, u16 b) {
    const u32 res = static_cast<u32>(a) + b;
    const u16 r = static_cast<u16>(res);
    u8 f = f_ & (FS | FZ | FP);
    if (((a & 0x0FFF) + (b & 0x0FFF)) > 0x0FFF) f |= FH;
    if (res > 0xFFFF) f |= FC;
    f |= static_cast<u8>((r >> 8) & (F3 | F5));
    f_ = f;
    return r;
}

u16 Z80::adc16(u16 a, u16 b) {
    const u32 cin = (f_ & FC) ? 1u : 0u;
    const u32 res = static_cast<u32>(a) + b + cin;
    const u16 r = static_cast<u16>(res);
    u8 f = 0;
    if (r & 0x8000) f |= FS;
    if (r == 0)     f |= FZ;
    if ((a ^ b ^ 0x8000) & (a ^ r) & 0x8000) f |= FP;
    if (((a & 0x0FFF) + (b & 0x0FFF) + cin) > 0x0FFF) f |= FH;
    if (res > 0xFFFF) f |= FC;
    f |= static_cast<u8>((r >> 8) & (F3 | F5));
    f_ = f;
    return r;
}

u16 Z80::sbc16(u16 a, u16 b) {
    const s32 cin = (f_ & FC) ? 1 : 0;
    const s32 res = static_cast<s32>(a) - static_cast<s32>(b) - cin;
    const u16 r = static_cast<u16>(res);
    u8 f = FN;
    if (r & 0x8000) f |= FS;
    if (r == 0)     f |= FZ;
    if ((a ^ b) & (a ^ r) & 0x8000) f |= FP;
    if (static_cast<s32>(a & 0x0FFF) < static_cast<s32>(b & 0x0FFF) + cin) f |= FH;
    if (res < 0) f |= FC;
    f |= static_cast<u8>((r >> 8) & (F3 | F5));
    f_ = f;
    return r;
}

bool Z80::cond(u8 cc) const {
    switch (cc & 7) {
        case 0: return (f_ & FZ) == 0; // NZ
        case 1: return (f_ & FZ) != 0; // Z
        case 2: return (f_ & FC) == 0; // NC
        case 3: return (f_ & FC) != 0; // C
        case 4: return (f_ & FP) == 0; // PO
        case 5: return (f_ & FP) != 0; // PE
        case 6: return (f_ & FS) == 0; // P
        case 7: return (f_ & FS) != 0; // M
    }
    return false;
}

u8 Z80::get_r(u8 idx) const {
    switch (idx & 7) {
        case 0: return b_;
        case 1: return c_;
        case 2: return d_;
        case 3: return e_;
        case 4: return h_;
        case 5: return l_;
        case 6: return read8(hl());
        case 7: return a_;
    }
    return 0;
}

void Z80::set_r(u8 idx, u8 val) {
    switch (idx & 7) {
        case 0: b_ = val; break;
        case 1: c_ = val; break;
        case 2: d_ = val; break;
        case 3: e_ = val; break;
        case 4: h_ = val; break;
        case 5: l_ = val; break;
        case 6: write8(hl(), val); break;
        case 7: a_ = val; break;
    }
}

u8 Z80::do_cb_op(u8 op, u8 val) {
    const u8 y = (op >> 3) & 7;
    const u8 group = op >> 6;
    if (group == 0) {
        u8 carry = 0;
        u8 r = val;
        switch (y) {
            case 0: // RLC
                carry = (val >> 7) & 1;
                r = static_cast<u8>((val << 1) | carry);
                break;
            case 1: // RRC
                carry = val & 1;
                r = static_cast<u8>((val >> 1) | (carry << 7));
                break;
            case 2: // RL
                carry = (val >> 7) & 1;
                r = static_cast<u8>((val << 1) | ((f_ & FC) ? 1 : 0));
                break;
            case 3: // RR
                carry = val & 1;
                r = static_cast<u8>((val >> 1) | ((f_ & FC) ? 0x80 : 0));
                break;
            case 4: // SLA
                carry = (val >> 7) & 1;
                r = static_cast<u8>(val << 1);
                break;
            case 5: // SRA
                carry = val & 1;
                r = static_cast<u8>((val >> 1) | (val & 0x80));
                break;
            case 6: // SLL
                carry = (val >> 7) & 1;
                r = static_cast<u8>((val << 1) | 1);
                break;
            case 7: // SRL
                carry = val & 1;
                r = static_cast<u8>(val >> 1);
                break;
        }
        f_ = static_cast<u8>(szp(r) | (carry ? FC : 0));
        return r;
    }
    if (group == 1) { // BIT
        const bool z = (val & (1u << y)) == 0;
        u8 f = (f_ & FC) | FH;
        if (z) f |= FZ | FP;
        if (y == 7 && !z) f |= FS;
        f_ = f;
        return val;
    }
    if (group == 2) { // RES
        return static_cast<u8>(val & ~(1u << y));
    }
    // SET
    return static_cast<u8>(val | (1u << y));
}

int Z80::step() {
    if (nmi_pending_) {
        nmi_pending_ = false;
        halted_ = false;
        iff2_ = iff1_;
        iff1_ = false;
        push16(pc_);
        pc_ = 0x0066;
        return 11;
    }
    if (int_pending_ && iff1_) {
        int_pending_ = false;
        halted_ = false;
        iff1_ = iff2_ = false;
        push16(pc_);
        if (im_ == 2) {
            const u16 vec_addr = static_cast<u16>((i_ << 8) | int_vec_);
            pc_ = read16(vec_addr);
            return 19;
        }
        pc_ = 0x0038;
        return 13;
    }
    if (halted_) return 4;

    const u8 op = fetch8();
    return exec_main(op);
}

int Z80::exec_cb() {
    const u8 op = fetch8();
    const u8 z = op & 7;
    const u8 val = get_r(z);
    const u8 res = do_cb_op(op, val);
    if ((op >> 6) != 1) { // BIT does not write back
        set_r(z, res);
    }
    return (z == 6) ? 15 : 8;
}

int Z80::exec_ed() {
    const u8 op = fetch8();
    switch (op) {
        case 0x42: set_hl(sbc16(hl(), bc())); return 15;
        case 0x52: set_hl(sbc16(hl(), de())); return 15;
        case 0x62: set_hl(sbc16(hl(), hl())); return 15;
        case 0x72: set_hl(sbc16(hl(), sp_));  return 15;

        case 0x4A: set_hl(adc16(hl(), bc())); return 15;
        case 0x5A: set_hl(adc16(hl(), de())); return 15;
        case 0x6A: set_hl(adc16(hl(), hl())); return 15;
        case 0x7A: set_hl(adc16(hl(), sp_));  return 15;

        case 0x43: write16(fetch16(), bc()); return 20;
        case 0x53: write16(fetch16(), de()); return 20;
        case 0x63: write16(fetch16(), hl()); return 20;
        case 0x73: write16(fetch16(), sp_);  return 20;

        case 0x4B: set_bc(read16(fetch16())); return 20;
        case 0x5B: set_de(read16(fetch16())); return 20;
        case 0x6B: set_hl(read16(fetch16())); return 20;
        case 0x7B: sp_ = read16(fetch16());   return 20;

        case 0x44: a_ = sub8(0, a_, false); return 8; // NEG
        case 0x45: case 0x55: case 0x5D: case 0x65: case 0x6D: case 0x75: case 0x7D: // RETN
            iff1_ = iff2_;
            pc_ = pop16();
            return 14;
        case 0x4D: // RETI
            iff1_ = iff2_;
            pc_ = pop16();
            return 14;

        case 0x46: im_ = 0; return 8;
        case 0x56: im_ = 1; return 8;
        case 0x5E: im_ = 2; return 8;

        case 0x47: i_ = a_; return 9;
        case 0x4F: r_ = a_; return 9;
        case 0x57: a_ = i_; f_ = static_cast<u8>((f_ & FC) | (szp(a_) & static_cast<u8>(~FP)) | (iff2_ ? FP : 0)); return 9;
        case 0x5F: a_ = r_; f_ = static_cast<u8>((f_ & FC) | (szp(a_) & static_cast<u8>(~FP)) | (iff2_ ? FP : 0)); return 9;

        case 0xA0: // LDI
        case 0xB0: // LDIR
        {
            write8(de(), read8(hl()));
            set_hl(static_cast<u16>(hl() + 1));
            set_de(static_cast<u16>(de() + 1));
            set_bc(static_cast<u16>(bc() - 1));
            f_ = static_cast<u8>((f_ & (FS | FZ | FC)) | (bc() ? FP : 0));
            if (op == 0xB0 && bc() != 0) {
                pc_ = static_cast<u16>(pc_ - 2);
                return 21;
            }
            return 16;
        }
        case 0xA8: // LDD
        case 0xB8: // LDDR
        {
            write8(de(), read8(hl()));
            set_hl(static_cast<u16>(hl() - 1));
            set_de(static_cast<u16>(de() - 1));
            set_bc(static_cast<u16>(bc() - 1));
            f_ = static_cast<u8>((f_ & (FS | FZ | FC)) | (bc() ? FP : 0));
            if (op == 0xB8 && bc() != 0) {
                pc_ = static_cast<u16>(pc_ - 2);
                return 21;
            }
            return 16;
        }
        case 0xA1: // CPI
        case 0xB1: // CPIR
        {
            const u8 prev_c = f_ & FC;
            sub8(a_, read8(hl()), false);
            set_hl(static_cast<u16>(hl() + 1));
            set_bc(static_cast<u16>(bc() - 1));
            f_ = static_cast<u8>((f_ & (FS | FZ | FH | FN)) | prev_c | (bc() ? FP : 0));
            if (op == 0xB1 && bc() != 0 && (f_ & FZ) == 0) {
                pc_ = static_cast<u16>(pc_ - 2);
                return 21;
            }
            return 16;
        }
        case 0xA9: // CPD
        case 0xB9: // CPDR
        {
            const u8 prev_c = f_ & FC;
            sub8(a_, read8(hl()), false);
            set_hl(static_cast<u16>(hl() - 1));
            set_bc(static_cast<u16>(bc() - 1));
            f_ = static_cast<u8>((f_ & (FS | FZ | FH | FN)) | prev_c | (bc() ? FP : 0));
            if (op == 0xB9 && bc() != 0 && (f_ & FZ) == 0) {
                pc_ = static_cast<u16>(pc_ - 2);
                return 21;
            }
            return 16;
        }
        default:
            return 8;
    }
}

int Z80::exec_index(u16& idx_reg) {
    const u8 op = fetch8();
    switch (op) {
        case 0x09: idx_reg = add16(idx_reg, bc()); return 15;
        case 0x19: idx_reg = add16(idx_reg, de()); return 15;
        case 0x29: idx_reg = add16(idx_reg, idx_reg); return 15;
        case 0x39: idx_reg = add16(idx_reg, sp_); return 15;
        case 0x21: idx_reg = fetch16(); return 14;
        case 0x22: write16(fetch16(), idx_reg); return 20;
        case 0x2A: idx_reg = read16(fetch16()); return 20;
        case 0x23: ++idx_reg; return 10;
        case 0x2B: --idx_reg; return 10;
        case 0x34: {
            const s8 d = static_cast<s8>(fetch8());
            const u16 addr = static_cast<u16>(idx_reg + d);
            write8(addr, inc8(read8(addr)));
            return 23;
        }
        case 0x35: {
            const s8 d = static_cast<s8>(fetch8());
            const u16 addr = static_cast<u16>(idx_reg + d);
            write8(addr, dec8(read8(addr)));
            return 23;
        }
        case 0x36: {
            const s8 d = static_cast<s8>(fetch8());
            const u8 n = fetch8();
            write8(static_cast<u16>(idx_reg + d), n);
            return 19;
        }
        case 0xE1: idx_reg = pop16(); return 14;
        case 0xE5: push16(idx_reg); return 15;
        case 0xE9: pc_ = idx_reg; return 8;
        case 0xF9: sp_ = idx_reg; return 10;
        case 0xCB: {
            const s8 d = static_cast<s8>(fetch8());
            const u8 cb_op = fetch8();
            const u16 addr = static_cast<u16>(idx_reg + d);
            const u8 res = do_cb_op(cb_op, read8(addr));
            if ((cb_op >> 6) != 1) {
                write8(addr, res);
                const u8 z = cb_op & 7;
                if (z != 6) set_r(z, res);
            }
            return 23;
        }
        default: {
            // LD r, (IX+d) / LD (IX+d), r / ALU A, (IX+d)
            if ((op & 0xC7) == 0x46) {
                const s8 d = static_cast<s8>(fetch8());
                set_r((op >> 3) & 7, read8(static_cast<u16>(idx_reg + d)));
                return 19;
            }
            if ((op & 0xF8) == 0x70) {
                const s8 d = static_cast<s8>(fetch8());
                write8(static_cast<u16>(idx_reg + d), get_r(op & 7));
                return 19;
            }
            if ((op & 0xC7) == 0x86) {
                const s8 d = static_cast<s8>(fetch8());
                const u8 v = read8(static_cast<u16>(idx_reg + d));
                switch ((op >> 3) & 7) {
                    case 0: a_ = add8(a_, v, false); break;
                    case 1: a_ = add8(a_, v, (f_ & FC) != 0); break;
                    case 2: a_ = sub8(a_, v, false); break;
                    case 3: a_ = sub8(a_, v, (f_ & FC) != 0); break;
                    case 4: and8(v); break;
                    case 5: xor8(v); break;
                    case 6: or8(v); break;
                    case 7: cp8(v); break;
                }
                return 19;
            }
            return exec_main(op);
        }
    }
}

int Z80::exec_main(u8 op) {
    // LD r, r' (0x40 - 0x7F, excluding HALT 0x76)
    if (op >= 0x40 && op <= 0x7F) {
        if (op == 0x76) { halted_ = true; return 4; }
        set_r((op >> 3) & 7, get_r(op & 7));
        return ((op & 7) == 6 || ((op >> 3) & 7) == 6) ? 7 : 4;
    }
    // ALU A, r (0x80 - 0xBF)
    if (op >= 0x80 && op <= 0xBF) {
        const u8 v = get_r(op & 7);
        switch ((op >> 3) & 7) {
            case 0: a_ = add8(a_, v, false); break;
            case 1: a_ = add8(a_, v, (f_ & FC) != 0); break;
            case 2: a_ = sub8(a_, v, false); break;
            case 3: a_ = sub8(a_, v, (f_ & FC) != 0); break;
            case 4: and8(v); break;
            case 5: xor8(v); break;
            case 6: or8(v); break;
            case 7: cp8(v); break;
        }
        return ((op & 7) == 6) ? 7 : 4;
    }

    switch (op) {
        case 0x00: return 4; // NOP
        case 0x01: set_bc(fetch16()); return 10;
        case 0x11: set_de(fetch16()); return 10;
        case 0x21: set_hl(fetch16()); return 10;
        case 0x31: sp_ = fetch16();   return 10;

        case 0x02: write8(bc(), a_); return 7;
        case 0x12: write8(de(), a_); return 7;
        case 0x22: write16(fetch16(), hl()); return 16;
        case 0x32: write8(fetch16(), a_); return 13;

        case 0x0A: a_ = read8(bc()); return 7;
        case 0x1A: a_ = read8(de()); return 7;
        case 0x2A: set_hl(read16(fetch16())); return 16;
        case 0x3A: a_ = read8(fetch16()); return 13;

        case 0x03: set_bc(static_cast<u16>(bc() + 1)); return 6;
        case 0x13: set_de(static_cast<u16>(de() + 1)); return 6;
        case 0x23: set_hl(static_cast<u16>(hl() + 1)); return 6;
        case 0x33: ++sp_; return 6;

        case 0x0B: set_bc(static_cast<u16>(bc() - 1)); return 6;
        case 0x1B: set_de(static_cast<u16>(de() - 1)); return 6;
        case 0x2B: set_hl(static_cast<u16>(hl() - 1)); return 6;
        case 0x3B: --sp_; return 6;

        case 0x04: b_ = inc8(b_); return 4;
        case 0x0C: c_ = inc8(c_); return 4;
        case 0x14: d_ = inc8(d_); return 4;
        case 0x1C: e_ = inc8(e_); return 4;
        case 0x24: h_ = inc8(h_); return 4;
        case 0x2C: l_ = inc8(l_); return 4;
        case 0x34: write8(hl(), inc8(read8(hl()))); return 11;
        case 0x3C: a_ = inc8(a_); return 4;

        case 0x05: b_ = dec8(b_); return 4;
        case 0x0D: c_ = dec8(c_); return 4;
        case 0x15: d_ = dec8(d_); return 4;
        case 0x1D: e_ = dec8(e_); return 4;
        case 0x25: h_ = dec8(h_); return 4;
        case 0x2D: l_ = dec8(l_); return 4;
        case 0x35: write8(hl(), dec8(read8(hl()))); return 11;
        case 0x3D: a_ = dec8(a_); return 4;

        case 0x06: b_ = fetch8(); return 7;
        case 0x0E: c_ = fetch8(); return 7;
        case 0x16: d_ = fetch8(); return 7;
        case 0x1E: e_ = fetch8(); return 7;
        case 0x26: h_ = fetch8(); return 7;
        case 0x2E: l_ = fetch8(); return 7;
        case 0x36: write8(hl(), fetch8()); return 10;
        case 0x3E: a_ = fetch8(); return 7;

        case 0x07: { // RLCA
            const u8 cy = (a_ >> 7) & 1;
            a_ = static_cast<u8>((a_ << 1) | cy);
            f_ = static_cast<u8>((f_ & (FS | FZ | FP)) | (cy ? FC : 0) | (a_ & (F3 | F5)));
            return 4;
        }
        case 0x0F: { // RRCA
            const u8 cy = a_ & 1;
            a_ = static_cast<u8>((a_ >> 1) | (cy << 7));
            f_ = static_cast<u8>((f_ & (FS | FZ | FP)) | (cy ? FC : 0) | (a_ & (F3 | F5)));
            return 4;
        }
        case 0x17: { // RLA
            const u8 cy = (a_ >> 7) & 1;
            a_ = static_cast<u8>((a_ << 1) | ((f_ & FC) ? 1 : 0));
            f_ = static_cast<u8>((f_ & (FS | FZ | FP)) | (cy ? FC : 0) | (a_ & (F3 | F5)));
            return 4;
        }
        case 0x1F: { // RRA
            const u8 cy = a_ & 1;
            a_ = static_cast<u8>((a_ >> 1) | ((f_ & FC) ? 0x80 : 0));
            f_ = static_cast<u8>((f_ & (FS | FZ | FP)) | (cy ? FC : 0) | (a_ & (F3 | F5)));
            return 4;
        }

        case 0x08: std::swap(a_, a2_); std::swap(f_, f2_); return 4;
        case 0x09: set_hl(add16(hl(), bc())); return 11;
        case 0x19: set_hl(add16(hl(), de())); return 11;
        case 0x29: set_hl(add16(hl(), hl())); return 11;
        case 0x39: set_hl(add16(hl(), sp_));  return 11;

        case 0x10: { // DJNZ
            const s8 d = static_cast<s8>(fetch8());
            b_ = static_cast<u8>(b_ - 1);
            if (b_ != 0) { pc_ = static_cast<u16>(pc_ + d); return 13; }
            return 8;
        }
        case 0x18: { const s8 d = static_cast<s8>(fetch8()); pc_ = static_cast<u16>(pc_ + d); return 12; }
        case 0x20: { const s8 d = static_cast<s8>(fetch8()); if (!(f_ & FZ)) { pc_ = static_cast<u16>(pc_ + d); return 12; } return 7; }
        case 0x28: { const s8 d = static_cast<s8>(fetch8()); if (f_ & FZ)    { pc_ = static_cast<u16>(pc_ + d); return 12; } return 7; }
        case 0x30: { const s8 d = static_cast<s8>(fetch8()); if (!(f_ & FC)) { pc_ = static_cast<u16>(pc_ + d); return 12; } return 7; }
        case 0x38: { const s8 d = static_cast<s8>(fetch8()); if (f_ & FC)    { pc_ = static_cast<u16>(pc_ + d); return 12; } return 7; }

        case 0x2F: a_ = static_cast<u8>(~a_); f_ = static_cast<u8>((f_ & (FS | FZ | FP | FC)) | FH | FN | (a_ & (F3 | F5))); return 4;
        case 0x37: f_ = static_cast<u8>((f_ & (FS | FZ | FP)) | FC | (a_ & (F3 | F5))); return 4;
        case 0x3F: f_ = static_cast<u8>((f_ & (FS | FZ | FP)) | ((f_ & FC) ? FH : FC) | (a_ & (F3 | F5))); return 4;

        case 0xC0: case 0xC8: case 0xD0: case 0xD8: case 0xE0: case 0xE8: case 0xF0: case 0xF8:
            if (cond((op >> 3) & 7)) { pc_ = pop16(); return 11; }
            return 5;
        case 0xC1: set_bc(pop16()); return 10;
        case 0xD1: set_de(pop16()); return 10;
        case 0xE1: set_hl(pop16()); return 10;
        case 0xF1: set_af(pop16()); return 10;

        case 0xC5: push16(bc()); return 11;
        case 0xD5: push16(de()); return 11;
        case 0xE5: push16(hl()); return 11;
        case 0xF5: push16(af()); return 11;

        case 0xC2: case 0xCA: case 0xD2: case 0xDA: case 0xE2: case 0xEA: case 0xF2: case 0xFA: {
            const u16 addr = fetch16();
            if (cond((op >> 3) & 7)) pc_ = addr;
            return 10;
        }
        case 0xC3: pc_ = fetch16(); return 10;
        case 0xC4: case 0xCC: case 0xD4: case 0xDC: case 0xE4: case 0xEC: case 0xF4: case 0xFC: {
            const u16 addr = fetch16();
            if (cond((op >> 3) & 7)) { push16(pc_); pc_ = addr; return 17; }
            return 10;
        }
        case 0xC9: pc_ = pop16(); return 10;
        case 0xCD: { const u16 addr = fetch16(); push16(pc_); pc_ = addr; return 17; }

        case 0xC6: a_ = add8(a_, fetch8(), false); return 7;
        case 0xCE: a_ = add8(a_, fetch8(), (f_ & FC) != 0); return 7;
        case 0xD6: a_ = sub8(a_, fetch8(), false); return 7;
        case 0xDE: a_ = sub8(a_, fetch8(), (f_ & FC) != 0); return 7;
        case 0xE6: and8(fetch8()); return 7;
        case 0xEE: xor8(fetch8()); return 7;
        case 0xF6: or8(fetch8()); return 7;
        case 0xFE: cp8(fetch8()); return 7;

        case 0xC7: case 0xCF: case 0xD7: case 0xDF: case 0xE7: case 0xEF: case 0xF7: case 0xFF:
            push16(pc_);
            pc_ = static_cast<u16>(op & 0x38);
            return 11;

        case 0xCB: return exec_cb();
        case 0xDD: return exec_index(ix_);
        case 0xED: return exec_ed();
        case 0xFD: return exec_index(iy_);

        case 0xD3: fetch8(); return 11; // OUT (n), A (unused on NGP)
        case 0xDB: fetch8(); a_ = 0xFF; return 11; // IN A, (n)
        case 0xD9: std::swap(b_, b2_); std::swap(c_, c2_); std::swap(d_, d2_); std::swap(e_, e2_); std::swap(h_, h2_); std::swap(l_, l2_); return 4;
        case 0xE3: { const u16 t = read16(sp_); write16(sp_, hl()); set_hl(t); return 19; }
        case 0xE9: pc_ = hl(); return 4;
        case 0xEB: std::swap(d_, h_); std::swap(e_, l_); return 4;
        case 0xF3: iff1_ = iff2_ = false; return 4; // DI
        case 0xF9: sp_ = hl(); return 6;
        case 0xFB: iff1_ = iff2_ = true; return 4;  // EI
        default: return 4;
    }
}

void Z80::serialize(std::vector<u8>& out) const {
    const u8 regs[] = {a_, f_, b_, c_, d_, e_, h_, l_, a2_, f2_, b2_, c2_, d2_, e2_, h2_, l2_, i_, r_, im_};
    out.insert(out.end(), regs, regs + sizeof(regs));
    auto w16 = [&](u16 v) { out.push_back(static_cast<u8>(v & 0xFF)); out.push_back(static_cast<u8>(v >> 8)); };
    w16(ix_); w16(iy_); w16(sp_); w16(pc_);
    out.push_back(static_cast<u8>((iff1_ ? 1 : 0) | (iff2_ ? 2 : 0) | (halted_ ? 4 : 0) |
                                  (nmi_pending_ ? 8 : 0) | (int_pending_ ? 16 : 0)));
    out.push_back(int_vec_);
}

bool Z80::deserialize(const u8*& ptr, const u8* end) {
    if (static_cast<std::size_t>(end - ptr) < 19 + 8 + 2) return false;
    a_ = *ptr++; f_ = *ptr++; b_ = *ptr++; c_ = *ptr++;
    d_ = *ptr++; e_ = *ptr++; h_ = *ptr++; l_ = *ptr++;
    a2_ = *ptr++; f2_ = *ptr++; b2_ = *ptr++; c2_ = *ptr++;
    d2_ = *ptr++; e2_ = *ptr++; h2_ = *ptr++; l2_ = *ptr++;
    i_ = *ptr++; r_ = *ptr++; im_ = *ptr++;
    auto r16 = [&]() -> u16 { const u16 v = static_cast<u16>(ptr[0] | (ptr[1] << 8)); ptr += 2; return v; };
    ix_ = r16(); iy_ = r16(); sp_ = r16(); pc_ = r16();
    const u8 flags = *ptr++;
    iff1_ = (flags & 1) != 0;
    iff2_ = (flags & 2) != 0;
    halted_ = (flags & 4) != 0;
    nmi_pending_ = (flags & 8) != 0;
    int_pending_ = (flags & 16) != 0;
    int_vec_ = *ptr++;
    return true;
}

} // namespace cipherngp
