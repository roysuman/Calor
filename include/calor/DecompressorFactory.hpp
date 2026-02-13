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

#ifndef CALOR_DECOMPRESSOR_FACTORY_HPP
#define CALOR_DECOMPRESSOR_FACTORY_HPP

#include <memory>

#include "calor/ChimpDecompressor.hpp"
#include "calor/GorillaDecompressor.hpp"
#include "calor/ICompressor.hpp"
#include "calor/IDecompressor.hpp"

namespace calor {

/**
 * Decoupled Factory for instantiating time-series decompression
 * algorithms.
 *
 * This factory class provides a centralized and flexible mechanism for creating
 * instances of IDecompressor implementations. It abstracts away the concrete
 * class names and their instantiation details from client code (e.g.,
 * TimeSeries).
 *
 * This design pattern promotes:
 * - **Decoupling:** Client code depends only on the IDecompressor interface,
 * not concrete classes.
 * - **Extensibility:** New decompression algorithms can be added by creating a
 * new IDecompressor implementation and updating this factory's create
 * method, without modifying core storage logic.
 * - **Maintainability:** All decompression algorithm choices are centralized
 * here.
 */
class DecompressorFactory {
 public:
  /**
   * Factory method that creates and returns a unique pointer to an
   * IDecompressor instance.
   *
   * Based on the provided EncodingType, the factory instantiates the
   * corresponding concrete decompressor class (e.g., GorillaDecompressor or
   * ChimpDecompressor). If an unknown or unhandled EncodingType is
   * provided, it defaults to GORILLA_CLASSIC.
   *
   * @param type The desired EncodingType to specify which decompression
   * algorithm to instantiate.
   * @return A std::unique_ptr<IDecompressor> to the newly created
   * decompressor instance.
   */
  static std::unique_ptr<IDecompressor> create(const EncodingType type) {
    switch (type) {
      case EncodingType::GORILLA_CLASSIC:
        return std::make_unique<GorillaDecompressor>();

      case EncodingType::CHIMP_ADVANCED:
        return std::make_unique<ChimpDecompressor>();

      // TODO: Add other decompressor types as needed (e.g.,
      // SIMD_VECTORIZED) when implemented.
      default:
        return std::make_unique<GorillaDecompressor>();
    }
  }
};

}  // namespace calor

#endif
