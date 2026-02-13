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

#ifndef CALOR_BASE_COMPRESSOR_HPP
#define CALOR_BASE_COMPRESSOR_HPP

#include <vector>

#include "calor/BitStream.hpp"
#include "calor/ICompressor.hpp"

namespace calor {

/**
 * Abstract base class for time-series compression algorithms.
 *
 * This class provides a common framework for compressing time-series data,
 * handling shared logic such as timestamp compression (delta-of-delta encoding)
 * and managing the underlying bitstream. Concrete compression algorithms (e.g.,
 * Gorilla, Chimp) derive from this class and implement the specific value
 * compression logic.
 *
 * It ensures that data points are processed sequentially, maintaining state
 * required for delta encoding.
 */
class BaseCompressor : public ICompressor {
 public:
  virtual ~BaseCompressor() override = default;

  /**
   * Appends a new data point (timestamp and value) to the compressed
   * stream.
   *
   * This method handles the initial data point differently to establish a
   * baseline and then proceeds with delta-of-delta compression for subsequent
   * timestamps. The specific value compression is delegated to derived
   * classes.
   *
   * @param ts The 64-bit Unix timestamp of the data point.
   * @param val The double-precision floating point value of the data point.
   */
  void append(uint64_t ts, double val) final {
    if (isFirst_) {
      headerTimestamp_ = ts;
      lastTimestamp_ = ts;
      handleFirstPoint(ts, val);
      isFirst_ = false;
    } else {
      compressTimestamp(ts);
      handleSubsequentPoint(ts, val);
    }
    sampleCount_++;
  }

  /**
   * Returns the total number of samples compressed in this block.
   * @return The count of samples.
   */
  size_t count() const final { return sampleCount_; }

  /**
   * Returns the total bit size of the compressed data, including the
   * End-Of-Stream marker.
   * @return The size in bits.
   */
  size_t getBitSize() const final { return stream_.getTotalBits(); }

  /**
   * Returns the timestamp of the first data point in this compressed
   * block.
   * @return The initial timestamp.
   */
  uint64_t startTime() const final { return headerTimestamp_; }

  /**
   * Finalizes the bitstream and returns the raw compressed bytes.
   *
   * An End-Of-Stream (EOS) marker is appended to signify the end of the data
   * block, which is crucial for the decompressor to know when to stop reading
   * data points.
   *
   * @return A vector of uint8_t containing the compressed data.
   */
  std::vector<uint8_t> getCompressedData() final {
    stream_.writeBits(kEndOfStreamMarker, kEndOfStreamMarkerLen);
    stream_.flush();
    return stream_.getData();
  }

 protected:
  /**
   * Number of bits used to encode the Delta-of-Delta (DOD) for
   * timestamps. This constant determines the precision and range of timestamp
   * differences that can be stored.
   */
  static constexpr int kDoDBits = 32;

  /**
   * Special marker (64 bits of all 1s) indicating the End-Of-Stream.
   * Used by decompressors to know when to stop reading data points, ensuring
   * proper stream termination.
   */
  static constexpr uint64_t kEndOfStreamMarker = 0xFFFFFFFFFFFFFFFF;

  /**
   * Length of the End-Of-Stream marker in bits.
   */
  static constexpr int kEndOfStreamMarkerLen = 64;

  /**
   * Pure virtual method to handle the compression of the very first
   * data point's value. Derived classes must implement this to establish
   * their specific initial state for value compression.
   *
   * @param ts The timestamp of the first data point.
   * @param val The value of the first data point.
   */
  virtual void handleFirstPoint(uint64_t ts, double val) = 0;

  /**
   * Pure virtual method to handle the compression of subsequent data
   * points' values. Derived classes must implement this for their specific
   * differential value compression logic.
   *
   * @param ts The timestamp of the current data point.
   * @param val The value of the current data point.
   */
  virtual void handleSubsequentPoint(uint64_t ts, double val) = 0;

  /**
   * Compresses a timestamp using delta-of-delta encoding.
   *
   * This method calculates the delta between the current and last timestamp,
   * then calculates the delta-of-delta (DOD) from the previous delta.
   * It writes a 1-bit control code (0 if DOD is zero, 1 if non-zero)
   * followed by the DOD value (kDoDBits) if the control code is 1.
   * The last timestamp and last delta state are updated.
   *
   * @param ts The timestamp to compress.
   */
  void compressTimestamp(uint64_t ts) {
    int64_t delta = static_cast<int64_t>(ts - lastTimestamp_);
    int64_t dod = delta - lastDelta_;

    if (dod == 0) {
      stream_.writeBits(0, 1);
    } else {
      stream_.writeBits(1, 1);
      stream_.writeBits(static_cast<uint64_t>(dod), kDoDBits);
    }
    lastDelta_ = delta;
    lastTimestamp_ = ts;
  }

  calor::BitStream stream_;
  uint64_t headerTimestamp_ = 0;  ///< Timestamp of the very first data point
                                  ///< in the block. Used as an anchor.
  uint64_t lastTimestamp_ = 0;    ///< The last timestamp processed, used as
                                  ///< reference for delta calculation.
  int64_t lastDelta_ = 0;         ///< The last delta between timestamps, used as
                                  ///< reference for delta-of-delta.
  bool isFirst_ = true;           ///< Flag indicating if the current data point is the
                                  ///< first in the block, requiring special handling.
  size_t sampleCount_ = 0;        ///< Count of samples appended to this compressor instance.
};

}  // namespace calor

#endif
