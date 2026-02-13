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

#ifndef CALOR_VALUE_DECOMPRESSOR_HPP
#define CALOR_VALUE_DECOMPRESSOR_HPP

#include "calor/BitStream.hpp"
#include "calor/IDecompressor.hpp"

namespace calor {

class ValueDecompressor : public IDecompressor {
 public:
  void init(const std::vector<uint8_t>& compressedData, size_t totalBits) override;
  std::optional<DataPoint> nextDataPoint() override;

 protected:
  virtual void decompressValue() = 0;

  BitStream bitStream_;
  size_t totalMeaningfulBits_ = 0;
  uint64_t lastTimestamp_ = 0;
  uint64_t lastValueAsInt_ = 0;
  int64_t lastDelta_ = 0;
  uint64_t storedLeadingZeros_ = 0;
  uint64_t storedMeaningfulBits_ = 0;
  bool hasMoreData_ = false;
};

}  // namespace calor

#endif  // CALOR_VALUE_DECOMPRESSOR_HPP
