#include "util/log.h"

#include "util/strings.h"

#include <atomic>
#include <iostream>
#include <mutex>

namespace jobscraper::log {

namespace {
std::atomic<Level> g_level{Level::Info};
std::mutex g_mutex;

const char* level_name(Level level) {
    switch (level) {
        case Level::Debug: return "DEBUG";
        case Level::Info:  return "INFO ";
        case Level::Warn:  return "WARN ";
        case Level::Error: return "ERROR";
    }
    return "?";
}
}  // namespace

void set_level(Level level) { g_level = level; }

void write(Level level, const std::string& message) {
    if (level < g_level.load()) return;
    std::lock_guard lock(g_mutex);
    std::cerr << utc_timestamp_iso() << ' ' << level_name(level) << ' ' << message << '\n';
}

}  // namespace jobscraper::log
