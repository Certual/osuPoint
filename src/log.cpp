#include "log.h"
#include "common.h"
#include <cstdio>
#include <cstdarg>
#include <mutex>
#include <string>

static std::mutex s_logMutex;
static FILE* s_logFile = nullptr;
static bool s_fileAttempted = false;

// Writes to the debug file only (no console). Caller must hold s_logMutex.
static void FileWriteLocked(const char* tag, const char* msg) {
    if (!g_debugMode) return;
    if (!s_logFile) {
        if (s_fileAttempted) return;
        s_fileAttempted = true;
        char exePath[MAX_PATH] = {};
        if (GetModuleFileNameA(nullptr, exePath, MAX_PATH) == 0) return;
        std::string path(exePath);
        const size_t slash = path.find_last_of("\\/");
        path = path.substr(0, slash + 1) + "osuPoint-debug.log";
        fopen_s(&s_logFile, path.c_str(), "a");
        if (!s_logFile) return;
        char stamp[32];
        const time_t now = time(nullptr);
        tm tmBuf {};
        localtime_s(&tmBuf, &now);
        strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &tmBuf);
        fprintf(s_logFile, "\n========== osu!Point session %s ==========\n", stamp);
    }
    char stamp[32];
    const time_t now = time(nullptr);
    tm tmBuf {};
    localtime_s(&tmBuf, &now);
    strftime(stamp, sizeof(stamp), "%H:%M:%S", &tmBuf);
    fprintf(s_logFile, "[%s][%s] %s\n", stamp, tag, msg);
    fflush(s_logFile);
}

void ous_log(LogLevel /*level*/, const char* tag, const char* fmt, ...) {
    char buf[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);

    std::lock_guard<std::mutex> lock(s_logMutex);
    printf("[%s] %s\n", tag, buf);
    FileWriteLocked(tag, buf);
}

void ous_log_file(const char* tag, const char* fmt, ...) {
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);

    std::lock_guard<std::mutex> lock(s_logMutex);
    FileWriteLocked(tag, buf);
}
