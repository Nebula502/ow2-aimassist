#pragma once

namespace log_ {
void init(const char* path, bool verbose);
void shutdown();
void info(const char* fmt, ...);
void debug(const char* fmt, ...);
void error(const char* fmt, ...);
}
