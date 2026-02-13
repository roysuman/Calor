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

#include "calor/TSMap.hpp"

#include "calor/DataPointPayload.hpp"  // For DataPointPayload
#include "calor/Logger.hpp"            // For CALOR_INFO, CALOR_ERROR
#include "calor/ShardMap.hpp"          // For ShardMap (to check isReplaying())
#include "calor/WriteAheadLog.hpp"     // For WriteAheadLog (to append entries)

namespace calor {

/**
 * Retrieves an existing TimeSeries or creates a new one if it doesn't
 * exist.
 *
 * Implements a double-checked locking pattern to efficiently handle concurrent
 * access. It first attempts a shared lock for read-only access. If the
 * TimeSeries is not found, it escalates to an exclusive write lock to safely
 * create and insert a new TimeSeries into both the ts_hashmap_ and
 * ts_vector_.
 *
 * @param name The unique identifier for the metric.
 * @param encodingType The EncodingType to use if a new TimeSeries is
 * created.
 * @return A std::shared_ptr to the requested or newly created
 * TimeSeries.
 */
std::shared_ptr<TimeSeries> TSMap::getOrCreate(const std::string& name, EncodingType encodingType) {
  // --- Phase 1: Shared Read ---
  {
    std::shared_lock<std::shared_mutex> read_lock(rw_lock_);
    auto it = ts_hashmap_.find(name);
    if (it != ts_hashmap_.end()) {
      return it->second;
    }
  }

  // --- Phase 2: Exclusive Write ---
  std::unique_lock<std::shared_mutex> write_lock(rw_lock_);

  // --- Phase 3: Double-Check ---
  auto it = ts_hashmap_.find(name);
  if (it != ts_hashmap_.end()) {
    return it->second;
  }

  auto ts = std::make_shared<TimeSeries>(name, encodingType);

  ts_hashmap_[name] = ts;
  ts_vector_.push_back(ts);
  CALOR_DEBUG("Created new TimeSeries for metric '{}' in TSMap.", name);
  return ts;
}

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
std::shared_ptr<TimeSeries> TSMap::get(const std::string& name) const {
  std::shared_lock<std::shared_mutex> read_lock(rw_lock_);
  auto it = ts_hashmap_.find(name);
  if (it != ts_hashmap_.end()) {
    return it->second;
  }
  return nullptr;
}

/**
 * Pushes a DataPointPayload onto the asynchronous write queue.
 *
 * This method is thread-safe and non-blocking, designed to be called by
 * multiple incoming request handlers (e.g., from the HTTP /write endpoint).
 * It acquires writeQueueMutex_ to safely push the payload and then notifies a
 * waiting worker thread (via writeQueueCV_) that new data is available.
 *
 * @param payload A std::unique_ptr<DataPointPayload> containing the data
 * point to be processed.
 */
void TSMap::pushToWriteQueue(std::unique_ptr<DataPointPayload> payload) {
  {
    std::lock_guard<std::mutex> lock(writeQueueMutex_);
    writeQueue_.push(std::move(payload));
  }
  writeQueueCV_.notify_one();
}

/**
 * Pops a DataPointPayload from the asynchronous write queue.
 *
 * This method is thread-safe and blocking. It waits (using writeQueueCV_)
 * until data is available in writeQueue_ or a stop signal (stopProcessing_)
 * is received. It's intended to be called exclusively by the dedicated worker
 * thread associated with this TSMap.
 *
 * @return A std::unique_ptr<DataPointPayload> to the data point retrieved
 * from the queue, or nullptr if the queue is empty and processing has been
 * signaled to stop.
 */
std::unique_ptr<DataPointPayload> TSMap::popFromWriteQueue() {
  std::unique_lock<std::mutex> lock(writeQueueMutex_);
  writeQueueCV_.wait(lock, [this] { return stopProcessing_ || !writeQueue_.empty(); });

  if (stopProcessing_ && writeQueue_.empty()) {
    return nullptr;
  }

  std::unique_ptr<DataPointPayload> payload = std::move(writeQueue_.front());
  writeQueue_.pop();
  return payload;
}

/**
 * Signals the asynchronous write worker thread to stop processing.
 *
 * Sets an internal flag (stopProcessing_) to true and notifies all waiting
 * threads (via writeQueueCV_) to wake up. This allows the processQueue
 * worker to check the stopProcessing_ flag and gracefully exit its loop.
 */
void TSMap::stopQueueProcessing() {
  {
    std::lock_guard<std::mutex> lock(writeQueueMutex_);
    stopProcessing_ = true;
  }
  writeQueueCV_.notify_all();
  CALOR_INFO("TSMap queue processing signaled to stop.");
}

/**
 * The main loop for the asynchronous write worker thread.
 *
 * This method continuously attempts to popFromWriteQueue() for data points.
 * For each payload, it first checks the ShardMap's replay status:
 * - If not in replay mode, it appends the raw data point to the
 * WriteAheadLog.
 * - It then processes the data point by calling TimeSeries::put().
 * The loop terminates when popFromWriteQueue() returns nullptr (signaling
 * shutdown).
 *
 * @param shardMap A std::shared_ptr to the parent ShardMap, used to check
 * its replay status.
 * @param wal A std::shared_ptr to the WriteAheadLog to append processed
 * data points.
 */
void TSMap::processQueue(std::shared_ptr<ShardMap> shardMap, std::shared_ptr<WriteAheadLog> wal) {
  CALOR_INFO("TSMap queue processor started.");
  while (true) {
    std::unique_ptr<DataPointPayload> payload = popFromWriteQueue();
    if (payload == nullptr) {
      CALOR_INFO("TSMap queue processor stopping.");
      break;
    }

    try {
      // Only append to WAL if the ShardMap is not currently in replay
      // mode. During replay, data is being read FROM the WAL, not written
      // TO it.
      if (!shardMap->isReplaying()) {
        wal->append(payload->metricName, payload->timestamp, payload->value, payload->encodingType);
      }

      std::shared_ptr<TimeSeries> timeSeries = getOrCreate(payload->metricName, payload->encodingType);
      if (timeSeries) {
        timeSeries->put(payload->timestamp, payload->value);
        CALOR_DEBUG(
            "Processed payload for metric '{}' (TS: {}, Val: {}). WAL: "
            "{}.",
            payload->metricName, payload->timestamp, payload->value, shardMap->isReplaying() ? "Skipped" : "Appended");
      } else {
        CALOR_ERROR(
            "Failed to getOrCreate TimeSeries for metric {} during "
            "async processing. This should not happen.",
            payload->metricName);
      }
    } catch (const std::exception& e) {
      CALOR_ERROR("Error processing payload for metric {}: {}", payload->metricName, e.what());
    }
  }
}

}  // namespace calor
