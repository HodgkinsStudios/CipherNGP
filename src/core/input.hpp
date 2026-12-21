#pragma once

#include "types.hpp"

namespace cipherngp {

class Input {
public:
    void reset();
    void set_button(Button btn, bool pressed);
    void set_state(u8 mask);
    u8 state() const { return state_; }

    // Register 0x00B0 read (bits 0-6 active-high in NGP hardware for D-pad/A/B/Option)
    u8 read_reg() const;
    // Register 0x00B1 (power/battery/sub-control)
    u8 read_status() const;

private:
    u8 state_ = 0;
};

} // namespace cipherngp
