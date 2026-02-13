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

#ifndef TSMAP_HPP
#define TSMAP_HPP

#include <condition_variable>
#include <memory>
#include <mutex>
#include <queue>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "DataPointPayload.hpp"  // For DataPointPayload struct.
#include "ICompressor.hpp"       // For EncodingType enum.
#include "TimeSeries.hpp"        // Manages data points for a single time series.

namespace calor {

class ShardMap;
class WriteAheadLog;

/**
 * Manages a collection of TimeSeries objects for a single shard.
 *
 * TSMap serves as an internal shard within the ShardMap architecture.
 * It holds an unordered_map of TimeSeries objects, indexed by their metric
 * name. It provides thread-safe access for retrieving, creating, and iterating
 * over these time series.
 *
 * Crucially, TSMap implements an asynchronous write queue (writeQueue_)
 * and associated logic (processQueue, pushToWriteQueue,
 * popFromWriteQueue, stopQueueProcessing) to handle incoming data points
 * off the main request thread. This design improves throughput and reduces
 * latency for write operations by buffering and processing data points in a
 * dedicated worker thread.
 */
class TSMap {
 public:
  /**
   * Retrieves an existing TimeSeries or creates a new one if it
   * doesn't exist.
   *
   * This method provides thread-safe access to the internal collection of
   * TimeSeries. It first attempts to acquire a shared lock to check for
   * existence. If not found, it upgrades to an exclusive lock to safely
   * create and add a new TimeSeries.
   *
   * @param name The unique identifier for the metric.
   * @param encodingType The EncodingType to use if a new TimeSeries is
   * created.
   * @return A std::shared_ptr to the requested or newly created
   * TimeSeries.
   */
  std::shared_ptr<TimeSeries> getOrCreate(const std::string& name, EncodingType encodingType);

  /**
   * Retrieves a TimeSeries by name.
   *
   * This method provides thread-safe read-only access to an existing
   * TimeSeries. It acquires a shared lock (rw_lock_) to ensure safe
   * concurrent access.
   *
   * @param name The unique identifier for the metric.
   * @return A std::shared_ptr to the TimeSeries, or nullptr if not
   * found.
   */
  std::shared_ptr<TimeSeries> get(const std::string& name) const;

  /**
   * Returns a constant reference to a vector containing all managed
   * TimeSeries objects.
   *
   * This method is primarily used for iteration purposes (e.g., by the
   * ReaperService).
   * Note: The caller is responsible for acquiring a shared lock
   * (std::shared_lock) on rw_lock_ before calling this method and holding
   * it for the duration of iteration to ensure thread safety and prevent
   * modifications to the underlying ts_vector_ while it's being read.
   *
   * @return A const std::vector<std::shared_ptr<TimeSeries>>& containing
   * all TimeSeries.
   */
  const std::vector<std::shared_ptr<TimeSeries>>& getAllSeries() const {
    // Note: Caller must acquire shared_lock on rw_lock_
    return ts_vector_;
  }

  /**
   * Returns the number of unique TimeSeries objects currently
   * managed by this TSMap.
   * @return The count of time series.
   */
  size_t size() const {
    std::shared_lock lock(rw_lock_);
    return ts_vector_.size();
  }

  mutable std::shared_mutex rw_lock_;

  void pushToWriteQueue(std::unique_ptr<DataPointPayload> payload);
  std::unique_ptr<DataPointPayload> popFromWriteQueue();
  void processQueue(std::shared_ptr<ShardMap> shardMap, std::shared_ptr<WriteAheadLog> wal);
  void stopQueueProcessing();

 private:
  std::unordered_map<std::string, std::shared_ptr<TimeSeries>> ts_hashmap_;
  std::vector<std::shared_ptr<TimeSeries>> ts_vector_;

  std::queue<std::unique_ptr<DataPointPayload>> writeQueue_;
  std::mutex writeQueueMutex_;
  std::condition_variable writeQueueCV_;
  bool stopProcessing_ = false;
};
}  // namespace calor

#endif
