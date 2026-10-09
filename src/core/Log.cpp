#include "core/Log.h"

#include <raylib.h>

#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>

namespace game::Log
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        const Clock::time_point startTime = Clock::now();

        std::mutex outputMutex;
        std::ofstream logFile;

#ifdef NDEBUG
        std::atomic<LogLevel> minimumLevel = LogLevel::Info;
#else
        std::atomic<LogLevel> minimumLevel = LogLevel::Debug;
#endif

        std::string_view LevelName(LogLevel level)
        {
            switch (level)
            {
            case LogLevel::Debug:
                return "DEBUG";
            case LogLevel::Info:
                return "INFO ";
            case LogLevel::Warning:
                return "WARN ";
            case LogLevel::Error:
                return "ERROR";
            }
            return "?????";
        }

        LogLevel FromRaylibLevel(int raylibLevel)
        {
            switch (raylibLevel)
            {
            case LOG_TRACE:
            case LOG_DEBUG:
                return LogLevel::Debug;
            case LOG_WARNING:
                return LogLevel::Warning;
            case LOG_ERROR:
            case LOG_FATAL:
                return LogLevel::Error;
            default:
                return LogLevel::Info;
            }
        }

        void RaylibTraceLog(int raylibLevel, const char* text, va_list args)
        {
            const LogLevel level = FromRaylibLevel(raylibLevel);
            if (!IsEnabled(level))
            {
                return;
            }

            va_list sizeArgs;
            va_copy(sizeArgs, args);
            const int length = std::vsnprintf(nullptr, 0, text, sizeArgs);
            va_end(sizeArgs);

            if (length < 0)
            {
                Write(level, "raylib: <unformattable message>");
                return;
            }

            std::string message(static_cast<std::size_t>(length), '\0');
            std::vsnprintf(message.data(), message.size() + 1, text, args);
            Write(level, "raylib: " + message);
        }
    }

    void Init(const std::string& filePath)
    {
        const std::filesystem::path path(filePath);
        bool opened = false;
        {
            std::lock_guard lock(outputMutex);
            std::error_code error;
            if (path.has_parent_path())
            {
                std::filesystem::create_directories(path.parent_path(), error);
            }
            logFile.open(path, std::ios::out | std::ios::trunc);
            opened = logFile.is_open();
        }

        SetTraceLogCallback(RaylibTraceLog);

        if (opened)
        {
            std::error_code error;
            const std::filesystem::path absolute = std::filesystem::absolute(path, error);
            Info("Logging to '{}'", (error ? path : absolute).string());
        }
        else
        {
            Warning("Could not open log file '{}'; logging to the console only", filePath);
        }
    }

    void Shutdown()
    {
        SetTraceLogCallback(nullptr);

        std::lock_guard lock(outputMutex);
        logFile.close();
    }

    void SetMinimumLevel(LogLevel level)
    {
        minimumLevel = level;
    }

    bool IsEnabled(LogLevel level)
    {
        return level >= minimumLevel.load();
    }

    void Write(LogLevel level, std::string_view message)
    {
        if (!IsEnabled(level))
        {
            return;
        }

        const std::chrono::duration<double> elapsed = Clock::now() - startTime;
        const std::string line = std::format("[{:9.3f}] [{}] {}\n", elapsed.count(), LevelName(level), message);

        std::lock_guard lock(outputMutex);
        std::ostream& console = level >= LogLevel::Warning ? std::cerr : std::cout;
        console << line;

        if (logFile.is_open())
        {
            logFile << line;
            logFile.flush(); // Keep the file useful if the game crashes
        }
    }
}
