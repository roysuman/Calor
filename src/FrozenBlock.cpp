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

#include "calor/FrozenBlock.hpp"

#include <fstream>    // For std::ofstream, std::ifstream
#include <stdexcept>  // For std::runtime_error
#include <vector>     // For std::vector

#include "calor/Logger.hpp"       // For CALOR_ERROR, CALOR_WARN
#include "calor/ZstdWrapper.hpp"  // For ZstdWrapper::compress and decompress

namespace calor {

FrozenBlock::FrozenBlock(const std::vector<uint8_t>& rawBitStream, uint64_t startTs, uint64_t endTs,
                         size_t totalCompressedBits, EncodingType encodingType)
    : originalSize_(rawBitStream.size()),
      minTimestamp_(startTs),
      maxTimestamp_(endTs),
      totalCompressedBits_(totalCompressedBits),
      encodingType_(encodingType) {
  zstdData_ = ZstdWrapper::compress(rawBitStream);
}

std::vector<uint8_t> FrozenBlock::unfreeze() const { return ZstdWrapper::decompress(zstdData_, originalSize_); }

void FrozenBlock::saveToFile(const std::string& filePath) const {
  std::ofstream ofs(filePath, std::ios::binary);
  if (!ofs.is_open()) {
    CALOR_ERROR("Failed to open file for writing FrozenBlock: {}", filePath);
    throw std::runtime_error("Failed to open file for writing FrozenBlock.");
  }

  ofs.write(reinterpret_cast<const char*>(&minTimestamp_), sizeof(minTimestamp_));
  ofs.write(reinterpret_cast<const char*>(&maxTimestamp_), sizeof(maxTimestamp_));
  ofs.write(reinterpret_cast<const char*>(&originalSize_), sizeof(originalSize_));
  ofs.write(reinterpret_cast<const char*>(&totalCompressedBits_), sizeof(totalCompressedBits_));
  ofs.write(reinterpret_cast<const char*>(&encodingType_), sizeof(encodingType_));

  size_t zstdDataSize = zstdData_.size();
  ofs.write(reinterpret_cast<const char*>(&zstdDataSize), sizeof(zstdDataSize));
  ofs.write(reinterpret_cast<const char*>(zstdData_.data()), zstdDataSize);

  if (!ofs.good()) {
    CALOR_ERROR("Error writing FrozenBlock data to file: {}", filePath);
    throw std::runtime_error("Error writing FrozenBlock data to file.");
  }
}

std::unique_ptr<FrozenBlock> FrozenBlock::loadFromFile(const std::string& filePath) {
  std::ifstream ifs(filePath, std::ios::binary);
  if (!ifs.is_open()) {
    CALOR_WARN(
        "Failed to open file for reading FrozenBlock: {}. File might not "
        "exist yet.",
        filePath);
    return nullptr;
  }

  uint64_t minTs, maxTs;
  size_t origSize, totalCompBits;
  EncodingType encodingType;
  size_t zstdDataSize;

  if (!ifs.read(reinterpret_cast<char*>(&minTs), sizeof(minTs)) ||
      !ifs.read(reinterpret_cast<char*>(&maxTs), sizeof(maxTs)) ||
      !ifs.read(reinterpret_cast<char*>(&origSize), sizeof(origSize)) ||
      !ifs.read(reinterpret_cast<char*>(&totalCompBits), sizeof(totalCompBits)) ||
      !ifs.read(reinterpret_cast<char*>(&encodingType), sizeof(encodingType)) ||
      !ifs.read(reinterpret_cast<char*>(&zstdDataSize), sizeof(zstdDataSize))) {
    CALOR_ERROR("Error reading FrozenBlock metadata from file: {}", filePath);
    throw std::runtime_error("Error reading FrozenBlock metadata.");
  }

  std::vector<uint8_t> zstdData(zstdDataSize);
  if (!ifs.read(reinterpret_cast<char*>(zstdData.data()), zstdDataSize)) {
    CALOR_ERROR("Error reading FrozenBlock zstdData from file: {}", filePath);
    throw std::runtime_error("Error reading FrozenBlock zstdData.");
  }

  std::vector<uint8_t> rawBitStream = ZstdWrapper::decompress(zstdData, origSize);

  return std::make_unique<FrozenBlock>(rawBitStream, minTs, maxTs, totalCompBits, encodingType);
}

}  // namespace calor
