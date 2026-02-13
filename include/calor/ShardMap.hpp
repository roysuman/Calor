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

#ifndef SHARDMAP_HPP
#define SHARDMAP_HPP

#include <filesystem>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "ICompressor.hpp"
#include "IDecompressor.hpp"
#include "TSMap.hpp"
#include "calor/DataPointPayload.hpp"
#include "calor/WriteAheadLog.hpp"

namespace calor {

class WriteAheadLog;

/**
 * The top-level partitioning engine for a Calor storage node.
 *
 * ShardMap implements a fixed-size sharding strategy to distribute
 * time-series data across multiple internal TSMaps within a single node. This
 * architecture helps eliminate global lock contention and enables "Mechanical
 * Sympathy" by allowing different CPU cores to process data for different
 * shards in parallel.
 *
 * It acts as the primary interface for writing, querying, and managing
 * persisted data blocks (through loading during startup). ShardMap also
 * manages the lifecycle of asynchronous worker threads responsible for
 * processing write queues on its internal TSMaps.
 */

class ShardMap {
 public:
  /**
   * Constructs a ShardMap with a specified number of internal
   * shards.
   *
   * This constructor is typically used for initial setup without immediate
   * persistence loading, e.g., in testing contexts or if
   * loadPersistedBlocks is called explicitly later. It initializes the
   * num_shards_ internal TSMaps.
   *
   * @param n The number of internal TSMap shards to create.
   * @param encodingType The default compression encoding type for new time
   * series.
   */

  explicit ShardMap(size_t n, EncodingType encodingType);

  /**
   * Constructs a ShardMap and loads persisted blocks from disk.
   *
   * This is the primary constructor used during node startup. It initializes
   * the internal TSMap shards (by delegating to the other constructor) and
   * then calls loadPersistedBlocks to restore the state from disk.
   *
   * @param n The number of internal TSMap shards to create.
   * @param encodingType The default compression encoding type for new time
   * series.
   * @param dataPath The root directory where persisted data blocks are
   * stored.
   */

  explicit ShardMap(size_t n, EncodingType encodingType,

                    const std::string& dataPath);

  /**
   * Destructor for ShardMap.
   *
   * Ensures that all associated worker threads for asynchronous processing
   * are gracefully stopped and joined before the ShardMap instance is
   * destroyed.
   */

  ~ShardMap();

  /**
   * Returns the total number of internal TSMap shards managed by
   * this ShardMap.
   * @return The number of shards.
   */

  size_t getShardCount() const { return num_shards_; }

  /**
   * Provides mutable access to a specific internal TSMap shard.
   * @param index The index of the shard (0 to num_shards_ - 1).
   * @return A reference to the TSMap at the specified index.
   */

  TSMap& getShard(size_t index) { return *shards_[index]; }

  /**
   * Provides read-only access to a specific internal TSMap shard.
   * @param index The index of the shard (0 to num_shards_ - 1).
   * @return A const reference to the TSMap at the specified index.
   */

  const TSMap& getShard(size_t index) const { return *shards_[index]; }

  /**
   * Synchronously writes a data point to the appropriate TimeSeries.
   *
   * This method calculates the owning shard for the given metric and then
   * appends the data point to the relevant TimeSeries within that shard.
   * This method is typically called by asynchronous worker threads processing
   * payloads from TSMap queues during normal operation, or directly during
   * WAL replay. It is not intended for direct use by external callers in the
   * asynchronous write path.
   *
   * @param name The name of the time-series metric.
   * @param ts The timestamp of the data point.
   * @param val The value of the data point.
   */

  void write(const std::string& name, uint64_t ts, double val);

  /**
   * Returns the total number of unique time series currently managed
   * across all shards. This is a "Cold Path" operation, typically used for
   * monitoring and node health reporting. It iterates through all shards and
   * sums their individual TSMap sizes.
   *
   * @return The total count of unique metrics.
   */

  size_t total_metrics() const;

  /**
   * Sets the preferred compression encoding type for all new time
   * series.
   *
   * This method also propagates the new encoding type to all *existing* time
   * series, causing them to rotate their active blocks and start using the
   * new encoding for subsequent data points.
   *
   * @param type The new EncodingType to set.
   */

  void setEncoding(EncodingType type);

  /**
   * Returns the currently preferred compression encoding type for this
   * ShardMap.
   * @return The EncodingType.
   */

  EncodingType getEncoding() const;

  /**
   * Queries data points for a specific metric within a time range.
   *
   * This method calculates the owning shard for the metric, retrieves the
   * corresponding TimeSeries, and extracts all data points within the
   * specified time range.
   *
   * @param metricName The name of the metric to query.
   * @param startTime The start timestamp (inclusive).
   * @param endTime The end timestamp (inclusive).
   * @param results A std::vector<DataPoint> to populate with the
   * decompressed results.
   * @return true if the metric was found and queried successfully, false
   * otherwise.
   */

  bool query(const std::string& metricName, uint64_t startTime,

             uint64_t endTime, std::vector<DataPoint>& results);

  /**
   * Scans the data directory and loads all persisted FrozenBlock's
   * into memory.
   *
   * This method is typically called once on startup to restore the state of
   * the warmArchive for each TimeSeries. It iterates through metric
   * directories, loads .block files (sorting them by timestamp to ensure
   * correct order), and adds them to the respective TimeSeries.
   *
   * @param dataPath The root directory where blocks are persisted on disk.
   */

  void loadPersistedBlocks(const std::string& dataPath);

  void setReplaying(bool value);

  bool isReplaying() const;

  void pushToShardQueue(const std::string& metricName,

                        std::unique_ptr<DataPointPayload> payload);

  void startWorkerThreads(std::shared_ptr<ShardMap> self,

                          std::shared_ptr<WriteAheadLog> wal);

  void stopWorkerThreads();

  size_t getWriteRequestsTotal() const { return writeRequestsTotal_; }

  size_t getQueryRequestsTotal() const { return queryRequestsTotal_; }

 private:
  /**
   * Calculates the deterministic shard ID for a given metric name.
   *
   * Uses std::hash to generate a hash for the key and then applies the
   * modulo operator with num_shards_ to map the metric to a specific
   * internal shard. This ensures that a given metric always maps to the same
   * shard on this node.
   *
   * @param key The metric name for which to calculate the shard ID.
   * @return The 0-indexed shard ID.
   */

  uint32_t calculateShard(const std::string& key) const { return std::hash<std::string>{}(key) % num_shards_; }

  size_t num_shards_;

  std::vector<std::unique_ptr<TSMap>> shards_;

  EncodingType preferredEncoding_;

  size_t writeRequestsTotal_ = 0;

  size_t queryRequestsTotal_ = 0;

  std::vector<std::thread> workerThreads_;

  bool isReplayingFlag_ = false;
};
}  // namespace calor

#endif
