#pragma once

#include <cstdio>
#include <cstdarg>

namespace cipherngp {

enum class LogLevel {
    Debug = 0,
    Info  = 1,
    Warn  = 2,
    Error = 3,
    None  = 4
};

class Logger {
public:
    static void set_level(LogLevel lvl) { level_ = lvl; }
    static LogLevel level() { return level_; }

    static void log(LogLevel lvl, const char* tag, const char* fmt, ...) {
        if (static_cast<int>(lvl) < static_cast<int>(level_)) return;
        const char* prefix = "INFO";
        switch (lvl) {
            case LogLevel::Debug: prefix = "DBG "; break;
            case LogLevel::Info:  prefix = "INFO"; break;
            case LogLevel::Warn:  prefix = "WARN"; break;
            case LogLevel::Error: prefix = "ERR "; break;
            default: break;
        }
        std::fprintf(stderr, "[CipherNGP][%s][%s] ", prefix, tag);
        va_list args;
        va_start(args, fmt);
        std::vfprintf(stderr, fmt, args);
        va_end(args);
        std::fprintf(stderr, "\n");
    }

private:
    static inline LogLevel level_ = LogLevel::Info;
};

#define CNGP_LOG_DEBUG(tag, ...) ::cipherngp::Logger::log(::cipherngp::LogLevel::Debug, tag, __VA_ARGS__)
#define CNGP_LOG_INFO(tag, ...)  ::cipherngp::Logger::log(::cipherngp::LogLevel::Info,  tag, __VA_ARGS__)
#define CNGP_LOG_WARN(tag, ...)  ::cipherngp::Logger::log(::cipherngp::LogLevel::Warn,  tag, __VA_ARGS__)
#define CNGP_LOG_ERROR(tag, ...) ::cipherngp::Logger::log(::cipherngp::LogLevel::Error, tag, __VA_ARGS__)

} // namespace cipherngp
