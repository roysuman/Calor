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

#ifndef CALOR_DATA_POINT_PAYLOAD_HPP
#define CALOR_DATA_POINT_PAYLOAD_HPP

#include <cstdint>
#include <string>

#include "calor/ICompressor.hpp"

namespace calor {

/**
 * Represents a single data point along with its associated metadata for
 * asynchronous processing.
 *
 * This struct is used to encapsulate all necessary information for a single
 * time-series data point (metric name, timestamp, value, and the encoding
 * type to be used for its TimeSeries) as it moves through the asynchronous
 * write pipeline (e.g., from the HTTP handler to a TSMap's processing queue).
 *
 * It is typically managed using std::unique_ptr to facilitate move semantics,
 * minimizing data copies as it's passed between threads.
 */
struct DataPointPayload {
  std::string metricName;
  uint64_t timestamp;
  double value;
  EncodingType encodingType;
};

}  // namespace calor

#endif
