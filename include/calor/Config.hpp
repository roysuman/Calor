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

#ifndef CALOR_CONFIG_HPP
#define CALOR_CONFIG_HPP

#include <yaml-cpp/yaml.h>

#include <stdexcept>
#include <string>
#include <vector>

#include "calor/ClusterManager.hpp"
#include "calor/ICompressor.hpp"

namespace calor {

// Note: The `Node` struct is defined in `calor/ClusterManager.hpp`.

struct AppConfig {
  std::string node_id;
  std::string node_address;
  int grpc_port;
  std::string wal_file_path;
  std::string data_path;

  std::vector<Node> cluster_nodes;

  size_t shard_count;
  EncodingType encoding_type;
  size_t block_size_threshold;

  uint64_t reaper_ttl_seconds;
  int reaper_interval_ms;

  int wal_fsync_time_threshold_seconds;
  size_t wal_fsync_size_threshold_bytes;

  /**

   * Loads application configuration from a YAML file.

   *

   * Parses the specified YAML file, extracts configuration parameters,

   * and populates an AppConfig object. Provides default values for

   * optional settings and throws std::runtime_error on critical

   * missing or malformed configuration entries.

   *

   * @param filePath The path to the YAML configuration file.

   * @return An AppConfig object populated with settings from the file.

   * @throws std::runtime_error if the file cannot be loaded or parsed, or

   * if critical settings are missing.

   */

  static AppConfig loadFromFile(const std::string& filePath);
};

}  // namespace calor

#endif
