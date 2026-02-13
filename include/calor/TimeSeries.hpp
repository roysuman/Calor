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

#ifndef CALOR_TIME_SERIES_HPP
#define CALOR_TIME_SERIES_HPP

#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "calor/CompressorFactory.hpp"
#include "calor/DecompressorFactory.hpp"
#include "calor/FrozenBlock.hpp"
#include "calor/ICompressor.hpp"
#include "calor/IDecompressor.hpp"

namespace calor {

/**
 * Manages data points for a single time series, spanning hot and warm
 * storage tiers.
 *
 * A TimeSeries represents all data points for a specific metric (e.g.,
 * "cpu.usage"). It manages two tiers of storage:
 * 1.  **Hot Tier:** An activeBlock_ (an ICompressor instance) for ingesting
 * new, incoming data points. This block is actively being compressed in memory.
 * 2.  **Warm Tier:** A warmArchive_ (a deque of FrozenBlock's) containing
 * older data that has been compressed, Zstd-compressed, and potentially
 * persisted to disk.
 *
 * This class handles the transition of data from the hot tier to the warm tier
 * ("block rotation"), the purging of old data ("reaping"), and the retrieval
 * of data for queries. It is designed to be thread-safe for concurrent writes
 * and reads.
 */
class TimeSeries {
 public:
  /**
   * Constructs a TimeSeries instance for a given metric.
   *
   * Initializes the active compression block using CompressorFactory with
   * the specified encoding type and sets up the internal state.
   *
   * @param ts_name The unique name of this time series (e.g., "cpu.usage").
   * @param encodingType The EncodingType to use for the active compression
   * block.
   */
  explicit TimeSeries(const std::string& ts_name, EncodingType encodingType);

  /**
   * Returns the unique name of this time series.
   * @return The metric name.
   */
  const std::string& getName() const { return name_; }

  /**
   * Ingests a new data point into the active compression block.
   *
   * This method is thread-safe, using ts_lock_ to protect internal state.
   * If the active block reaches kBlockSizeThreshold samples, it
   * automatically triggers a rotateBlockInternal() operation to move data
   * to the warm tier.
   *
   * @param timestamp The Unix timestamp of the data point.
   * @param value The floating-point value of the data point.
   */
  void put(uint64_t timestamp, double value);

  /**
   * Rotates the active compression block to the warm archive.
   *
   * The current activeBlock_ is finalized, Zstd-compressed into a
   * FrozenBlock, added to warmArchive_, and then a new empty
   * activeBlock_ is created. This method is thread-safe and can be called
   * externally (e.g., by ReaperService for proactive cooling). It also
   * triggers saving the FrozenBlock to disk.
   */
  void rotateBlock();

  /**
   * Reaps (purges) old data blocks from the warm archive.
   *
   * Removes FrozenBlock's from the warmArchive_ whose maxTimestamp_ is
   * older than the provided ttl_threshold. Blocks reaped from memory are
   * also deleted from disk. This method is thread-safe, using ts_lock_.
   *
   * @param ttl_threshold All blocks with maxTimestamp_ less than
   * ttl_threshold will be removed.
   * @return The total memory (estimated) reclaimed in bytes.
   */
  size_t reap(uint64_t ttl_threshold);

  /**
   * Returns the start timestamp of the currently active compression
   * block.
   * @return The start timestamp of activeBlock_, or 0 if no data has been
   * added yet.
   */
  uint64_t getCurrentBlockStartTime() const;

  /**
   * Estimates the total memory usage of this time series.
   *
   * Calculates the combined memory footprint of the active block and all
   * frozen blocks in the warm archive. This is an approximate value.
   *
   * @return The estimated memory usage in bytes.
   */
  double getTotalMemoryUsage() const;

  /**
   * Returns the total number of bits currently stored across all
   * blocks.
   *
   * This includes the active block and all frozen blocks. Used for internal
   * metrics.
   *
   * @return The total number of bits.
   */
  size_t getTotalBits() const;

  /**
   * Sets a new encoding type for this time series.
   *
   * If the newEncoding is different from the current preferredEncoding_,
   * the active block will be rotated immediately (if it contains data),
   * and subsequent data points will use a new compressor instance created
   * with newEncoding. This ensures that a single TimeSeries block always
   * contains data compressed with a single algorithm.
   *
   * @param newEncoding The EncodingType to switch to.
   */
  void setEncoding(EncodingType newEncoding);

  /**
   * Retrieves all data points within this TimeSeries that fall
   * within a given time range.
   *
   * Iterates through both the activeBlock_ and warmArchive_, decompresses
   * relevant FrozenBlock's, and appends the DataPoint's to the results
   * vector. This method is thread-safe for reads, but will block writes
   * during its execution.
   *
   * @param results A std::vector<DataPoint> to populate with decompressed
   * data points.
   */
  void getDataPoints(std::vector<DataPoint>& results);

  /**
   * Adds a pre-loaded FrozenBlock to the warm archive.
   *
   * This method is used primarily during node startup to restore persisted
   * FrozenBlock's from disk. The block is added to the warmArchive_ in
   * chronological order, maintaining the time-ordered sequence of blocks.
   *
   * @param block A std::unique_ptr<FrozenBlock> to the block to add.
   */
  void addWarmBlock(std::unique_ptr<FrozenBlock> block);

  // Prevent copying and assignment to ensure unique ownership of resources
  // and thread-safety.
  TimeSeries(const TimeSeries&) = delete;
  TimeSeries& operator=(const TimeSeries&) = delete;

 private:
  /**
   * Internal helper to rotate the active compression block.
   *
   * Finalizes the current activeBlock_, creates a FrozenBlock, adds it
   * to the warmArchive_, and then creates a new empty activeBlock_.
   * This is the core logic for managing the hot-to-warm data transition.
   * This method assumes the caller has already acquired ts_lock_.
   */
  void rotateBlockInternal();

  std::unique_ptr<ICompressor> activeBlock_;
  std::deque<std::unique_ptr<FrozenBlock>> warmArchive_;

  uint64_t currentBlockStart_ = 0;
  uint64_t lastAddedTs_ = 0;
  mutable std::mutex ts_lock_;
  std::string name_;

  EncodingType preferredEncoding_;

  static constexpr size_t kBlockSizeThreshold = 1000;
};

}  // namespace calor

#endif
