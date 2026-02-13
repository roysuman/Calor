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

#ifndef CALOR_COMPRESSOR_FACTORY_HPP
#define CALOR_COMPRESSOR_FACTORY_HPP

#include <memory>

#include "calor/ChimpCompressor.hpp"
#include "calor/GorillaCompressor.hpp"
#include "calor/ICompressor.hpp"

namespace calor {

/**
 * Decoupled Factory for instantiating time-series compression encoders.
 *
 * This factory class provides a centralized and flexible mechanism for creating
 * instances of ICompressor implementations. It abstracts away the concrete
 * class names and their instantiation details from client code (e.g.,
 * TimeSeries, ShardMap).
 *
 * This design pattern promotes:
 * - **Decoupling:** Client code depends only on the ICompressor interface,
 * not concrete classes.
 * - **Extensibility:** New compression algorithms can be added by creating a
 * new ICompressor implementation and updating this factory's create method,
 * without modifying core storage logic.
 * - **Maintainability:** All compression algorithm choices are centralized
 * here.
 */
class CompressorFactory {
 public:
  /**
   * Factory method that creates and returns a unique pointer to an
   * ICompressor instance.
   *
   * Based on the provided EncodingType, the factory instantiates the
   * corresponding concrete compressor class (e.g., GorillaCompressor or
   * ChimpCompressor). If an unknown or unhandled EncodingType is
   * provided, it defaults to GORILLA_CLASSIC.
   *
   * @param type The desired EncodingType to specify which compression
   * algorithm to instantiate.
   * @return A std::unique_ptr<ICompressor> to the newly created compressor
   * instance.
   */
  static std::unique_ptr<ICompressor> create(const EncodingType type) {
    switch (type) {
      case EncodingType::GORILLA_CLASSIC:
        return std::make_unique<GorillaCompressor>();

      case EncodingType::CHIMP_ADVANCED:
        return std::make_unique<ChimpCompressor>();

      // TODO: Add other compressor types as needed (e.g.,
      // SIMD_VECTORIZED) when implemented.
      default:
        return std::make_unique<GorillaCompressor>();
    }
  }
};

}  // namespace calor

#endif
