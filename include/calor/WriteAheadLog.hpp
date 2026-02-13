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

#ifndef CALOR_WRITE_AHEAD_LOG_HPP
#define CALOR_WRITE_AHEAD_LOG_HPP

#include <chrono>
#include <fstream>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

#include "calor/ICompressor.hpp"

namespace calor {

class ShardMap;

/**
 * Implements a Write-Ahead Log (WAL) for data durability and crash
 * recovery.
 *
 * The WriteAheadLog ensures that all write operations are recorded to
 * persistent storage before being applied to the in-memory data structures.
 * This guarantees that in the event of a crash, the system can replay the log
 * and restore its state, preventing data loss.
 *
 * It employs a buffering mechanism and configurable fsync policies
 * (time-based and/or size-based) to balance durability with performance. WAL
 * entries are currently stored as plain text (metric, timestamp, value,
 * encodingType) for simplicity and easy parsing during replay.
 */
class WriteAheadLog {
 public:
  /**
   * Constructs a WriteAheadLog instance with a specified log file
   * path and default fsync thresholds.
   *
   * The default thresholds are typically 60 seconds and 64MB, ensuring a
   * balance between data durability and write performance.
   *
   * @param logFilePath The path to the WAL file. The file is opened in append
   * mode.
   * @throws std::runtime_error if the log file cannot be opened.
   */
  explicit WriteAheadLog(const std::string& logFilePath);

  /**
   * Constructs a WriteAheadLog instance with specified log file path
   * and custom fsync thresholds.
   *
   * This constructor allows fine-grained control over when buffered WAL
   * entries are synchronized to disk, enabling customization based on
   * durability requirements and performance characteristics.
   *
   * @param logFilePath The path to the WAL file. The file is opened in append
   * mode.
   * @param fsyncTimeThreshold The time duration after which an fsync should
   * occur.
   * @param fsyncSizeThreshold The size (in bytes) of buffered data after
   * which an fsync should occur.
   * @throws std::runtime_error if the log file cannot be opened.
   */
  explicit WriteAheadLog(const std::string& logFilePath, std::chrono::duration<int> fsyncTimeThreshold,
                         size_t fsyncSizeThreshold);

  /**
   * Destructor for WriteAheadLog.
   * Ensures any remaining buffered data is flushed and synchronized to disk
   * before the object is destroyed, minimizing data loss on graceful
   * shutdown.
   */
  ~WriteAheadLog();

  /**
   * Appends a new data point entry to the Write-Ahead Log.
   *
   * The data point (metric name, timestamp, value, encoding type) is
   * formatted into a string and appended to an internal buffer. The
   * tryFsync() method is called after each append to determine if an
   * fsync to disk is required based on configured thresholds.
   *
   * @param metricName The name of the time-series metric.
   * @param timestamp The timestamp of the data point.
   * @param value The value of the data point.
   * @param encodingType The encoding type used for this metric, stored for
   * replay.
   */
  void append(const std::string& metricName, uint64_t timestamp, double value, EncodingType encodingType);

  /**
   * Replays entries from the Write-Ahead Log to restore ShardMap
   * state.
   *
   * This method reads the WAL file from the beginning, parses each entry, and
   * applies the corresponding write operation to the provided ShardMap.
   * This is crucial for crash recovery, ensuring that all committed (buffered
   * and fsynced) data is restored. The ShardMap is temporarily put into a
   * special "replaying" mode to prevent redundant WAL writes during this
   * process.
   *
   * @param shardMap A std::shared_ptr to the ShardMap to which entries
   * will be replayed.
   * @throws std::runtime_error if the WAL file cannot be opened or parsed,
   * or if an entry is malformed.
   */
  void replay(std::shared_ptr<ShardMap> shardMap);

  /**
   * Forces any buffered WAL data to be written and synchronized to
   * disk.
   *
   * This method explicitly flushes the internal buffer to logFile_,
   * then calls logFile_.flush() to write to the operating system's buffers.
   * Note that for true durability (writing to physical disk), a
   * system-specific fsync() system call would typically be required after
   * flush(). This method updates lastFsyncTime_ and
   * bytesSinceLastFsync_.
   */
  void flush();

  size_t getAppendsTotal() const { return appendsTotal_; }
  size_t getReplaysTotal() const { return replaysTotal_; }
  size_t getReplayedEntriesTotal() const { return replayedEntriesTotal_; }

 private:
  /**
   * Attempts to perform an fsync operation based on time and size
   * thresholds.
   *
   * This method is called after each append operation. If either the time
   * since the last fsync (fsyncTimeThreshold_) or the amount of buffered
   * data
   * (bytesSinceLastFsync_) exceeds its respective threshold, the flush()
   * method is called to synchronize data to disk. This is a non-blocking
   * check.
   */
  void tryFsync();

  std::string logFilePath_;
  std::ofstream logFile_;
  std::mutex mutex_;

  std::string buffer_;
  std::chrono::steady_clock::time_point lastFsyncTime_;
  std::chrono::duration<int> fsyncTimeThreshold_;
  size_t fsyncSizeThreshold_;
  size_t bytesSinceLastFsync_;

  size_t appendsTotal_ = 0;
  size_t replaysTotal_ = 0;
  size_t replayedEntriesTotal_ = 0;
};

}  // namespace calor

#endif
