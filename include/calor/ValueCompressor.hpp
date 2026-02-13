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

#ifndef CALOR_VALUE_COMPRESSOR_HPP
#define CALOR_VALUE_COMPRESSOR_HPP

#include <cstring>

#include "calor/BaseCompressor.hpp"

namespace calor {

class ValueCompressor : public BaseCompressor {
 protected:
  void handleFirstPoint(uint64_t ts, double val) override {
    uint64_t valAsInt;
    std::memcpy(&valAsInt, &val, sizeof(double));
    stream_.writeBits(ts, 64);
    stream_.writeBits(valAsInt, 64);
    lastValueAsInt_ = valAsInt;
  }

  virtual void handleSubsequentPoint(uint64_t ts, double val) override {
    uint64_t valAsInt;
    std::memcpy(&valAsInt, &val, sizeof(double));
    uint64_t xorSum = lastValueAsInt_ ^ valAsInt;

    if (xorSum == 0) {
      stream_.writeBits(0, 1);
    } else {
      stream_.writeBits(1, 1);
      int leadingZeros = __builtin_clzll(xorSum);
      int meaningfulBits = 64 - leadingZeros;

      if (leadingZeros >= storedLeadingZeros_ && meaningfulBits <= storedMeaningfulBits_) {
        stream_.writeBits(0, 1);
        stream_.writeBits(xorSum, storedMeaningfulBits_);
      } else {
        stream_.writeBits(1, 1);
        stream_.writeBits(leadingZeros, 5);
        stream_.writeBits(meaningfulBits, 6);
        stream_.writeBits(xorSum, meaningfulBits);
        storedLeadingZeros_ = leadingZeros;
        storedMeaningfulBits_ = meaningfulBits;
      }
    }
    lastValueAsInt_ = valAsInt;
  }

 private:
  uint64_t lastValueAsInt_ = 0;
  int storedLeadingZeros_ = 0;
  int storedMeaningfulBits_ = 0;
};

}  // namespace calor

#endif  // CALOR_VALUE_COMPRESSOR_HPP
