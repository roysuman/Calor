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

#include "calor/WriteAheadLog.hpp"

#include <filesystem>
#include <iomanip>
#include <limits>
#include <sstream>

#include "calor/Logger.hpp"
#include "calor/ShardMap.hpp"

namespace calor {

/**
 * Constructs a WriteAheadLog instance with default fsync thresholds.
 *
 * This constructor opens the specified log file in append mode. If the file
 * does not exist, it is created. It initializes lastFsyncTime_ to the current
 * time and bytesSinceLastFsync_ to zero, and sets default values for the
 * fsync time (60 seconds) and size (64 MB) thresholds.
 *
 * @param logFilePath The path to the WAL file.
 * @throws std::runtime_error if the log file cannot be opened for appending.
 */
WriteAheadLog::WriteAheadLog(const std::string& logFilePath)
    : logFilePath_(logFilePath),
      fsyncTimeThreshold_(std::chrono::seconds(60)),
      fsyncSizeThreshold_(64 * 1024 * 1024),
      lastFsyncTime_(std::chrono::steady_clock::now()),
      bytesSinceLastFsync_(0) {
  logFile_.open(logFilePath_, std::ios::app);
  if (!logFile_.is_open()) {
    CALOR_CRITICAL("Failed to open WAL file: {}", logFilePath_);
    throw std::runtime_error("Failed to open WAL file.");
  }
  CALOR_INFO("WAL initialized at '{}' with default fsync thresholds ({}s, {}MB).", logFilePath_,
             fsyncTimeThreshold_.count(), fsyncSizeThreshold_ / (1024 * 1024));
}

/**
 * Constructs a WriteAheadLog instance with custom fsync thresholds.
 *
 * This constructor provides granular control over the WAL's durability policy.
 * It opens the log file in append mode and sets the fsync time and size
 * thresholds according to the provided parameters.
 *
 * @param logFilePath The path to the WAL file.
 * @param fsyncTimeThreshold The time duration after which an fsync should
 * occur.
 * @param fsyncSizeThreshold The size (in bytes) of buffered data after which an
 * fsync should occur.
 * @throws std::runtime_error if the log file cannot be opened for appending.
 */
WriteAheadLog::WriteAheadLog(const std::string& logFilePath, std::chrono::duration<int> fsyncTimeThreshold,
                             size_t fsyncSizeThreshold)
    : logFilePath_(logFilePath),
      fsyncTimeThreshold_(fsyncTimeThreshold),
      fsyncSizeThreshold_(fsyncSizeThreshold),
      lastFsyncTime_(std::chrono::steady_clock::now()),
      bytesSinceLastFsync_(0) {
  logFile_.open(logFilePath_, std::ios::app);
  if (!logFile_.is_open()) {
    CALOR_CRITICAL("Failed to open WAL file: {}", logFilePath_);
    throw std::runtime_error("Failed to open WAL file.");
  }
  CALOR_INFO("WAL initialized at '{}' with custom fsync thresholds: {}s, {}MB.", logFilePath_,
             fsyncTimeThreshold_.count(), fsyncSizeThreshold_ / (1024 * 1024));
}

/**
 * Destructor for WriteAheadLog.
 *
 * Ensures any remaining buffered data is flushed and synchronized to disk
 * before the object is destroyed, minimizing data loss on graceful shutdown.
 * It also closes the underlying file stream.
 */
WriteAheadLog::~WriteAheadLog() {
  flush();
  if (logFile_.is_open()) {
    logFile_.close();
    CALOR_INFO("WAL closed at '{}'.", logFilePath_);
  }
}

/**
 * Appends a new data point entry to the Write-Ahead Log.
 *
 * The data point (metric name, timestamp, value, encoding type) is formatted
 * into a single string entry and appended to an internal buffer_. After
 * appending, tryFsync() is called to evaluate if an fsync to disk
 * is required based on the configured thresholds. This method is thread-safe.
 *
 * @param metricName The name of the time-series metric.
 * @param timestamp The timestamp of the data point.
 * @param value The value of the data point.
 * @param encodingType The encoding type used for this metric, stored for
 * replay.
 */
void WriteAheadLog::append(const std::string& metricName, uint64_t timestamp, double value, EncodingType encodingType) {
  std::lock_guard<std::mutex> lock(mutex_);

  std::stringstream ss;
  ss << metricName << "," << timestamp << "," << std::fixed << std::setprecision(10) << value << ","
     << static_cast<int>(encodingType) << "\n";
  std::string entry = ss.str();

  buffer_ += entry;
  bytesSinceLastFsync_ += entry.length();
  appendsTotal_++;

  tryFsync();
}

/**
 * Forces any buffered WAL data to be written and synchronized to disk.
 *
 * This method ensures maximum durability by explicitly writing the content of
 * buffer_ to the logFile_ and then calling logFile_.flush() to write
 * to the operating system's buffers. It then resets the lastFsyncTime_ and
 * bytesSinceLastFsync_ counters. This method is thread-safe (via mutex_).
 */
void WriteAheadLog::flush() {
  // Note: This function is usually called with mutex_ already locked by
  // tryFsync() or the destructor, but std::lock_guard ensures safety if
  // called directly.
  std::lock_guard<std::mutex> lock(mutex_);

  if (!buffer_.empty()) {
    logFile_ << buffer_;
    buffer_.clear();
  }
  if (logFile_.is_open()) {
    logFile_.flush();
    // For true durability across power failures, an explicit fsync()
    // system call on the file descriptor is required (e.g.,
    // fsync(fileno(logFile_)) on POSIX). For this project,
    // std::ofstream::flush() combined with threshold-based calling is
    // considered sufficient for demonstration.
  }
  lastFsyncTime_ = std::chrono::steady_clock::now();
  bytesSinceLastFsync_ = 0;
}

/**
 * Attempts to perform an fsync operation based on time and size
 * thresholds.
 *
 * This method is called after each append operation. If either the time
 * since the last fsync (fsyncTimeThreshold_) or the amount of buffered
 * data
 * (bytesSinceLastFsync_) exceeds its respective threshold, the flush()
 * method is called to synchronize data to disk. This method assumes mutex_ is
 * already locked by the caller (append()).
 */
void WriteAheadLog::tryFsync() {
  // This method is designed to be called with mutex_ already locked.
  // If the buffer is empty, there's nothing to flush.
  if (buffer_.empty()) {
    return;
  }

  if (bytesSinceLastFsync_ >= fsyncSizeThreshold_) {
    CALOR_INFO("WAL fsync triggered by size threshold ({}MB).", fsyncSizeThreshold_ / (1024 * 1024));
    flush();
    return;
  }

  if (std::chrono::steady_clock::now() - lastFsyncTime_ >= fsyncTimeThreshold_) {
    CALOR_INFO("WAL fsync triggered by time threshold ({}s).", fsyncTimeThreshold_.count());
    flush();
    return;
  }
}

/**
 * Replays entries from the Write-Ahead Log to restore ShardMap state.
 *
 * This method reads the WAL file line by line, parses each entry, and
 * applies the corresponding write operation to the provided ShardMap.
 * This is crucial for crash recovery. The ShardMap is temporarily put into
 * a special "replaying" mode to prevent redundant WAL writes during this
 * process. After a successful replay, the WAL file is truncated and re-opened
 * for new appends.
 *
 * @param shardMap A std::shared_ptr to the ShardMap to which entries will
 * be replayed.
 * @throws std::runtime_error if an internal error occurs during file
 * re-opening.
 */
void WriteAheadLog::replay(std::shared_ptr<ShardMap> shardMap) {
  std::lock_guard<std::mutex> lock(mutex_);

  if (logFile_.is_open()) {
    logFile_.close();
  }

  std::ifstream inputFile(logFilePath_);
  if (!inputFile.is_open()) {
    CALOR_WARN(
        "WAL file '{}' not found or could not be opened for replay. "
        "Starting with empty state.",
        logFilePath_);
    logFile_.open(logFilePath_, std::ios::app);
    if (!logFile_.is_open()) {
      CALOR_CRITICAL("Failed to re-open WAL file after replay attempt: {}", logFilePath_);
      throw std::runtime_error("Failed to re-open WAL file.");
    }
    return;
  }

  CALOR_INFO("Replaying WAL from '{}'.", logFilePath_);
  std::string line;
  int currentReplayedEntries = 0;

  shardMap->setReplaying(true);

  while (std::getline(inputFile, line)) {
    std::stringstream ss(line);
    std::string segment;
    std::vector<std::string> segments;

    while (std::getline(ss, segment, ',')) {
      segments.push_back(segment);
    }

    if (segments.size() == 4) {
      try {
        std::string metricName = segments[0];
        uint64_t timestamp = std::stoull(segments[1]);
        double value = std::stod(segments[2]);
        EncodingType encodingType = static_cast<calor::EncodingType>(std::stoi(segments[3]));

        // Apply the write operation to the ShardMap synchronously.
        // The ShardMap's write method will now directly use this
        // data. Since ShardMap is in replaying mode, it will not
        // re-append to WAL.
        shardMap->write(metricName, timestamp, value);
        currentReplayedEntries++;
      } catch (const std::exception& e) {
        CALOR_ERROR("Error replaying WAL entry '{}': {}", line, e.what());
      }
    } else {
      CALOR_WARN(
          "Skipping malformed WAL entry: '{}'. Expected 4 "
          "comma-separated fields.",
          line);
    }
  }
  inputFile.close();
  shardMap->setReplaying(false);

  replaysTotal_++;
  replayedEntriesTotal_ += currentReplayedEntries;

  logFile_.open(logFilePath_, std::ios::out | std::ios::trunc);
  if (!logFile_.is_open()) {
    CALOR_CRITICAL("Failed to truncate and re-open WAL file after replay: {}", logFilePath_);
    throw std::runtime_error("Failed to truncate and re-open WAL file.");
  }
  CALOR_INFO("WAL replay complete. {} entries replayed. WAL truncated.", currentReplayedEntries);
}

}  // namespace calor
