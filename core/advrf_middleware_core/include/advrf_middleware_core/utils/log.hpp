#pragma once

#include <mutex>
#include <spdlog/spdlog.h>

namespace advrf::log
{
    /**
     * @brief One-time initialization of the project's spdlog configuration.
     *
     * The configured log level follows @c SPDLOG_ACTIVE_LEVEL. Log messages
     * include a timestamp, source file and line.
     */
    class Log
    {
    public:
        /**
         * @brief Initialize spdlog once in a thread-safe manner.
         *
         * Repeated calls have no effect.
         */
        static inline void init()
        {
            static std::once_flag once;
            std::call_once(once, []()
            {
            #if SPDLOG_ACTIVE_LEVEL <= SPDLOG_LEVEL_TRACE
                        spdlog::set_level(spdlog::level::trace);
            #elif SPDLOG_ACTIVE_LEVEL <= SPDLOG_LEVEL_DEBUG
                        spdlog::set_level(spdlog::level::debug);
            #elif SPDLOG_ACTIVE_LEVEL <= SPDLOG_LEVEL_INFO
                        spdlog::set_level(spdlog::level::info);
            #elif SPDLOG_ACTIVE_LEVEL <= SPDLOG_LEVEL_WARN
                        spdlog::set_level(spdlog::level::warn);
            #elif SPDLOG_ACTIVE_LEVEL <= SPDLOG_LEVEL_ERROR
                        spdlog::set_level(spdlog::level::err);
            #else
                        spdlog::set_level(spdlog::level::critical);
            #endif

                spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%^%l%$] [%s:%#] %v");
            });
        }

    private:
        Log() = delete;
    };

} // namespace advrf::log

/**
 * @brief Convenience macros forwarding to spdlog at the corresponding level.
 */
#define LOG_TRACE(...)    do { ::advrf::log::Log::init(); SPDLOG_TRACE(__VA_ARGS__); } while (false)
#define LOG_DEBUG(...)    do { ::advrf::log::Log::init(); SPDLOG_DEBUG(__VA_ARGS__); } while (false)
#define LOG_INFO(...)     do { ::advrf::log::Log::init(); SPDLOG_INFO(__VA_ARGS__); } while (false)
#define LOG_WARN(...)     do { ::advrf::log::Log::init(); SPDLOG_WARN(__VA_ARGS__); } while (false)
#define LOG_ERROR(...)    do { ::advrf::log::Log::init(); SPDLOG_ERROR(__VA_ARGS__); } while (false)
#define LOG_CRITICAL(...) do { ::advrf::log::Log::init(); SPDLOG_CRITICAL(__VA_ARGS__); } while (false)
