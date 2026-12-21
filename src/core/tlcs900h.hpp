#pragma once

#include "types.hpp"

namespace cipherngp {

class Bus;
class InterruptController;
class BiosHle;

// Toshiba TLCS-900/H (TMP95C061) 16/32-bit main CPU
class Tlcs900h {
public:
    Tlcs900h(Bus& bus, InterruptController& ints, BiosHle& bios);

    void reset(u32 entry_pc);
    int step(); // Executes one instruction, returns master clock cycles

    bool is_halted() const { return halted_; }
    void wake_from_halt() { halted_ = false; }

    // Registers & state accessors
    u32 pc() const { return pc_; }
    void set_pc(u32 v) { pc_ = v & 0xFFFFFFu; }

    u16 sr() const { return sr_; }
    void set_sr(u16 v) { sr_ = v; }

    u8 f() const { return static_cast<u8>(sr_ & 0xFF); }
    void set_f(u8 v) { sr_ = static_cast<u16>((sr_ & 0xFF00) | v); }

    u8 iff() const { return static_cast<u8>((sr_ >> 12) & 0x07); }
    u8 rfp() const { return static_cast<u8>((sr_ >> 8) & 0x03); }
    u32 bank_reg32(int bank, int pair) const { return bank_[bank & 3][pair & 3]; }
    void set_bank_reg32(int bank, int pair, u32 v) { bank_[bank & 3][pair & 3] = v; }

    // Primary 32-bit registers (index 0..3 = XWA,XBC,XDE,XHL in current bank; 4=XIX,5=XIY,6=XIZ,7=XSP)
    u32 reg32(int idx) const;
    void set_reg32(int idx, u32 val);
    u16 reg16(int idx) const;
    void set_reg16(int idx, u16 val);
    u8  reg8(int idx) const;
    void set_reg8(int idx, u8 val);

    u32 xwa() const { return reg32(0); }
    u32 xbc() const { return reg32(1); }
    u32 xde() const { return reg32(2); }
    u32 xhl() const { return reg32(3); }
    u32 xix() const { return ix_; }
    u32 xiy() const { return iy_; }
    u32 xiz() const { return iz_; }
    u32 xsp() const { return sp_; }

    void set_xwa(u32 v) { set_reg32(0, v); }
    void set_xbc(u32 v) { set_reg32(1, v); }
    void set_xde(u32 v) { set_reg32(2, v); }
    void set_xhl(u32 v) { set_reg32(3, v); }
    void set_xix(u32 v) { ix_ = v; }
    void set_xiy(u32 v) { iy_ = v; }
    void set_xiz(u32 v) { iz_ = v; }
    void set_xsp(u32 v) { sp_ = v; }

    // Flags
    enum Flag : u8 {
        FC = 1 << 0,
        FN = 1 << 1,
        FV = 1 << 2,
        FH = 1 << 4,
        FZ = 1 << 6,
        FS = 1 << 7
    };

    u64 total_cycles() const { return total_cycles_; }

    void serialize(std::vector<u8>& out) const;
    bool deserialize(const u8*& ptr, const u8* end);

private:
    enum Size : int { Byte = 0, Word = 1, Long = 2 };

    u8  fetch8();
    u16 fetch16();
    u32 fetch24();
    u32 fetch32();

    void push8(u8 v);
    void push16(u16 v);
    void push32(u32 v);
    u8   pop8();
    u16  pop16();
    u32  pop32();

    u32 read_sized(u32 addr, Size sz) const;
    void write_sized(u32 addr, Size sz, u32 val);
    u32 get_reg_sized(int r, Size sz) const;
    void set_reg_sized(int r, Size sz, u32 val);

    // 8-bit register encoding helper (0=W,1=A,2=B,3=C,4=D,5=E,6=H,7=L)
    u8  get_r8_code(u8 code) const;
    void set_r8_code(u8 code, u8 val);

    bool eval_cond(u8 cc) const;
    void set_flag(u8 mask, bool on);

    // ALU helpers
    u32 do_add(u32 a, u32 b, Size sz, bool carry_in);
    u32 do_sub(u32 a, u32 b, Size sz, bool carry_in);
    u32 do_and(u32 a, u32 b, Size sz);
    u32 do_xor(u32 a, u32 b, Size sz);
    u32 do_or(u32 a, u32 b, Size sz);
    u32 do_inc(u32 a, u32 amt, Size sz);
    u32 do_dec(u32 a, u32 amt, Size sz);
    u32 do_shift(u8 subop, u32 val, int count, Size sz);
    void set_sz_flags(u32 val, Size sz);
    static bool parity8(u8 v);

    // Decoding helpers
    bool check_interrupts();
    u32 decode_ea(u8 prefix);
    u32 get_ext_reg(u8 code, Size sz) const;
    void set_ext_reg(u8 code, Size sz, u32 val);
    int exec_reg_prefix(u8 prefix);
    int exec_ext_reg_prefix(u8 prefix);
    int exec_reg_body(Size sz, bool use_ext, u8 code_or_r, u8 op);
    int exec_src_mem_prefix(u8 prefix);
    int exec_dst_mem_prefix(u8 prefix);
    int exec_alu_op(u8 alu_id, int r, Size sz, u32 rhs);

    Bus& bus_;
    InterruptController& ints_;
    BiosHle& bios_;

    std::array<std::array<u32, 4>, 4> bank_{}; // 4 banks x (XWA, XBC, XDE, XHL)
    u32 ix_ = 0, iy_ = 0, iz_ = 0, sp_ = 0x006C00;
    u32 pc_ = 0x200040;
    u16 sr_ = 0xF800; // MAX=1, IFF=7 (interrupts masked until EI), RFP=0
    u8  f_prime_ = 0;
    bool halted_ = false;
    u64 total_cycles_ = 0;
};

} // namespace cipherngp
