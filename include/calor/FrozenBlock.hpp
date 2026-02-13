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

#ifndef CALOR_FROZEN_BLOCK_HPP
#define CALOR_FROZEN_BLOCK_HPP

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "calor/ICompressor.hpp"

namespace calor {

class ZstdWrapper;  // Forward declaration for ZstdWrapper

/**
 * Represents an immutable, highly-compressed data block.
 *
 * In the Calor storage architecture, when an active TimeSeries block
 * reaches its time or size limit, it is "Frozen". This process involves
 * discarding the heavyweight ICompressor object and retaining only
 * the Zstd-compressed raw bitstream and essential metadata.
 *
 * This class serves as the representation for data in the "Warm Tier",
 * optimized for memory density and long-term storage, both in-memory and on
 * disk.
 */
class FrozenBlock {
 public:
  /**
   * Constructs a FrozenBlock by performing Zstandard compression.
   *
   * This constructor takes the raw, bit-packed data (typically from a Gorilla
   * or Chimp compressor's getCompressedData() method) and compresses it
   * using Zstandard, storing the result internally. It also stores metadata
   * essential for later decompression and querying.
   *
   * @param rawBitStream The raw, bit-packed byte vector from a compression
   * algorithm.
   * @param startTs The timestamp of the first data point in this block.
   * @param endTs The timestamp of the last data point in this block.
   * @param totalCompressedBits The total number of meaningful bits in
   * rawBitStream, including any EOS marker, as reported by the compressor.
   * @param encodingType The encoding type used to create the rawBitStream.
   */
  FrozenBlock(const std::vector<uint8_t>& rawBitStream, uint64_t startTs, uint64_t endTs, size_t totalCompressedBits,
              EncodingType encodingType);

  /**
   * "Thaws" the block by decompressing its Zstandard-compressed data.
   *
   * This method uses ZstdWrapper to decompress the zstdData_ back into
   * its original raw, bit-packed format. This raw data can then be passed
   * to an IDecompressor for further bit-level decoding.
   *
   * @return A std::vector<uint8_t> containing the original raw bit-packed
   * data.
   */
  std::vector<uint8_t> unfreeze() const;

  /**
   * Saves the FrozenBlock to a binary file on disk.
   *
   * This method serializes all internal metadata (minTimestamp_,
   * maxTimestamp_, originalSize_, totalCompressedBits_, encodingType_
   * and zstdData_) to the specified file. This is used for persisting "Warm
   * Tier" data.
   *
   * @param filePath The complete path to the file where the block will be
   * saved.
   * @throws std::runtime_error if the file cannot be opened or written to.
   */
  void saveToFile(const std::string& filePath) const;

  /**
   * Loads a FrozenBlock from a binary file on disk.
   *
   * This static method deserializes the data and metadata from a specified
   * file, reconstructs the FrozenBlock object. It then uncompresses the
   * Zstd data, re-compresses it using the constructor (an optimization
   * opportunity), and returns the new instance.
   *
   * @param filePath The complete path to the file to load the block from.
   * @return A std::unique_ptr<FrozenBlock> to the newly loaded and
   * reconstructed FrozenBlock, or nullptr if the file cannot be opened.
   * @throws std::runtime_error if metadata cannot be read from the file.
   */
  static std::unique_ptr<FrozenBlock> loadFromFile(const std::string& filePath);

  /**
   * Returns the timestamp of the first data point contained in this
   * block.
   * @return The minimum timestamp (start time).
   */
  uint64_t getStartTime() const { return minTimestamp_; }
  /**
   * Returns the timestamp of the last data point contained in this
   * block.
   * @return The maximum timestamp (end time).
   */
  uint64_t getEndTime() const { return maxTimestamp_; }
  /**
   * Returns the size of the Zstandard-compressed data held by this
   * block.
   * @return The size in bytes of the zstdData_.
   */
  size_t compressedSize() const { return zstdData_.size(); }
  /**
   * Returns the total number of bits of the raw, bit-packed data
   * before Zstd compression. This includes any End-Of-Stream marker bits.
   * @return The total bit count of the original compressed stream.
   */
  size_t getTotalCompressedBits() const { return totalCompressedBits_; }
  /**
   * Returns the encoding type of the compressed data in this block.
   * @return The EncodingType.
   */
  EncodingType getEncodingType() const { return encodingType_; }

 private:
  std::vector<uint8_t> zstdData_;
  size_t originalSize_;
  uint64_t minTimestamp_;
  uint64_t maxTimestamp_;
  size_t totalCompressedBits_;
  EncodingType encodingType_;
};

}  // namespace calor

#endif
