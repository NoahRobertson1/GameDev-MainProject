#pragma once

#include <format>
#include <string>
#include <string_view>
#include <utility>

namespace game
{
    enum class LogLevel
    {
        Debug,
        Info,
        Warning,
        Error
    };

    // Process-wide logger. Writes timestamped lines to the console and, once
    // Init() has been called, to a log file. raylib's own messages are routed
    // through the same output.
    namespace Log
    {
        // Opens (and truncates) the log file and redirects raylib's trace log.
        // Logging before Init() still reaches the console.
        void Init(const std::string& filePath);

        // Restores raylib's default trace log and closes the log file.
        void Shutdown();

        void SetMinimumLevel(LogLevel level);
        bool IsEnabled(LogLevel level);

        void Write(LogLevel level, std::string_view message);

        template <typename... Args>
        void Debug(std::format_string<Args...> format, Args&&... args)
        {
            if (IsEnabled(LogLevel::Debug))
            {
                Write(LogLevel::Debug, std::format(format, std::forward<Args>(args)...));
            }
        }

        template <typename... Args>
        void Info(std::format_string<Args...> format, Args&&... args)
        {
            if (IsEnabled(LogLevel::Info))
            {
                Write(LogLevel::Info, std::format(format, std::forward<Args>(args)...));
            }
        }

        template <typename... Args>
        void Warning(std::format_string<Args...> format, Args&&... args)
        {
            if (IsEnabled(LogLevel::Warning))
            {
                Write(LogLevel::Warning, std::format(format, std::forward<Args>(args)...));
            }
        }

        template <typename... Args>
        void Error(std::format_string<Args...> format, Args&&... args)
        {
            if (IsEnabled(LogLevel::Error))
            {
                Write(LogLevel::Error, std::format(format, std::forward<Args>(args)...));
            }
        }
    }
}
