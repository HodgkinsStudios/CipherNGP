#pragma once

#include "types.hpp"

namespace cipherngp {

class Bus;

class Z80 {
public:
    explicit Z80(Bus& bus);

    void reset();
    int step(); // Executes one instruction, returns T-states consumed

    void trigger_nmi();
    void trigger_int(u8 vector = 0xFF);
    void clear_int();

    bool is_halted() const { return halted_; }

    // Register accessors (for debugger & tests)
    u16 pc() const { return pc_; }
    u16 sp() const { return sp_; }
    u16 af() const { return static_cast<u16>((a_ << 8) | f_); }
    u16 bc() const { return static_cast<u16>((b_ << 8) | c_); }
    u16 de() const { return static_cast<u16>((d_ << 8) | e_); }
    u16 hl() const { return static_cast<u16>((h_ << 8) | l_); }
    u16 ix() const { return ix_; }
    u16 iy() const { return iy_; }

    void set_pc(u16 v) { pc_ = v; }
    void set_sp(u16 v) { sp_ = v; }
    void set_af(u16 v) { a_ = static_cast<u8>(v >> 8); f_ = static_cast<u8>(v); }
    void set_bc(u16 v) { b_ = static_cast<u8>(v >> 8); c_ = static_cast<u8>(v); }
    void set_de(u16 v) { d_ = static_cast<u8>(v >> 8); e_ = static_cast<u8>(v); }
    void set_hl(u16 v) { h_ = static_cast<u8>(v >> 8); l_ = static_cast<u8>(v); }

    void serialize(std::vector<u8>& out) const;
    bool deserialize(const u8*& ptr, const u8* end);

private:
    enum Flag : u8 {
        FC = 1 << 0,
        FN = 1 << 1,
        FP = 1 << 2,
        F3 = 1 << 3,
        FH = 1 << 4,
        F5 = 1 << 5,
        FZ = 1 << 6,
        FS = 1 << 7
    };

    u8 fetch8();
    u16 fetch16();
    u8 read8(u16 addr) const;
    u16 read16(u16 addr) const;
    void write8(u16 addr, u8 val);
    void write16(u16 addr, u16 val);
    void push16(u16 val);
    u16 pop16();

    static bool parity(u8 v);
    static u8 szp(u8 v);

    u8 add8(u8 a, u8 b, bool carry_in);
    u8 sub8(u8 a, u8 b, bool carry_in);
    void and8(u8 v);
    void xor8(u8 v);
    void or8(u8 v);
    void cp8(u8 v);
    u8 inc8(u8 v);
    u8 dec8(u8 v);
    u16 add16(u16 a, u16 b);
    u16 adc16(u16 a, u16 b);
    u16 sbc16(u16 a, u16 b);

    u8 do_cb_op(u8 op, u8 val);
    bool cond(u8 cc) const;
    u8 get_r(u8 idx) const;
    void set_r(u8 idx, u8 val);

    int exec_main(u8 op);
    int exec_cb();
    int exec_ed();
    int exec_index(u16& idx_reg);

    Bus& bus_;

    u8 a_ = 0, f_ = 0, b_ = 0, c_ = 0, d_ = 0, e_ = 0, h_ = 0, l_ = 0;
    u8 a2_ = 0, f2_ = 0, b2_ = 0, c2_ = 0, d2_ = 0, e2_ = 0, h2_ = 0, l2_ = 0;
    u16 ix_ = 0, iy_ = 0, sp_ = 0x0FF0, pc_ = 0;
    u8 i_ = 0, r_ = 0;
    u8 im_ = 0;
    bool iff1_ = false, iff2_ = false;
    bool halted_ = false;
    bool nmi_pending_ = false;
    bool int_pending_ = false;
    u8 int_vec_ = 0xFF;
};

} // namespace cipherngp
