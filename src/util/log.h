#pragma once

#include <sstream>
#include <string>

namespace jobscraper::log {

enum class Level { Debug, Info, Warn, Error };

void set_level(Level level);
void write(Level level, const std::string& message);

template <typename... Args>
std::string format(Args&&... args) {
    std::ostringstream os;
    (os << ... << args);
    return os.str();
}

template <typename... Args> void debug(Args&&... a) { write(Level::Debug, format(std::forward<Args>(a)...)); }
template <typename... Args> void info(Args&&... a)  { write(Level::Info,  format(std::forward<Args>(a)...)); }
template <typename... Args> void warn(Args&&... a)  { write(Level::Warn,  format(std::forward<Args>(a)...)); }
template <typename... Args> void error(Args&&... a) { write(Level::Error, format(std::forward<Args>(a)...)); }

}  // namespace jobscraper::log
