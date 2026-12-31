#include "logger.hpp"

#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <string>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace {
std::mutex g_mtx;
FILE*      g_file    = nullptr;
bool       g_verbose = false;

void writeLine(const char* tag, const char* fmt, va_list args) {
    char msg[1024];
    vsnprintf(msg, sizeof(msg), fmt, args);

    SYSTEMTIME st{};
    GetLocalTime(&st);

    char line[1200];
    snprintf(line, sizeof(line), "[%02d:%02d:%02d.%03d][%s] %s\n",
             st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, tag, msg);

    std::lock_guard<std::mutex> lk(g_mtx);
    // ملاحظة: OutputDebugStringA اتشال من هنا — لو في أي أداة/ديبَجر على الجهاز ماسك
    // DBWinMutex (قفل على مستوى النظام) فالنداء ممكن يعلّق الخيط وهو ماسك g_mtx،
    // وبعدها خيط التصويب يعلّق على نفس القفل → البرنامج كله "Not Responding".
    // الكتابة على stdout فقط إذا كان الكونسول ظاهراً (في وضع GUI الكونسول مفصول بـ FreeConsole).
    {
        HWND cw = GetConsoleWindow();
        if (cw != nullptr && IsWindowVisible(cw)) {
            fputs(line, stdout);
            fflush(stdout);
        }
    }
    if (g_file) {
        fputs(line, g_file);
        fflush(g_file);
    }
}
} // namespace

namespace log_ {

void init(const char* path, bool verbose) {
    g_verbose = verbose;
    if (path && *path) {
        // تدوير اللوج لو كبر (> 4 MB) عشان ما يكبر بلا حدود
        WIN32_FILE_ATTRIBUTE_DATA fad{};
        if (GetFileAttributesExA(path, GetFileExInfoStandard, &fad)) {
            const ULONGLONG sz = (static_cast<ULONGLONG>(fad.nFileSizeHigh) << 32) | fad.nFileSizeLow;
            if (sz > 4ull * 1024 * 1024) {
                const std::string oldPath = std::string(path) + ".old";
                DeleteFileA(oldPath.c_str());
                MoveFileA(path, oldPath.c_str());
            }
        }
        g_file = fopen(path, "a");
    }
}

void shutdown() {
    std::lock_guard<std::mutex> lk(g_mtx);
    if (g_file) {
        fclose(g_file);
        g_file = nullptr;
    }
}

void info(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    writeLine("INFO", fmt, args);
    va_end(args);
}

void debug(const char* fmt, ...) {
    if (!g_verbose) return;
    va_list args;
    va_start(args, fmt);
    writeLine("DBG ", fmt, args);
    va_end(args);
}

void error(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    writeLine("ERR ", fmt, args);
    va_end(args);
}

} // namespace log_
