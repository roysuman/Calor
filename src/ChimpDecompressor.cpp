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

#include "calor/ChimpDecompressor.hpp"

#include <chrono>
#include <memory>
#include <stdexcept>
#include <vector>

#include "calor/Logger.hpp"

namespace calor {

void ChimpDecompressor::decompressValue() {
  uint8_t hasXorSumBit = bitStream_.readBit();
  if (hasXorSumBit == 0) {
  } else {
    uint8_t isSameWindowBit = bitStream_.readBit();

    uint64_t xorSum;
    if (isSameWindowBit == 0) {
      xorSum = bitStream_.readBits(storedMeaningfulBits_);
      xorSum <<= (64 - storedLeadingZeros_ - storedMeaningfulBits_);
    } else {
      storedLeadingZeros_ = bitStream_.readBits(5);
      storedMeaningfulBits_ = bitStream_.readBits(6);
      xorSum = bitStream_.readBits(storedMeaningfulBits_);
      xorSum <<= (64 - storedLeadingZeros_ - storedMeaningfulBits_);
    }
    lastValueAsInt_ ^= xorSum;
  }
}

}  // namespace calor
