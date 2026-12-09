#pragma once

#include <cstdint>
#include <cstdio>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace primordia {

enum class LogLevel : uint8_t {
    Info = 0,
    Warn = 1,
    Error = 2,
    GlDebug = 3,
    Shader = 4
};

struct LogEntry {
    LogLevel level = LogLevel::Info;
    std::string message;
};

class Logger {
public:
    static Logger& Instance() {
        static Logger instance;
        return instance;
    }

    void Log(LogLevel level, const std::string& msg) {
        std::lock_guard<std::mutex> lock(mutex_);
        const char* prefix = "[INFO]";
        switch (level) {
            case LogLevel::Info:    prefix = "[INFO]"; break;
            case LogLevel::Warn:    prefix = "[WARN]"; break;
            case LogLevel::Error:   prefix = "[ERROR]"; break;
            case LogLevel::GlDebug: prefix = "[GL]"; break;
            case LogLevel::Shader:  prefix = "[SHADER]"; break;
        }
        std::fprintf(stderr, "%s %s\n", prefix, msg.c_str());
        entries_.push_back(LogEntry{level, std::string(prefix) + " " + msg});
        if (entries_.size() > kMaxEntries) {
            entries_.pop_front();
        }
    }

    void Info(const std::string& msg)    { Log(LogLevel::Info, msg); }
    void Warn(const std::string& msg)    { Log(LogLevel::Warn, msg); }
    void Error(const std::string& msg)   { Log(LogLevel::Error, msg); }
    void GlDebug(const std::string& msg) { Log(LogLevel::GlDebug, msg); }
    void Shader(const std::string& msg)  { Log(LogLevel::Shader, msg); }

    std::vector<LogEntry> Snapshot() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return {entries_.begin(), entries_.end()};
    }

    void Clear() {
        std::lock_guard<std::mutex> lock(mutex_);
        entries_.clear();
    }

private:
    static constexpr size_t kMaxEntries = 512;
    mutable std::mutex mutex_;
    std::deque<LogEntry> entries_;
};

} // namespace primordia
