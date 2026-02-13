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

#include "calor/ZstdWrapper.hpp"

#include <zstd.h>  // ZSTD library functions.

#include <stdexcept>  // For std::runtime_error.
#include <string>     // For std::string (used in error messages).
#include <vector>     // For std::vector (explicit include for clarity).

namespace calor {

/**
 * Compresses a byte vector using Zstandard.
 *
 * This static method handles the ZSTD compression process. It calculates the
 * maximum possible compressed size, allocates a buffer, and then calls the
 * ZSTD_compress function. Error handling is integrated, converting ZSTD
 * error codes into std::runtime_error exceptions.
 *
 * @param input The std::vector<uint8_t> containing the data to compress.
 * @param compressionLevel The ZSTD compression level (1-22).
 * @return A std::vector<uint8_t> containing the ZSTD-compressed data.
 * @throws std::runtime_error if the input is empty or compression fails.
 */
std::vector<uint8_t> ZstdWrapper::compress(const std::vector<uint8_t>& input, int compressionLevel) {
  if (input.empty()) {
    // Return an empty vector for empty input, rather than throwing.
    // This makes the behavior predictable for empty data.
    return {};
  }

  size_t const maxDstSize = ZSTD_compressBound(input.size());
  std::vector<uint8_t> compressedBuffer(maxDstSize);

  size_t const cSize = ZSTD_compress(compressedBuffer.data(), maxDstSize, input.data(), input.size(), compressionLevel);

  if (ZSTD_isError(cSize)) {
    throw std::runtime_error(std::string("Zstd Compression Error: ") + ZSTD_getErrorName(cSize));
  }

  compressedBuffer.resize(cSize);
  return compressedBuffer;
}

/**
 * Decompresses a Zstandard-compressed byte vector.
 *
 * This static method handles the ZSTD decompression process. It allocates an
 * output buffer of originalSize, and then calls the ZSTD_decompress
 * function. It verifies that the decompressed size matches originalSize and
 * integrates error handling.
 *
 * @param input The std::vector<uint8_t> containing the ZSTD-compressed data.
 * @param originalSize The exact size in bytes of the data before compression.
 * @return A std::vector<uint8_t> containing the decompressed (original) data.
 * @throws std::runtime_error if the input is empty, decompression fails, or
 * size mismatch.
 */
std::vector<uint8_t> ZstdWrapper::decompress(const std::vector<uint8_t>& input, size_t originalSize) {
  if (input.empty()) {
    // Return an empty vector for empty input.
    return {};
  }

  std::vector<uint8_t> decompressedBuffer(originalSize);

  size_t const dSize = ZSTD_decompress(decompressedBuffer.data(), originalSize, input.data(), input.size());

  if (ZSTD_isError(dSize)) {
    throw std::runtime_error(std::string("Zstd Decompression Error: ") + ZSTD_getErrorName(dSize));
  }

  if (dSize != originalSize) {
    throw std::runtime_error("Zstd Integrity Error: Decompressed size mismatch. Expected " +
                             std::to_string(originalSize) + ", got " + std::to_string(dSize));
  }

  return decompressedBuffer;
}

}  // namespace calor
