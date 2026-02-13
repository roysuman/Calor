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

#ifndef CALOR_ZSTD_WRAPPER_HPP
#define CALOR_ZSTD_WRAPPER_HPP

#include <cstddef>
#include <vector>

namespace calor {

/**
 * Wrapper class for high-performance Zstandard (ZSTD) compression and
 * decompression.
 *
 * This utility class provides static methods to easily compress and decompress
 * std::vector<uint8_t> data using the ZSTD library. It abstracts away the
 * complexities of ZSTD API calls, memory management for buffers, and error
 * handling.
 *
 * ZSTD is chosen for its excellent balance of compression ratio and speed,
 * making it suitable for compressing FrozenBlock data in the warm storage
 * tier.
 */
class ZstdWrapper {
 public:
  /**
   * Compresses a byte vector using Zstandard.
   *
   * This method takes an input byte vector and compresses it using ZSTD.
   * It handles buffer allocation for the compressed output and checks for
   * compression errors.
   *
   * @param input The std::vector<uint8_t> containing the data to compress.
   * @param compressionLevel The ZSTD compression level (1-22). Higher levels
   * mean better compression ratio but slower speed. Default is 3.
   * @return A std::vector<uint8_t> containing the ZSTD-compressed data.
   * @throws std::runtime_error if compression fails.
   */
  static std::vector<uint8_t> compress(const std::vector<uint8_t>& input, int compressionLevel = 3);

  /**
   * Decompresses a Zstandard-compressed byte vector.
   *
   * This method takes a ZSTD-compressed input byte vector and decompresses
   * it. It requires the originalSize of the data before compression to
   * allocate the output buffer correctly and checks for decompression errors.
   *
   * @param input The std::vector<uint8_t> containing the ZSTD-compressed
   * data.
   * @param originalSize The exact size in bytes of the data before
   * compression. This is crucial for correct buffer allocation during
   * decompression.
   * @return A std::vector<uint8_t> containing the decompressed (original)
   * data.
   * @throws std::runtime_error if decompression fails or originalSize is
   * incorrect.
   */
  static std::vector<uint8_t> decompress(const std::vector<uint8_t>& input, size_t originalSize);
};

}  // namespace calor

#endif
