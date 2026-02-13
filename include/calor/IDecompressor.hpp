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

#ifndef CALOR_IDECOMPRESSOR_HPP
#define CALOR_IDECOMPRESSOR_HPP

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "calor/BitStream.hpp"  // For calor::BitStream (used internally by decompressors)

namespace calor {

/**
 * Represents a single decompressed time-series data point.
 *
 * This struct bundles the timestamp and the corresponding value of a data point
 * after it has been decompressed. It is used as the return type for
 * decompressor methods.
 */
struct DataPoint {
  uint64_t timestamp;
  double value;
};

/**
 * Strategy Interface for Time-Series Decompression.
 *
 * This abstract base class defines the contract for all time-series
 * decompression algorithms used within the Calor storage engine. It provides a
 * polymorphic interface, allowing the TimeSeries management layer to work
 * with different decompression strategies without being coupled to their
 * specific implementations.
 *
 * **Architectural Role:**
 * Decouples the storage management logic (TimeSeries, ShardMap) from the
 * specific mathematical decoding/decompression logic. This design allows Calor
 * to easily support and switch between multiple decompression formats (e.g.,
 * Classic Gorilla, Chimp) matching their ICompressor counterparts.
 *
 * **Usage Pattern:**
 * Implementations typically maintain internal state to reconstruct values
 * differentially (e.g., last timestamp, last value, encoding window
 * parameters). The init() method prepares the decompressor for a new stream,
 * and nextDataPoint() is called iteratively to retrieve data points until
 * std::nullopt is returned.
 */
class IDecompressor {
 public:
  /**
   * Virtual destructor to ensure proper cleanup of derived
   * decompressor implementations.
   */
  virtual ~IDecompressor() = default;

  /**
   * Initializes the decompressor with a compressed bitstream.
   *
   * This method prepares the decompressor to start reading from a new
   * compressed data buffer. It typically resets internal state variables and
   * initializes an internal BitStream with the provided compressedData.
   *
   * @param compressedData The raw compressed byte vector.
   * @param totalBits The exact number of meaningful bits in the
   * compressedData.
   */
  virtual void init(const std::vector<uint8_t>& compressedData, size_t totalBits) = 0;

  /**
   * Decompresses and returns the next data point from the stream.
   *
   * This method is designed to be called iteratively. Each call attempts to
   * reconstruct the next data point (timestamp and value) from the internal
   * bitstream, updating its own state for differential decoding.
   *
   * @return An std::optional<DataPoint> containing the decompressed
   * timestamp and value, or std::nullopt if the end of the data stream has
   * been reached.
   */
  virtual std::optional<DataPoint> nextDataPoint() = 0;

};  // namespace calor
}  // namespace calor
#endif
