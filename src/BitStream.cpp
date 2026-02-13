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

#include "calor/BitStream.hpp"

#include <stdexcept>  // For std::out_of_range

namespace calor {

/**
 * Constructs a BitStream optimized for writing.
 *
 * Initializes all internal state variables for both writing and reading.
 * The internal data_ vector is pre-allocated with kInitialCapacity to
 * minimize reallocations during frequent writeBit/writeBits operations.
 * Read-related pointers (readByteIndex_, bitsInReadByte_, readByte_) are
 * initialized to a default state, effectively making the stream ready for
 * writing.
 */
BitStream::BitStream() noexcept
    : data_(),
      currentByte_(0),
      bitsInCurrentByte_(0),
      totalBits_(0),
      readByteIndex_(0),
      bitsInReadByte_(CHAR_BIT),
      readByte_(0) {
  data_.reserve(kInitialCapacity);
}

/**
 * Constructs a BitStream optimized for reading from an existing byte
 * buffer.
 *
 * The provided buffer is copied into the internal data_ vector, serving as
 * the source for readBit/readBits operations. The totalBits_ is
 * initialized assuming all bits within the physical bytes of the buffer are
 * meaningful. Write-related state variables (currentByte_,
 * bitsInCurrentByte_) are set to their default, unused states.
 *
 * @param buffer A std::vector<uint8_t> containing the compressed byte
 * sequence to read from.
 */
BitStream::BitStream(const std::vector<uint8_t>& buffer) noexcept
    : data_(buffer),
      currentByte_(0),
      bitsInCurrentByte_(0),
      totalBits_(buffer.size() * CHAR_BIT),
      readByteIndex_(0),
      bitsInReadByte_(CHAR_BIT),
      readByte_(0) {
  // Note: If the source buffer originates from a BitStream that had an
  // unaligned last byte (i.e., bitsInCurrentByte_ was not CHAR_BIT when
  // flushed), the true total meaningful bits (excluding zero padding) must be
  // managed externally by the decompressor, often passed via
  // IDecompressor::init().
}

/**
 * Writes a single bit (0 or 1) to the stream.
 *
 * The bit is shifted to the correct Most Significant Bit (MSB) position within
 * currentByte_ and then bitwise OR-ed. The bitsInCurrentByte_ counter is
 * incremented. Once currentByte_ is full (CHAR_BIT bits), it is
 * automatically flush()ed to the data_ vector.
 *
 * @param bit The bit value to write (0 or 1).
 */
void BitStream::writeBit(uint8_t bit) {
  currentByte_ |= (bit << (CHAR_BIT - 1 - bitsInCurrentByte_));
  bitsInCurrentByte_++;
  totalBits_++;
  if (bitsInCurrentByte_ == CHAR_BIT) {
    flush();
  }
}

/**
 * Writes a specific number of bits from a 64-bit value to the stream.
 *
 * This method iterates count times, extracting each bit from the value
 * (starting from the most significant and proceeding towards the least
 * significant bit). Each extracted bit is then written to the stream using
 * writeBit().
 *
 * @param value The 64-bit source value.
 * @param count The number of bits to write from value (valid range: 0-64).
 *              A count of 0 results in no operation.
 * @throws std::out_of_range if count is outside the valid range.
 */
void BitStream::writeBits(uint64_t value, int count) {
  if (count < 0 || count > 64) {
    throw std::out_of_range("Bit count must be between 0 and 64.");
  }
  if (count == 0) {
    return;
  }
  for (int i = count - 1; i >= 0; --i) {
    const uint8_t bit = static_cast<uint8_t>((value >> i) & 1);
    writeBit(bit);
  }
}

/**
 * Commits any partial byte in currentByte_ to the data_ vector.
 *
 * If bitsInCurrentByte_ is greater than 0, it means currentByte_ contains
 * unwritten bits. This method pads the remaining bits with zeros (implicitly,
 * as currentByte_ is initialized to 0 and only bits are OR-ed in), appends
 * currentByte_ to data_, and then resets currentByte_ and
 * bitsInCurrentByte_ for processing the next byte. This method is
 * automatically called when currentByte_ becomes full.
 */
void BitStream::flush() noexcept {
  if (bitsInCurrentByte_ > 0) {
    data_.push_back(currentByte_);
    currentByte_ = 0;
    bitsInCurrentByte_ = 0;
  }
}

/**
 * Reads a single bit from the stream.
 *
 * This method intelligently manages the loading of new bytes from data_ into
 * readByte_ as the current readByte_ is consumed. Bits are extracted from
 * readByte_ starting from the most significant position.
 *
 * @return The read bit (0 or 1).
 * @throws std::out_of_range if hasNext() returns false (i.e., attempt to
 * read beyond end of stream).
 */
uint8_t BitStream::readBit() {
  if (!hasNext()) {
    throw std::out_of_range("Attempt to read beyond end of stream.");
  }

  if (bitsInReadByte_ == CHAR_BIT) {
    readByte_ = data_[readByteIndex_];
    readByteIndex_++;
    bitsInReadByte_ = 0;
  }

  uint8_t bit = (readByte_ >> (CHAR_BIT - 1 - bitsInReadByte_)) & 1;
  bitsInReadByte_++;
  return bit;
}

/**
 * Reads a specific number of bits from the stream.
 *
 * This method calls readBit() iteratively count times to assemble the bits
 * into a uint64_t result. The first bit read becomes the most significant bit
 * of the final result.
 *
 * @param count The number of bits to read (valid range: 0-64).
 *              A count of 0 results in a return value of 0.
 * @return The assembled uint64_t value.
 * @throws std::out_of_range if count is invalid or if reading attempts to
 * go beyond the stream's end.
 */
uint64_t BitStream::readBits(int count) {
  if (count < 0 || count > 64) {
    throw std::out_of_range("Bit count must be between 0 and 64.");
  }
  if (count == 0) {
    return 0;
  }

  uint64_t result = 0;
  for (int i = 0; i < count; ++i) {
    result = (result << 1) | readBit();
  }
  return result;
}

/**
 * Resets the read position to the beginning of the data_ buffer.
 *
 * This method resets all internal state variables related to reading, allowing
 * the stream to be re-read from the very first bit. It does not affect any
 * buffered write operations or the data_ content.
 */
void BitStream::resetReadPosition() noexcept {
  readByteIndex_ = 0;
  bitsInReadByte_ = CHAR_BIT;
  readByte_ = 0;
}

/**
 * Checks if there are more bits available to read in the stream.
 *
 * This method determines whether a subsequent call to readBit() would succeed
 * without throwing an std::out_of_range exception. It considers both any
 * remaining bits in the currently loaded readByte_ and whether there are
 * additional bytes yet to be loaded from the data_ buffer.
 *
 * @return true if at least one more bit can be read, false otherwise.
 */
bool BitStream::hasNext() const noexcept {
  if (bitsInReadByte_ < CHAR_BIT && readByteIndex_ <= data_.size()) {
    return true;
  }
  return readByteIndex_ < data_.size();
}

/**
 * Returns the current logical bit position for reading within the
 * data_ buffer.
 *
 * This function calculates the absolute bit offset from the beginning of the
 * stream, combining the number of fully read bytes and the bits consumed from
 * the current byte. This position is crucial for decompressors to track their
 * progress relative to a total expected number of bits (e.g.,
 * totalMeaningfulBits) and to detect the logical end of a compressed block.
 *
 * @return The current read position in bits (0-indexed).
 */
size_t BitStream::getReadBitPosition() const noexcept {
  if (readByteIndex_ == 0 && bitsInReadByte_ == CHAR_BIT) {
    return 0;
  }
  if (readByteIndex_ > 0) {
    return (readByteIndex_ - 1) * CHAR_BIT + bitsInReadByte_;
  } else {
    return bitsInReadByte_;
  }
}

/**
 * Provides read-only access to the underlying byte sequence.
 *
 * For a writing stream, this returns the accumulated std::vector<uint8_t> of
 * flushed bytes. For a reading stream, this is the original buffer that was
 * provided during construction.
 *
 * @return A const reference to the internal std::vector<uint8_t> containing
 * the byte data.
 */
const std::vector<uint8_t>& BitStream::getData() const noexcept { return data_; }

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
size_t BitStream::getTotalBits() const noexcept { return totalBits_; }

}  // namespace calor
