#include "input.hpp"

namespace cipherngp {

void Input::reset() {
    state_ = 0;
}

void Input::set_button(Button btn, bool pressed) {
    const u8 bit = static_cast<u8>(btn);
    if (pressed) {
        state_ |= bit;
    } else {
        state_ &= static_cast<u8>(~bit);
    }
}

void Input::set_state(u8 mask) {
    state_ = mask;
}

u8 Input::read_reg() const {
    // NGP 0x00B0: Bit0=Up, Bit1=Down, Bit2=Left, Bit3=Right, Bit4=A, Bit5=B, Bit6=Option
    return static_cast<u8>(state_ & 0x7F);
}

u8 Input::read_status() const {
    // Bit0=Power button, Bit1=Sub-battery OK (1)
    return static_cast<u8>(((state_ & static_cast<u8>(Button::Power)) ? 0x01 : 0x00) | 0x02);
}

} // namespace cipherngp
