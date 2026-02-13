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

#include "calor/TimeSeries.hpp"

#include <filesystem>  // For std::filesystem::create_directories, remove (C++17)
#include <iostream>    // For std::cout (debugging)
#include <stdexcept>   // For std::runtime_error

#include "calor/Logger.hpp"       // For CALOR_INFO, CALOR_DEBUG, CALOR_ERROR
#include "calor/ZstdWrapper.hpp"  // Indirectly used via FrozenBlock

namespace calor {

/**
 * Constructs a TimeSeries instance.
 *
 * Initializes the TimeSeries with its unique name and the preferred encoding
 * type. It then creates the initial activeBlock_ using the
 * CompressorFactory.
 *
 * @param ts_name The unique name of this time series.
 * @param encodingType The EncodingType to use for the active compression
 * block.
 */
TimeSeries::TimeSeries(const std::string& ts_name, EncodingType encodingType)
    : name_(ts_name), preferredEncoding_(encodingType) {
  activeBlock_ = CompressorFactory::create(preferredEncoding_);
  CALOR_INFO("TimeSeries '{}' created with encoding {}.", name_, static_cast<int>(preferredEncoding_));
}

/**
 * Internal helper to rotate the active compression block.
 *
 * This method is called when activeBlock_ needs to be transitioned to the
 * warmArchive_. It finalizes the current activeBlock_, creates a
 * FrozenBlock from its data, saves the FrozenBlock to disk, adds it to the
 * warmArchive_, and then instantiates a new empty activeBlock_.
 *
 * This method assumes ts_lock_ is already held by the caller.
 */
void TimeSeries::rotateBlockInternal() {
  if (activeBlock_ && activeBlock_->count() > 0) {
    std::vector<uint8_t> rawData = activeBlock_->getCompressedData();
    size_t totalBitSize = activeBlock_->getBitSize();

    auto frozen =
        std::make_unique<FrozenBlock>(rawData, currentBlockStart_, lastAddedTs_, totalBitSize, preferredEncoding_);

    std::string dataPath = "data/" + name_;
    std::filesystem::create_directories(dataPath);
    std::string blockFileName = dataPath + "/" + std::to_string(frozen->getStartTime()) + ".block";

    frozen->saveToFile(blockFileName);
    CALOR_DEBUG(
        "TimeSeries '{}': Saved FrozenBlock to {}. Size: {} bytes ({} bits "
        "original).",
        name_, blockFileName, frozen->compressedSize(), frozen->getTotalCompressedBits());

    warmArchive_.push_back(std::move(frozen));
  }
  activeBlock_ = CompressorFactory::create(preferredEncoding_);
  CALOR_DEBUG("TimeSeries '{}': Rotated to new active block using encoding {}.", name_,
              static_cast<int>(preferredEncoding_));
  currentBlockStart_ = 0;
}

/**
 * Rotates the active compression block to the warm archive.
 *
 * This public method acquires the ts_lock_ and then calls
 * rotateBlockInternal(). It is used for external triggers (e.g.,
 * ReaperService for proactive cooling).
 */
void TimeSeries::rotateBlock() {
  std::lock_guard<std::mutex> lock(ts_lock_);
  rotateBlockInternal();
}

/**
 * Ingests a new data point into the active compression block.
 *
 * This method is thread-safe. It acquires ts_lock_ to protect internal state.
 * It tracks the first timestamp for the current block and appends the data
 * point. If the active block reaches kBlockSizeThreshold samples, it
 * automatically triggers a rotateBlockInternal() operation.
 *
 * @param timestamp The Unix timestamp of the data point.
 * @param value The floating-point value of the data point.
 */
void TimeSeries::put(uint64_t timestamp, double value) {
  std::lock_guard<std::mutex> lock(ts_lock_);
  if (currentBlockStart_ == 0) {
    currentBlockStart_ = timestamp;
  }
  activeBlock_->append(timestamp, value);
  lastAddedTs_ = timestamp;
  if (activeBlock_->count() >= kBlockSizeThreshold) {
    rotateBlockInternal();
  }
}

/**
 * Reaps (purges) old data blocks from the warm archive.
 *
 * This method iterates through the warmArchive_ and removes FrozenBlock's
 * whose maxTimestamp_ is older than the provided ttl_threshold.
 * Blocks removed from memory are also deleted from their corresponding files on
 * disk. This method is thread-safe, acquiring ts_lock_.
 *
 * @param ttl_threshold All blocks with maxTimestamp_ less than
 * ttl_threshold will be removed.
 * @return The total memory (estimated) reclaimed in bytes.
 */
size_t TimeSeries::reap(uint64_t ttl_threshold) {
  std::lock_guard<std::mutex> lock(ts_lock_);
  size_t reclaimed_bytes = 0;
  auto it = warmArchive_.begin();
  while (it != warmArchive_.end()) {
    if ((*it)->getEndTime() < ttl_threshold) {
      std::string dataPath = "data/" + name_;
      std::string blockFileName = dataPath + "/" + std::to_string((*it)->getStartTime()) + ".block";
      try {
        std::filesystem::remove(blockFileName);
        CALOR_DEBUG("TimeSeries '{}': Reaped and deleted block file: {}.", name_, blockFileName);
      } catch (const std::filesystem::filesystem_error& e) {
        CALOR_ERROR(
            "TimeSeries '{}': Failed to delete reaped block file {}: "
            "{}.",
            name_, blockFileName, e.what());
      }
      reclaimed_bytes += (*it)->compressedSize();
      it = warmArchive_.erase(it);
    } else {
      ++it;
    }
  }
  return reclaimed_bytes;
}

/**
 * Sets a new encoding type for this time series.
 *
 * This method is thread-safe. If the newEncoding is different from the
 * current preferredEncoding_, the preferredEncoding_ is updated. If the
 * active block contains data, it is rotated immediately so that subsequent data
 * points use a new compressor instance created with the updated
 * preferredEncoding_. If the active block is empty, a new compressor with the
 * new encoding is simply created.
 *
 * @param newEncoding The EncodingType to switch to.
 */
void TimeSeries::setEncoding(EncodingType newEncoding) {
  std::lock_guard<std::mutex> lock(ts_lock_);
  if (newEncoding == preferredEncoding_) {
    return;
  }

  preferredEncoding_ = newEncoding;
  CALOR_INFO("TimeSeries '{}': Changed preferred encoding to {}.", name_, static_cast<int>(newEncoding));

  if (activeBlock_ && activeBlock_->count() > 0) {
    rotateBlockInternal();
  } else {
    activeBlock_ = CompressorFactory::create(newEncoding);
    currentBlockStart_ = 0;
    CALOR_DEBUG(
        "TimeSeries '{}': New empty active block created with new encoding "
        "{}.",
        name_, static_cast<int>(newEncoding));
  }
}

/**
 * Returns the start timestamp of the currently active compression block.
 * @return The start timestamp of activeBlock_, or 0 if no data has been added
 * yet.
 */
uint64_t TimeSeries::getCurrentBlockStartTime() const {
  std::lock_guard<std::mutex> lock(ts_lock_);
  return currentBlockStart_;
}

/**
 * Estimates the total memory usage of this time series.
 *
 * Calculates the combined memory footprint of the active block (approximated by
 * bit size converted to bytes) and all frozen blocks in the warm archive.
 *
 * @return The estimated memory usage in bytes.
 */
double TimeSeries::getTotalMemoryUsage() const {
  std::lock_guard<std::mutex> lock(ts_lock_);
  double total_bytes = 0;
  if (activeBlock_) total_bytes += (activeBlock_->getBitSize() / 8.0);
  for (const auto& block : warmArchive_) {
    total_bytes += block->compressedSize();
  }
  return total_bytes;
}

/**
 * Returns the total number of bits currently stored across all blocks.
 *
 * This includes the bits in the active block and the original bit count of
 * all frozen blocks (before Zstd compression). Used for internal metrics and
 * analysis.
 *
 * @return The total number of bits.
 */
size_t TimeSeries::getTotalBits() const {
  std::lock_guard<std::mutex> lock(ts_lock_);
  size_t total_bits = 0;
  if (activeBlock_) {
    total_bits += activeBlock_->getBitSize();
  }
  for (const auto& block : warmArchive_) {
    total_bits += block->getTotalCompressedBits();
  }
  return total_bits;
}

/**
 * Retrieves all data points within this TimeSeries.
 *
 * This method iterates through all FrozenBlock's in warmArchive_ and the
 * activeBlock_. It decompresses each block using the appropriate decompressor
 * factory and appends the resulting DataPoint's to the results vector.
 *
 * @param results A std::vector<DataPoint> to populate with decompressed data
 * points.
 */
void TimeSeries::getDataPoints(std::vector<DataPoint>& results) {
  std::lock_guard<std::mutex> lock(ts_lock_);
  results.clear();

  // Decompress warm (frozen) blocks first to maintain chronological order.
  for (const auto& frozenBlock : warmArchive_) {
    std::vector<uint8_t> rawData = frozenBlock->unfreeze();
    size_t totalBitSize = frozenBlock->getTotalCompressedBits();

    auto decompressor = DecompressorFactory::create(frozenBlock->getEncodingType());
    decompressor->init(rawData, totalBitSize);

    while (auto dataPoint = decompressor->nextDataPoint()) {
      results.push_back(dataPoint.value());
    }
  }

  // Decompress active (hot) block.
  if (activeBlock_ && activeBlock_->count() > 0) {
    std::vector<uint8_t> rawData = activeBlock_->getCompressedData();
    size_t totalBitSize = activeBlock_->getBitSize();

    auto decompressor = DecompressorFactory::create(preferredEncoding_);
    decompressor->init(rawData, totalBitSize);

    while (auto dataPoint = decompressor->nextDataPoint()) {
      results.push_back(dataPoint.value());
    }
  }
  CALOR_DEBUG("TimeSeries '{}': Retrieved {} data points.", name_, results.size());
}

/**
 * Adds a pre-loaded FrozenBlock to the warm archive.
 *
 * This method is used primarily during node startup
 * (ShardMap::loadPersistedBlocks) to restore FrozenBlock's that were
 * previously persisted to disk. The block is added to the warmArchive_ and
 * ensures that blocks are in chronological order.
 *
 * @param block A std::unique_ptr<FrozenBlock> to the block to add. The
 * ownership is transferred to the warmArchive_.
 */
void TimeSeries::addWarmBlock(std::unique_ptr<FrozenBlock> block) {
  std::lock_guard<std::mutex> lock(ts_lock_);
  warmArchive_.push_back(std::move(block));
  CALOR_DEBUG("TimeSeries '{}': Added warm block ({} - {}) from persistence.", name_,
              warmArchive_.back()->getStartTime(), warmArchive_.back()->getEndTime());
}
}  // namespace calor
