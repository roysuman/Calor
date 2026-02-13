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

#ifndef CALOR_BITSTREAM_HPP
#define CALOR_BITSTREAM_HPP

#include <climits>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace calor {

/**
 * A high-performance bit-level buffer for variable-length encoding and
 * decoding.
 *
 * BitStream provides an abstraction for efficiently writing arbitrary
 * bit-widths (1-64 bits) into a byte-aligned std::vector<uint8_t> storage,
 * and for reading them back. It is fundamental for compression algorithms like
 * Gorilla and Chimp, where data is packed based on information entropy rather
 * than standard type sizes.
 *
 * The stream uses Most Significant Bit (MSB) packing. This means bits are
 * written/read from left to right within each byte.
 */
class BitStream {
 public:
  /**
   * Constructs a BitStream optimized for writing.
   *
   * The internal buffer (data_) is pre-allocated with kInitialCapacity to
   * minimize reallocations during frequent writeBit/writeBits operations.
   * Internal read pointers are initialized to a default state, effectively
   * making this a write-only stream initially.
   */
  BitStream() noexcept;

  /**
   * Constructs a BitStream optimized for reading from an existing
   * byte buffer.
   *
   * The provided buffer is copied into the internal storage (data_) to
   * serve as the source for readBit/readBits operations. Internal write
   * pointers are initialized to a default state, effectively making this a
   * read-only stream initially.
   *
   * @param buffer A std::vector<uint8_t> containing the compressed byte
   * sequence to read from.
   */
  explicit BitStream(const std::vector<uint8_t>& buffer) noexcept;

  /**
   * Writes a single bit (0 or 1) to the stream.
   *
   * The bit is placed at the most significant available position in the
   * currentByte_. When currentByte_ is full (8 bits), it is automatically
   * flush()ed to data_.
   *
   * @param bit The bit value to write (0 or 1). Behavior is undefined for
   * other values.
   */
  void writeBit(uint8_t bit);

  /**
   * Writes a specific number of bits from a 64-bit value to the
   * stream.
   *
   * Bits are extracted from the value starting from its most significant
   * side (e.g., if count is 4, the 4 MSBs of value are written first).
   * This method iteratively calls writeBit() for each bit.
   *
   * @param value The 64-bit source value from which bits are extracted.
   * @param count The number of bits to extract from value (valid range:
   * 0-64). Throws std::out_of_range if count is outside this range.
   */
  void writeBits(uint64_t value, int count);

  /**
   * Commits any partial byte currently in memory to the storage
   * vector.
   *
   * If currentByte_ contains any unwritten bits (bitsInCurrentByte_ > 0),
   * it is padded with zeros at its least significant end and appended to
   * data_. The currentByte_ and bitsInCurrentByte_ are then reset. This
   * method is implicitly called when currentByte_ becomes full.
   */
  void flush() noexcept;

  /**
   * Reads a single bit (0 or 1) from the stream.
   *
   * Bits are read from the most significant available position in
   * readByte_. When readByte_ is exhausted, the next byte from data_ is
   * automatically loaded.
   *
   * @return The read bit value (0 or 1).
   * @throws std::out_of_range if an attempt is made to read beyond the end
   * of the stream.
   */
  uint8_t readBit();

  /**
   * Reads a specific number of bits from the stream.
   *
   * Bits are read iteratively by calling readBit() and are assembled into a
   * 64-bit result, with the first read bit becoming the MSB of the result.
   *
   * @param count The number of bits to read (valid range: 0-64).
   *              Throws std::out_of_range if count is outside this range.
   * @return The 64-bit value containing the assembled bits.
   * @throws std::out_of_range if an attempt is made to read beyond the end
   * of the stream.
   */
  uint64_t readBits(int count);

  /**
   * Resets the read position to the beginning of the stream.
   *
   * This allows the BitStream to be re-read from the start.
   * It does not affect any buffered write operations.
   */
  void resetReadPosition() noexcept;

  /**
   * Checks if there are more bits available to read in the stream.
   *
   * Considers both remaining bits in the current readByte_ and additional
   * bytes available in the data_ buffer.
   *
   * @return True if at least one more bit can be read, false otherwise.
   */
  bool hasNext() const noexcept;

  /**
   * Returns the current logical bit position for reading within the
   * data_ buffer.
   *
   * This position is crucial for decompressors to track their progress and
   * determine if they are approaching a logical end-of-stream defined by a
   * bit count.
   *
   * @return The current read position in bits (0-indexed).
   */
  size_t getReadBitPosition() const noexcept;

  /**
   * Provides read-only access to the underlying byte sequence.
   *
   * This returns the accumulated compressed bytes. For a writing stream, this
   * includes any bytes already flushed. For a reading stream, this is the
   * original buffer.
   *
   * @return A const reference to the internal std::vector<uint8_t>
   * containing the byte data.
   */
  const std::vector<uint8_t>& getData() const noexcept;

  /**
   * Returns the total number of bits considered "meaningful" in the
   * stream.
   *
   * For a stream primarily used for writing, this is the totalBits_ tracked
   * during writeBit()/writeBits(). For a stream constructed from an
   * existing buffer, it typically assumes all bits in all bytes of the buffer
   * are meaningful (buffer.size() * CHAR_BIT), unless specific metadata is
   * provided.
   *
   * @return The total number of bits.
   */
  size_t getTotalBits() const noexcept;

 private:
  static constexpr size_t kInitialCapacity = 1024;

  std::vector<uint8_t> data_;
  uint8_t currentByte_;
  int bitsInCurrentByte_;
  size_t totalBits_;

  size_t readByteIndex_;
  int bitsInReadByte_;
  uint8_t readByte_;
};

}  // namespace calor

#endif  // CALOR_BITSTREAM_HPP
