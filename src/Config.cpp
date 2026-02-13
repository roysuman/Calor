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

#include "calor/Config.hpp"

#include <fstream>  // For YAML::LoadFile to check file existence
#include <iomanip>  // For std::fixed and std::setprecision (used in logging, not directly here)

#include "calor/Logger.hpp"  // For CALOR_ERROR, CALOR_WARN

namespace calor {

/**
 * Loads application configuration from a YAML file.
 *
 * This static method parses the YAML file specified by filePath and populates
 * an AppConfig structure. It provides robust error handling for missing
 * files, parsing issues, and missing critical configuration parameters. Default
 * values are assigned for optional parameters if they are not specified in the
 * file.
 *
 * The structure of the YAML file is expected to be as follows:
 * yaml
 * # Node specific settings
 * node_id: "node1"
 * node_address: "localhost:8080"
 * wal_file_path: "/var/log/calor/node1_wal.log"
 * data_path: "/var/data/calor/node1"
 *
 * # Cluster topology
 * cluster_nodes:
 *   - id: "node1"
 *     address: "localhost:8080"
 *   - id: "node2"
 *     address: "localhost:8081"
 *
 * # Storage engine settings
 * storage:
 *   shard_count: 1024
 *   encoding_type: "GORILLA_CLASSIC" # or "CHIMP_ADVANCED"
 *   block_size_threshold: 1000
 *
 * # Reaper service settings
 * reaper:
 *   ttl_seconds: 3600
 *   interval_ms: 5000
 *
 * # Write-Ahead Log settings
 * wal:
 *   fsync_time_threshold_seconds: 60
 *   fsync_size_threshold_mb: 64
 *
 *
 * @param filePath The path to the YAML configuration file.
 * @return An AppConfig object populated with settings from the file.
 * @throws std::runtime_error if the file cannot be loaded, parsing fails,
 *         or essential configuration parameters are missing or invalid.
 */
AppConfig AppConfig::loadFromFile(const std::string& filePath) {
  AppConfig config;
  try {
    YAML::Node node = YAML::LoadFile(filePath);

    if (node["node_id"]) {
      config.node_id = node["node_id"].as<std::string>();
    } else {
      throw std::runtime_error(
          "Config error: 'node_id' is missing. This is a mandatory "
          "field.");
    }
    if (node["node_address"]) {
      config.node_address = node["node_address"].as<std::string>();
    } else {
      throw std::runtime_error(
          "Config error: 'node_address' is missing. Expected format "
          "host:port.");
    }
    if (node["grpc_port"]) {
      config.grpc_port = node["grpc_port"].as<int>();
    } else {
      config.grpc_port = 50051;  // Default gRPC port
      CALOR_WARN("Config: 'grpc_port' not specified, defaulting to {}.", config.grpc_port);
    }
    if (node["wal_file_path"]) {
      config.wal_file_path = node["wal_file_path"].as<std::string>();
    } else {
      config.wal_file_path = "calor_wal_" + config.node_id + ".log";
      CALOR_WARN("Config: 'wal_file_path' not specified, defaulting to '{}'.", config.wal_file_path);
    }
    if (node["data_path"]) {
      config.data_path = node["data_path"].as<std::string>();
    } else {
      config.data_path = "data";
      CALOR_WARN("Config: 'data_path' not specified, defaulting to '{}'.", config.data_path);
    }

    if (node["cluster_nodes"]) {
      for (const auto& n : node["cluster_nodes"]) {
        Node clusterNode;
        if (n["id"]) {
          clusterNode.id = n["id"].as<std::string>();
        } else {
          throw std::runtime_error(
              "Config error: 'id' missing for a cluster node in "
              "'cluster_nodes'.");
        }
        if (n["address"]) {
          clusterNode.address = n["address"].as<std::string>();
        } else {
          throw std::runtime_error(
              "Config error: 'address' missing for a cluster node in "
              "'cluster_nodes'.");
        }
        config.cluster_nodes.push_back(clusterNode);
      }
      if (config.cluster_nodes.empty()) {
        throw std::runtime_error("Config error: 'cluster_nodes' is provided but is empty.");
      }
    } else {
      throw std::runtime_error(
          "Config error: 'cluster_nodes' is missing. At least one node "
          "must be defined.");
    }

    if (node["storage"]) {
      YAML::Node storageNode = node["storage"];
      if (storageNode["shard_count"]) {
        config.shard_count = storageNode["shard_count"].as<size_t>();
      } else {
        config.shard_count = 1024;
        CALOR_WARN(
            "Config: 'storage.shard_count' not specified, defaulting "
            "to {}.",
            config.shard_count);
      }
      if (storageNode["encoding_type"]) {
        std::string encodingStr = storageNode["encoding_type"].as<std::string>();
        if (encodingStr == "GORILLA_CLASSIC") {
          config.encoding_type = EncodingType::GORILLA_CLASSIC;
        } else if (encodingStr == "CHIMP_ADVANCED") {
          config.encoding_type = EncodingType::CHIMP_ADVANCED;
        } else {
          throw std::runtime_error("Config error: Unknown 'storage.encoding_type': " + encodingStr +
                                   ". Must be GORILLA_CLASSIC or CHIMP_ADVANCED.");
        }
      } else {
        config.encoding_type = EncodingType::GORILLA_CLASSIC;
        CALOR_WARN(
            "Config: 'storage.encoding_type' not specified, defaulting "
            "to GORILLA_CLASSIC.");
      }
      if (storageNode["block_size_threshold"]) {
        config.block_size_threshold = storageNode["block_size_threshold"].as<size_t>();
      } else {
        config.block_size_threshold = 1000;
        CALOR_WARN(
            "Config: 'storage.block_size_threshold' not specified, "
            "defaulting to {}.",
            config.block_size_threshold);
      }
    } else {
      throw std::runtime_error(
          "Config error: 'storage' section is missing. This is a "
          "mandatory section.");
    }

    if (node["reaper"]) {
      YAML::Node reaperNode = node["reaper"];
      if (reaperNode["ttl_seconds"]) {
        config.reaper_ttl_seconds = reaperNode["ttl_seconds"].as<uint64_t>();
      } else {
        config.reaper_ttl_seconds = 3600;
        CALOR_WARN(
            "Config: 'reaper.ttl_seconds' not specified, defaulting to "
            "{}s.",
            config.reaper_ttl_seconds);
      }
      if (reaperNode["interval_ms"]) {
        config.reaper_interval_ms = reaperNode["interval_ms"].as<int>();
      } else {
        config.reaper_interval_ms = 5000;
        CALOR_WARN(
            "Config: 'reaper.interval_ms' not specified, defaulting to "
            "{}ms.",
            config.reaper_interval_ms);
      }
    } else {
      config.reaper_ttl_seconds = 3600;
      config.reaper_interval_ms = 5000;
      CALOR_WARN(
          "Config: 'reaper' section not specified. Using defaults for "
          "reaper settings ({}s TTL, {}ms interval).",
          config.reaper_ttl_seconds, config.reaper_interval_ms);
    }

    if (node["wal"]) {
      YAML::Node walNode = node["wal"];
      if (walNode["fsync_time_threshold_seconds"]) {
        config.wal_fsync_time_threshold_seconds = walNode["fsync_time_threshold_seconds"].as<int>();
      } else {
        config.wal_fsync_time_threshold_seconds = 60;
        CALOR_WARN(
            "Config: 'wal.fsync_time_threshold_seconds' not specified, "
            "defaulting to {}s.",
            config.wal_fsync_time_threshold_seconds);
      }
      if (walNode["fsync_size_threshold_mb"]) {
        config.wal_fsync_size_threshold_bytes = walNode["fsync_size_threshold_mb"].as<size_t>() * 1024 * 1024;
      } else {
        config.wal_fsync_size_threshold_bytes = 64 * 1024 * 1024;
        CALOR_WARN(
            "Config: 'wal.fsync_size_threshold_mb' not specified, "
            "defaulting to {}MB.",
            config.wal_fsync_size_threshold_bytes / (1024 * 1024));
      }
    } else {
      config.wal_fsync_time_threshold_seconds = 60;
      config.wal_fsync_size_threshold_bytes = 64 * 1024 * 1024;
      CALOR_WARN(
          "Config: 'wal' section not specified. Using defaults for WAL "
          "fsync settings ({}s, {}MB).",
          config.wal_fsync_time_threshold_seconds, config.wal_fsync_size_threshold_bytes / (1024 * 1024));
    }

  } catch (const YAML::BadFile& e) {
    CALOR_CRITICAL("Failed to load config file: {}. Error: {}", filePath, e.what());
    throw std::runtime_error("Failed to load config file.");
  } catch (const YAML::Exception& e) {
    CALOR_CRITICAL("Error parsing config file {}: {}", filePath, e.what());
    throw std::runtime_error("Error parsing config file.");
  } catch (const std::exception& e) {
    CALOR_CRITICAL("Configuration initialization error: {}", e.what());
    throw;
  }
  return config;
}

}  // namespace calor
