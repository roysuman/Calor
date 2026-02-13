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

#include "calor/ValueDecompressor.hpp"

#include <cstring>
#include <stdexcept>

#include "calor/Logger.hpp"

namespace calor {

static constexpr int kDoDBits = 32;
static constexpr uint64_t kEndOfStreamMarker = 0xFFFFFFFFFFFFFFFFULL;
static constexpr int kEndOfStreamMarkerLen = 64;

static double dequantize(uint64_t bits) {
  double val;
  std::memcpy(&val, &bits, sizeof(double));
  return val;
}

void ValueDecompressor::init(const std::vector<uint8_t>& compressedData, size_t totalBits) {
  if (totalBits < kEndOfStreamMarkerLen) {
    CALOR_ERROR(
        "ValueDecompressor init: totalBits is too small for EOS marker ({} "
        "bits).",
        totalBits);
    hasMoreData_ = false;
    return;
  }

  bitStream_ = BitStream(compressedData);
  totalMeaningfulBits_ = totalBits - kEndOfStreamMarkerLen;

  lastTimestamp_ = 0;
  lastValueAsInt_ = 0;
  lastDelta_ = 0;
  storedLeadingZeros_ = 0;
  storedMeaningfulBits_ = 0;
  hasMoreData_ = false;

  if (bitStream_.hasNext() && (totalMeaningfulBits_ >= 128)) {
    try {
      lastTimestamp_ = bitStream_.readBits(64);
      lastValueAsInt_ = bitStream_.readBits(64);
      hasMoreData_ = true;
    } catch (const std::out_of_range& e) {
      CALOR_ERROR(
          "ValueDecompressor init: Stream too short for first data "
          "point: {}",
          e.what());
      hasMoreData_ = false;
    }
  } else {
    CALOR_WARN(
        "ValueDecompressor init: Empty or too short compressed data stream "
        "for first point (totalMeaningfulBits: {}).",
        totalMeaningfulBits_);
  }
}

std::optional<DataPoint> ValueDecompressor::nextDataPoint() {
  if (!hasMoreData_) {
    return std::nullopt;
  }

  DataPoint currentPoint;
  currentPoint.timestamp = lastTimestamp_;
  currentPoint.value = dequantize(lastValueAsInt_);

  if (bitStream_.getReadBitPosition() + 2 > totalMeaningfulBits_) {
    hasMoreData_ = false;
    return currentPoint;
  }

  try {
    uint8_t hasDodBit = bitStream_.readBit();
    if (hasDodBit == 0) {
    } else {
      int64_t dod = static_cast<int64_t>(bitStream_.readBits(kDoDBits));
      lastDelta_ = lastDelta_ + dod;
    }
    lastTimestamp_ = lastTimestamp_ + lastDelta_;

    decompressValue();

  } catch (const std::out_of_range& e) {
    CALOR_DEBUG("ValueDecompressor: Reached end of meaningful data or stream: {}", e.what());
    hasMoreData_ = false;
  }

  return currentPoint;
}

}  // namespace calor
