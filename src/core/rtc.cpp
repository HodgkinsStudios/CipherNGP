#include "rtc.hpp"
#include <ctime>
#include <cstring>

namespace cipherngp {

u8 Rtc::to_bcd(int v) {
    v = (v < 0) ? 0 : (v % 100);
    return static_cast<u8>(((v / 10) << 4) | (v % 10));
}

void Rtc::reset() {
    ctrl_ = 0x01;
    sync_host_time();
}

void Rtc::sync_host_time() {
    std::time_t now = std::time(nullptr);
    std::tm tm_buf{};
#if defined(_WIN32)
    localtime_s(&tm_buf, &now);
#else
    localtime_r(&now, &tm_buf);
#endif
    year_    = to_bcd(tm_buf.tm_year % 100);
    month_   = to_bcd(tm_buf.tm_mon + 1);
    day_     = to_bcd(tm_buf.tm_mday);
    hour_    = to_bcd(tm_buf.tm_hour);
    minute_  = to_bcd(tm_buf.tm_min);
    second_  = to_bcd(tm_buf.tm_sec);
    weekday_ = static_cast<u8>(tm_buf.tm_wday & 0x07);
}

u8 Rtc::read(u8 reg) const {
    switch (reg & 0x07) {
        case 0: return ctrl_;
        case 1: return year_;
        case 2: return month_;
        case 3: return day_;
        case 4: return hour_;
        case 5: return minute_;
        case 6: return second_;
        case 7: return weekday_;
        default: return 0x00;
    }
}

void Rtc::write(u8 reg, u8 value) {
    switch (reg & 0x07) {
        case 0: ctrl_ = value; break;
        case 1: year_ = value; break;
        case 2: month_ = value; break;
        case 3: day_ = value; break;
        case 4: hour_ = value; break;
        case 5: minute_ = value; break;
        case 6: second_ = value; break;
        case 7: weekday_ = value & 0x07; break;
        default: break;
    }
}

void Rtc::serialize(std::vector<u8>& out) const {
    out.push_back(ctrl_);
    out.push_back(year_);
    out.push_back(month_);
    out.push_back(day_);
    out.push_back(hour_);
    out.push_back(minute_);
    out.push_back(second_);
    out.push_back(weekday_);
}

bool Rtc::deserialize(const u8*& ptr, const u8* end) {
    if (static_cast<std::size_t>(end - ptr) < 8) return false;
    ctrl_    = *ptr++;
    year_    = *ptr++;
    month_   = *ptr++;
    day_     = *ptr++;
    hour_    = *ptr++;
    minute_  = *ptr++;
    second_  = *ptr++;
    weekday_ = *ptr++;
    return true;
}

} // namespace cipherngp
