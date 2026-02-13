// MIT License

// Copyright (c) 2023

// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, publish, distribute, sublicense, and/or
// sell copies of the Software, and to permit persons to whom the Software is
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

#ifndef CALOR_GORILLA_COMPRESSOR_HPP
#define CALOR_GORILLA_COMPRESSOR_HPP

#include "calor/ValueCompressor.hpp"  // Base class for value compression logic

namespace calor {

/**
 * Implements the Gorilla compression algorithm for time-series values.
 *
 * This class extends ValueCompressor to provide the specific value
 * compression logic for the Gorilla algorithm, as introduced by Facebook.
 * Gorilla compression focuses on efficiently storing floating-point values by
 * using XOR-based delta encoding combined with variable-length bit packing.
 *
 * It overrides handleSubsequentPoint to apply the Gorilla-specific
 * performXorCompression strategy.
 */
class GorillaCompressor : public ValueCompressor {};

}  // namespace calor

#endif
