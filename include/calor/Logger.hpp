// MIT License

// Copyright (c) 2023

// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:

// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.

// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

#pragma once  // Ensure this header is included only once

// Define SPDLOG_ACTIVE_LEVEL before including spdlog.h to enable compile-time
// stripping of log messages at levels below SPDLOG_ACTIVE_LEVEL. This is a
// performance optimization to prevent unnecessary code generation and
// execution.
#ifndef SPDLOG_ACTIVE_LEVEL
#define SPDLOG_ACTIVE_LEVEL SPDLOG_LEVEL_DEBUG
#endif

#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>

#include <memory>
#include <vector>

namespace calor {

/**
 * Static class providing a global, thread-safe logger instance for the
 * Calor engine.
 *
 * This Log class acts as a central point for all logging within the
 * application. It uses the spdlog library, configured with multiple sinks for
 * console and file output. The logger is initialized lazily and thread-safely
 * upon its first access.
 *
 * Log messages are formatted to include timestamp, log level, source file, line
 * number, and the actual message, aiding in debugging and production
 * monitoring.
 */
class Log {
 public:
  /**
   * Retrieves the singleton instance of the spdlog::logger.
   *
   * The logger is initialized once (thread-safely) upon the first call to
   * this method. It configures a console sink (errors only) and a file sink
   * (errors only) by default, with a custom pattern.
   *
   * @return A std::shared_ptr reference to the configured spdlog::logger
   * instance.
   */
  static std::shared_ptr<spdlog::logger>& GetInternalLogger() {
    // Thread-safe Lazy Initialization (guaranteed by C++11/17 static
    // initialization rules).
    static auto s_logger = []() {
      auto console_sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
      console_sink->set_level(spdlog::level::info);

      auto file_sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>("calor_debug.log", true);
      file_sink->set_level(spdlog::level::info);

      std::vector<spdlog::sink_ptr> sinks{console_sink, file_sink};

      auto logger = std::make_shared<spdlog::logger>("CALOR", sinks.begin(), sinks.end());

      logger->set_level(spdlog::level::debug);

      logger->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%^%l%$] [%s:%#] %v");

      return logger;
    }();

    return s_logger;
  }
};

}  // namespace calor

// These macros provide a convenient and consistent way to log messages
// throughout the Calor codebase.

/** Logs a TRACE level message. */
#define CALOR_TRACE(...) SPDLOG_LOGGER_CALL(::calor::Log::GetInternalLogger(), spdlog::level::trace, __VA_ARGS__)
/** Logs a DEBUG level message. */
#define CALOR_DEBUG(...) SPDLOG_LOGGER_CALL(::calor::Log::GetInternalLogger(), spdlog::level::debug, __VA_ARGS__)
/** Logs an INFO level message. */
#define CALOR_INFO(...) SPDLOG_LOGGER_CALL(::calor::Log::GetInternalLogger(), spdlog::level::info, __VA_ARGS__)
/** Logs a WARN level message. */
#define CALOR_WARN(...) SPDLOG_LOGGER_CALL(::calor::Log::GetInternalLogger(), spdlog::level::warn, __VA_ARGS__)
/** Logs an ERROR level message. */
#define CALOR_ERROR(...) SPDLOG_LOGGER_CALL(::calor::Log::GetInternalLogger(), spdlog::level::err, __VA_ARGS__)
/** Logs a CRITICAL level message. */
#define CALOR_CRITICAL(...) SPDLOG_LOGGER_CALL(::calor::Log::GetInternalLogger(), spdlog::level::critical, __VA_ARGS__)
