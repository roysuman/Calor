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

#include "calor/ShardMap.hpp"

#include <algorithm>   // For std::sort
#include <filesystem>  // For std::filesystem::directory_iterator, path (C++17)
#include <functional>  // For std::hash (used in calculateShard)
#include <iostream>    // For std::cout (debugging)
#include <stdexcept>   // For std::runtime_error

#include "calor/DataPointPayload.hpp"  // For DataPointPayload
#include "calor/FrozenBlock.hpp"       // For FrozenBlock::loadFromFile
#include "calor/Logger.hpp"            // For CALOR_INFO, CALOR_ERROR, CALOR_WARN
#include "calor/TimeSeries.hpp"        // For TimeSeries::addWarmBlock
#include "calor/WriteAheadLog.hpp"     // For WriteAheadLog (full definition)

namespace calor {

/**
 * Constructs a ShardMap with a specified number of internal shards.
 *
 * This constructor initializes the vector of TSMaps, each representing an
 * internal shard. It is typically used for initial setup or in contexts where
 * persistence loading is handled separately.
 *
 * @param n The number of internal TSMap shards to create.
 * @param encodingType The default compression encoding type for new time
 * series.
 */
ShardMap::ShardMap(size_t n, EncodingType encodingType) : num_shards_(n), preferredEncoding_(encodingType) {
  shards_.reserve(n);
  for (size_t i = 0; i < n; ++i) {
    shards_.push_back(std::make_unique<TSMap>());
  }
  CALOR_INFO("ShardMap initialized with {} shards and default encoding {}.", n, static_cast<int>(encodingType));
}

/**
 * Constructs a ShardMap and loads persisted blocks from disk.
 *
 * This constructor acts as the primary entry point for ShardMap
 * initialization during node startup. It delegates to the base constructor to
 * create the shards and then calls loadPersistedBlocks to restore the
 * in-memory state from disk.
 *
 * @param n The number of internal TSMap shards to create.
 * @param encodingType The default compression encoding type for new time
 * series.
 * @param dataPath The root directory where persisted data blocks are stored.
 */
ShardMap::ShardMap(size_t n, EncodingType encodingType, const std::string& dataPath) : ShardMap(n, encodingType) {
  CALOR_INFO("ShardMap initialized with dataPath: {}", dataPath);
  loadPersistedBlocks(dataPath);
}

/**
 * Destructor for ShardMap.
 *
 * Ensures that all background worker threads associated with the TSMap queues
 * are gracefully stopped and joined before the ShardMap instance is
 * destroyed.
 */
ShardMap::~ShardMap() {
  stopWorkerThreads();
  CALOR_INFO("ShardMap destroyed. All worker threads stopped.");
}

/**
 * Synchronously writes a data point to the appropriate TimeSeries.
 *
 * This method is designed to be called by the asynchronous worker threads
 * (TSMap::processQueue) after they have processed a DataPointPayload from
 * their queue. It determines the target TimeSeries (creating it if necessary)
 * and appends the data point. It also increments the writeRequestsTotal_
 * metric.
 *
 * @param name The name of the time-series metric.
 * @param ts The timestamp of the data point.
 * @param val The floating-point value of the data point.
 * @note The WAL append logic for non-replayed data is handled in
 * TSMap::processQueue.
 */
void ShardMap::write(const std::string& name, uint64_t ts, double val) {
  if (name.empty()) {
    CALOR_ERROR("Invalid input: Metric name cannot be empty for write operation.");
    return;
  }

  uint32_t sid = calculateShard(name);

  try {
    std::shared_ptr<TimeSeries> ts_ptr = shards_[sid]->getOrCreate(name, preferredEncoding_);
    ts_ptr->put(ts, val);
    writeRequestsTotal_++;
  } catch (const std::exception& e) {
    CALOR_ERROR(
        "Error writing data point to shard {}: Metric '{}', TS={}, Val={}. "
        "Error: {}",
        sid, name, ts, val, e.what());
  }
}

/**
 * Returns the total number of unique time series currently managed
 * across all shards.
 *
 * This is a "Cold Path" operation, typically used for monitoring and node
 * health reporting. It iterates through each internal TSMap shard and sums
 * their individual metric counts.
 *
 * @return The total count of unique metrics across all shards.
 */
size_t ShardMap::total_metrics() const {
  size_t count = 0;
  for (const auto& s : shards_) {
    count += s->size();
  }
  return count;
}

/**
 * Sets the preferred compression encoding type for all new time series.
 *
 * This method also propagates the new encoding type to all *existing* time
 * series, causing them to rotate their active blocks (if they contain data) and
 * start using the new encoding for subsequent data points.
 *
 * @param type The new EncodingType to set.
 */
void ShardMap::setEncoding(EncodingType type) {
  preferredEncoding_ = type;
  CALOR_INFO(
      "ShardMap preferred encoding set to {}. Propagating to existing "
      "series.",
      static_cast<int>(type));
  for (const auto& shard : shards_) {
    std::shared_lock lock(shard->rw_lock_);
    const auto& series_vec = shard->getAllSeries();
    for (const auto& series : series_vec) {
      series->setEncoding(type);
    }
  }
}

/**
 * Returns the currently preferred compression encoding type for this
 * ShardMap.
 * @return The EncodingType.
 */
EncodingType ShardMap::getEncoding() const { return preferredEncoding_; }

/**
 * Queries data points for a specific metric within a time range.
 *
 * This method calculates the owning shard for the metric, retrieves the
 * corresponding TimeSeries, and extracts all data points within the
 * specified time range. It also increments the queryRequestsTotal_ metric.
 *
 * @param metricName The name of the metric to query.
 * @param startTime The start timestamp (inclusive).
 * @param endTime The end timestamp (inclusive).
 * @param results A std::vector<DataPoint> to populate with the decompressed
 * results.
 * @return true if the metric was found and queried successfully, false
 * otherwise.
 */
bool ShardMap::query(const std::string& metricName, uint64_t startTime, uint64_t endTime,
                     std::vector<DataPoint>& results) {
  if (metricName.empty()) {
    CALOR_ERROR("Invalid input: Metric name cannot be empty for query.");
    return false;
  }

  uint32_t sid = calculateShard(metricName);
  TSMap& targetShard = *shards_[sid];

  std::shared_ptr<TimeSeries> timeSeries = targetShard.get(metricName);

  if (!timeSeries) {
    CALOR_INFO("Metric '{}' not found in shard {}.", metricName, sid);
    return false;
  }

  std::vector<DataPoint> allPoints;
  timeSeries->getDataPoints(allPoints);

  for (const auto& point : allPoints) {
    if (point.timestamp >= startTime && point.timestamp <= endTime) {
      results.push_back(point);
    }
  }
  queryRequestsTotal_++;
  CALOR_DEBUG(
      "Queried {} points for metric '{}' in range {}-{}. Total raw points: "
      "{}.",
      results.size(), metricName, startTime, endTime, allPoints.size());
  return true;
}

/**
 * Pushes a DataPointPayload to the appropriate shard's queue for
 * asynchronous processing.
 *
 * This method serves as the entry point for incoming write requests from the
 * HTTP handler. It calculates the target shard based on metricName and then
 * moves the payload (wrapped in std::unique_ptr) into that shard's TSMap
 * write queue.
 *
 * @param metricName The name of the metric to shard by.
 * @param payload A std::unique_ptr<DataPointPayload> containing the data
 * point and its metadata.
 */
void ShardMap::pushToShardQueue(const std::string& metricName, std::unique_ptr<DataPointPayload> payload) {
  uint32_t sid = calculateShard(metricName);
  shards_[sid]->pushToWriteQueue(std::move(payload));
  CALOR_DEBUG("Payload for metric '{}' pushed to queue of shard {}.", metricName, sid);
}

/**
 * Scans the data directory and loads all persisted FrozenBlock's into
 * memory.
 *
 * This method is typically called once during node startup to restore the state
 * of the warmArchive for each TimeSeries. It iterates through
 * metric-specific directories within dataPath, loads .block files (sorting
 * them by timestamp to ensure correct order), and adds them to the respective
 * TimeSeries instances.
 *
 * @param dataPath The root directory where FrozenBlock's are persisted on
 * disk.
 */
void ShardMap::loadPersistedBlocks(const std::string& dataPath) {
  CALOR_INFO("Loading persisted blocks from: {}", dataPath);
  if (!std::filesystem::exists(dataPath)) {
    CALOR_WARN("Data path {} does not exist. Starting with no persisted blocks.", dataPath);
    return;
  }

  for (const auto& entry : std::filesystem::directory_iterator(dataPath)) {
    if (entry.is_directory()) {
      std::string metricName = entry.path().filename().string();
      uint32_t sid = calculateShard(metricName);

      CALOR_DEBUG("Loading blocks for metric: '{}' in shard {}.", metricName, sid);

      std::shared_ptr<TimeSeries> timeSeries = shards_[sid]->getOrCreate(metricName, preferredEncoding_);

      std::vector<std::string> blockFiles;
      for (const auto& blockEntry : std::filesystem::directory_iterator(entry.path())) {
        if (blockEntry.is_regular_file() && blockEntry.path().extension() == ".block") {
          blockFiles.push_back(blockEntry.path().string());
        }
      }
      std::sort(blockFiles.begin(), blockFiles.end(), [](const std::string& a, const std::string& b) {
        size_t pos_a = a.find_last_of('/');
        std::string ts_str_a = a.substr(pos_a + 1, a.find_last_of('.') - (pos_a + 1));
        uint64_t ts_a = std::stoull(ts_str_a);

        size_t pos_b = b.find_last_of('/');
        std::string ts_str_b = b.substr(pos_b + 1, b.find_last_of('.') - (pos_b + 1));
        uint64_t ts_b = std::stoull(ts_str_b);
        return ts_a < ts_b;
      });

      for (const auto& blockFile : blockFiles) {
        try {
          auto frozenBlock = FrozenBlock::loadFromFile(blockFile);
          if (frozenBlock) {
            timeSeries->addWarmBlock(std::move(frozenBlock));
            CALOR_DEBUG("Loaded block '{}' ({} - {}) for metric '{}'.", blockFile, frozenBlock->getStartTime(),
                        frozenBlock->getEndTime(), metricName);
          }
        } catch (const std::exception& e) {
          CALOR_ERROR("Error loading block file {}: {}", blockFile, e.what());
        }
      }
    }
  }
  CALOR_INFO("Finished loading persisted blocks.");
}

/**
 * Sets the isReplayingFlag_, indicating whether the ShardMap is
 * currently in a Write-Ahead Log (WAL) replay state.
 *
 * This flag is crucial for controlling worker threads: during replay, they
 * should not redundantly append operations to the WAL.
 *
 * @param value true if currently replaying (WAL replay active), false
 * otherwise.
 */
void ShardMap::setReplaying(bool value) {
  isReplayingFlag_ = value;
  CALOR_INFO("ShardMap replay state set to {}.", value ? "true" : "false");
}

/**
 * Checks if the ShardMap is currently in a WAL replay state.
 * @return true if replaying, false otherwise.
 */
bool ShardMap::isReplaying() const { return isReplayingFlag_; }

/**
 * Starts the background worker threads for asynchronous write
 * processing.
 *
 * A dedicated worker thread is launched for each internal TSMap shard. These
 * threads continuously monitor their respective queues, process
 * DataPointPayload's, and interact with the WriteAheadLog and TimeSeries
 * for persistence and storage.
 *
 * @param self A std::shared_ptr to the ShardMap itself, to be passed to
 * worker threads to allow them to call isReplaying() and for safe
 * shared_ptr management.
 * @param wal A std::shared_ptr to the WriteAheadLog for worker threads to
 * append to.
 */
void ShardMap::startWorkerThreads(std::shared_ptr<ShardMap> self, std::shared_ptr<WriteAheadLog> wal) {
  CALOR_INFO("Starting {} worker threads for ShardMap.", num_shards_);
  workerThreads_.reserve(num_shards_);
  for (size_t i = 0; i < num_shards_; ++i) {
    workerThreads_.emplace_back([this, i, self, wal]() { shards_[i]->processQueue(self, wal); });
  }
  CALOR_INFO("ShardMap worker threads started.");
}

/**
 * Signals and waits for all worker threads to stop gracefully.
 *
 * This method iterates through all internal TSMaps, signals them to stop
 * processing their queues (using stopQueueProcessing()), and then join()s
 * each worker thread, ensuring proper cleanup during application shutdown.
 */
void ShardMap::stopWorkerThreads() {
  CALOR_INFO("Stopping {} worker threads for ShardMap.", num_shards_);
  for (size_t i = 0; i < num_shards_; ++i) {
    shards_[i]->stopQueueProcessing();
  }
  for (auto& thread : workerThreads_) {
    if (thread.joinable()) {
      thread.join();
    }
  }
  CALOR_INFO("All ShardMap worker threads stopped.");
}
}  // namespace calor
