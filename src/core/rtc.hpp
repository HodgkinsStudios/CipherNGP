#pragma once

#include "types.hpp"

namespace cipherngp {

class Rtc {
public:
    void reset();
    void sync_host_time();

    // NGP RTC registers mapped at 0x0090 - 0x0097
    u8 read(u8 reg) const;
    void write(u8 reg, u8 value);

    // Packed BCD getters for HLE BIOS RTCGET
    u8 year() const { return year_; }
    u8 month() const { return month_; }
    u8 day() const { return day_; }
    u8 hour() const { return hour_; }
    u8 minute() const { return minute_; }
    u8 second() const { return second_; }
    u8 weekday() const { return weekday_; }

    // Serialization
    void serialize(std::vector<u8>& out) const;
    bool deserialize(const u8*& ptr, const u8* end);

private:
    static u8 to_bcd(int v);

    u8 ctrl_    = 0x01; // Enabled
    u8 year_    = 0x26;
    u8 month_   = 0x12;
    u8 day_     = 0x20;
    u8 hour_    = 0x12;
    u8 minute_  = 0x00;
    u8 second_  = 0x00;
    u8 weekday_ = 0x00;
};

} // namespace cipherngp
