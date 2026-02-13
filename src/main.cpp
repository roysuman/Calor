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
#include <grpcpp/ext/proto_server_reflection_plugin.h>
// #include <grpcpp/ext/proto_server_reflection_info.h>
#include <grpcpp/grpcpp.h>
#include <grpcpp/health_check_service_interface.h>

#include <csignal>     // For std::signal
#include <filesystem>  // For std::filesystem::create_directories (requires C++17).
#include <iostream>    // For std::cerr, std::cout.
#include <limits>      // For std::numeric_limits (used in query for max timestamp).
#include <memory>      // For std::shared_ptr, std::make_shared, std::unique_ptr.
#include <vector>      // For std::vector.

#include "calor/ClusterManager.hpp"      // Manages cluster topology and request routing.
#include "calor/ClusterServiceImpl.hpp"  // gRPC service implementation
#include "calor/Config.hpp"              // Loads application configuration from YAML.
#include "calor/DataPointPayload.hpp"    // Structure for asynchronously processed data points.
#include "calor/Logger.hpp"              // Provides CALOR_INFO, CALOR_ERROR, etc. for logging.
#include "calor/ShardMap.hpp"            // Manages local time series data and worker threads.
#include "calor/WriteAheadLog.hpp"       // Ensures write durability and crash recovery.
#include "external/httplib.h"            // Lightweight HTTP server library.

// Helper function to run the gRPC server
void RunGrpcServer(const std::string& server_address, calor::ClusterServiceImpl* service,
                   std::unique_ptr<grpc::Server>* server_ptr) {
  grpc::ServerBuilder builder;
  // Listen on the given address without any authentication mechanism.
  builder.AddListeningPort(server_address, grpc::InsecureServerCredentials());
  // Register "service" as the instance through which we'll communicate with
  // clients. In this case it corresponds to an asynchronous service.
  builder.RegisterService(service);
  // Finally assemble the server.
  *server_ptr = builder.BuildAndStart();
  CALOR_INFO("gRPC Server listening on {}", server_address);
  // Wait for the server to shutdown. Note that this is a blocking call.
  // Call Shutdown() on the server object to terminate this.
  (*server_ptr)->Wait();
}

// Helper function to run the HTTP server
void RunHttpServer(httplib::Server* svr, const std::string& host, int port) {
  CALOR_INFO("HTTP server listening on {}:{}", host, port);
  if (!svr->listen(host.c_str(), port)) {
    CALOR_ERROR("Failed to start HTTP server on {}:{}", host, port);
  }
  CALOR_INFO("HTTP server stopped.");
}

/**
 * Main entry point for the Calor distributed time-series storage node.
 *
 * This function orchestrates the startup, configuration loading, component
 * initialization, HTTP API setup, and graceful shutdown of the storage node.
 * It implements a shared-nothing, horizontally scalable architecture for
 * handling time-series data.
 *
 * The server listens for incoming write and query requests, routes them
 * based on consistent hashing, and processes them asynchronously or locally.
 *
 * @param argc The number of command-line arguments.
 * @param argv An array of command-line argument strings. The first argument
 *             (if provided) is expected to be the path to the configuration
 * file.
 * @return 0 on successful execution, 1 on critical error.
 */
int main(int argc, char* argv[]) {
  std::string configFilePath = "config.yaml";
  if (argc >= 2) {
    configFilePath = argv[1];
  } else {
    CALOR_WARN("No config file path provided, defaulting to '{}'.", configFilePath);
  }

  calor::AppConfig config;
  try {
    config = calor::AppConfig::loadFromFile(configFilePath);
    CALOR_INFO("Configuration loaded successfully from '{}'.", configFilePath);
  } catch (const std::exception& e) {
    CALOR_CRITICAL("Failed to load configuration: {}", e.what());
    return 1;
  }

  try {
    std::filesystem::create_directories(config.data_path);

    auto clusterManager = std::make_shared<calor::ClusterManager>(config.node_id, config.cluster_nodes);
    auto selfNode = clusterManager->getSelfNode();

    auto shardMap = std::make_shared<calor::ShardMap>(config.shard_count, config.encoding_type, config.data_path);

    auto wal = std::make_shared<calor::WriteAheadLog>(config.wal_file_path,
                                                      std::chrono::seconds(config.wal_fsync_time_threshold_seconds),
                                                      config.wal_fsync_size_threshold_bytes);

    // WAL Replay for Crash Recovery
    shardMap->setReplaying(true);
    wal->replay(shardMap);
    shardMap->setReplaying(false);

    shardMap->startWorkerThreads(shardMap, wal);

    // Parse HTTP host and port from selfNode.address
    size_t colon_pos = selfNode.address.find(':');
    if (colon_pos == std::string::npos) {
      throw std::runtime_error("Invalid node address format. Expected host:port for HTTP.");
    }
    std::string http_host = selfNode.address.substr(0, colon_pos);
    int http_port = std::stoi(selfNode.address.substr(colon_pos + 1));

    CALOR_INFO("Calor Storage Node '{}' starting. HTTP on {}:{}, gRPC on {}:{}.", selfNode.id, http_host, http_port,
               http_host, config.grpc_port);
    CALOR_INFO("WAL Path: {}", config.wal_file_path);
    CALOR_INFO("Data Path: {}", config.data_path);

    // --- gRPC Server Setup ---
    calor::ClusterServiceImpl clusterService(clusterManager, shardMap);
    std::string grpc_server_address = http_host + ":" + std::to_string(config.grpc_port);
    std::unique_ptr<grpc::Server> grpc_server;
    std::thread grpc_server_thread(RunGrpcServer, grpc_server_address, &clusterService, &grpc_server);

    // --- HTTP Server Setup ---
    httplib::Server svr;

    svr.Get("/health", [](const httplib::Request&, httplib::Response& res) { res.set_content("OK", "text/plain"); });

    svr.Get("/metrics", [&](const httplib::Request&, httplib::Response& res) {
      std::string metrics_body;

      metrics_body +=
          "# HELP calor_total_metrics Total number of time series "
          "stored.\n";
      metrics_body += "# TYPE calor_total_metrics gauge\n";
      metrics_body += "calor_total_metrics " + std::to_string(shardMap->total_metrics()) + "\n";

      metrics_body +=
          "# HELP calor_write_requests_total Total write requests "
          "processed.\n";
      metrics_body += "# TYPE calor_write_requests_total counter\n";
      metrics_body += "calor_write_requests_total " + std::to_string(shardMap->getWriteRequestsTotal()) + "\n";

      metrics_body +=
          "# HELP calor_query_requests_total Total query requests "
          "processed.\n";
      metrics_body += "# TYPE calor_query_requests_total counter\n";
      metrics_body += "calor_query_requests_total " + std::to_string(shardMap->getQueryRequestsTotal()) + "\n";

      metrics_body +=
          "# HELP calor_wal_appends_total Total entries appended to "
          "WAL.\n";
      metrics_body += "# TYPE calor_wal_appends_total counter\n";
      metrics_body += "calor_wal_appends_total " + std::to_string(wal->getAppendsTotal()) + "\n";

      metrics_body +=
          "# HELP calor_wal_replays_total Total WAL replay operations "
          "performed.\n";
      metrics_body += "# TYPE calor_wal_replays_total counter\n";
      metrics_body += "calor_wal_replays_total " + std::to_string(wal->getReplaysTotal()) + "\n";

      metrics_body +=
          "# HELP calor_wal_replayed_entries_total Total entries "
          "replayed from WAL.\n";
      metrics_body += "# TYPE calor_wal_replayed_entries_total counter\n";
      metrics_body += "calor_wal_replayed_entries_total " + std::to_string(wal->getReplayedEntriesTotal()) + "\n";

      res.set_content(metrics_body, "text/plain; version=0.0.4; charset=utf-8");
    });

    svr.Post("/write", [&](const httplib::Request& req, httplib::Response& res) {
      std::string payload_str = req.body;
      size_t first_comma = payload_str.find(',');
      size_t second_comma = payload_str.find(',', first_comma + 1);

      if (first_comma == std::string::npos || second_comma == std::string::npos) {
        res.status = 400;
        res.set_content("Invalid payload format. Expected 'metric,timestamp,value'", "text/plain");
        return;
      }

      std::string metricName = payload_str.substr(0, first_comma);
      uint64_t timestamp;
      double value;
      try {
        timestamp = std::stoull(payload_str.substr(first_comma + 1, second_comma - (first_comma + 1)));
        value = std::stod(payload_str.substr(second_comma + 1));
      } catch (const std::exception& e) {
        res.status = 400;
        res.set_content(std::string("Invalid numeric format in payload: ") + e.what(), "text/plain");
        return;
      }

      try {
        const auto& ownerNode = clusterManager->getNodeForMetric(metricName);

        if (clusterManager->isSelf(ownerNode)) {
          auto payload = std::make_unique<calor::DataPointPayload>(
              calor::DataPointPayload{metricName, timestamp, value, config.encoding_type});
          shardMap->pushToShardQueue(metricName, std::move(payload));
          res.set_content("WRITE_QUEUED", "text/plain");
        } else {
          clusterManager->forwardRequest(ownerNode, calor::HttpMethod::POST, "/write", payload_str);
          res.set_content("WRITE_FORWARDED", "text/plain");
        }
      } catch (const std::exception& e) {
        CALOR_ERROR("Error processing write for metric {}: {}", metricName, e.what());
        res.status = 500;
        res.set_content(std::string("Internal Server Error: ") + e.what(), "text/plain");
      }
    });

    svr.Get("/query", [&](const httplib::Request& req, httplib::Response& res) {
      std::string metricName;
      uint64_t startTime = 0;
      uint64_t endTime = std::numeric_limits<uint64_t>::max();

      if (req.has_param("metric")) {
        metricName = req.get_param_value("metric");
      } else {
        res.status = 400;
        res.set_content("Missing 'metric' parameter.", "text/plain");
        return;
      }

      if (req.has_param("start_ts")) {
        try {
          startTime = std::stoull(req.get_param_value("start_ts"));
        } catch (const std::exception& e) {
          res.status = 400;
          res.set_content("Invalid 'start_ts' parameter: " + std::string(e.what()), "text/plain");
          return;
        }
      }

      if (req.has_param("end_ts")) {
        try {
          endTime = std::stoull(req.get_param_value("end_ts"));
        } catch (const std::exception& e) {
          res.status = 400;
          res.set_content("Invalid 'end_ts' parameter: " + std::string(e.what()), "text/plain");
          return;
        }
      }

      try {
        const auto& ownerNode = clusterManager->getNodeForMetric(metricName);

        if (clusterManager->isSelf(ownerNode)) {
          std::vector<calor::DataPoint> results;
          if (shardMap->query(metricName, startTime, endTime, results)) {
            std::string json_response = "[";
            for (size_t i = 0; i < results.size(); ++i) {
              json_response += "{";
              json_response += "\"timestamp\":" + std::to_string(results[i].timestamp);
              json_response += ",\"value\":" + std::to_string(results[i].value);
              json_response += "}";
              if (i < results.size() - 1) {
                json_response += ",";
              }
            }
            json_response += "]";
            res.set_content(json_response, "application/json");
          } else {
            res.status = 404;
            res.set_content("Metric not found.", "text/plain");
          }
        } else {
          std::string forward_path = "/query?metric=" + httplib::encode_uri(metricName);
          if (req.has_param("start_ts")) forward_path += "&start_ts=" + req.get_param_value("start_ts");
          if (req.has_param("end_ts")) forward_path += "&end_ts=" + req.get_param_value("end_ts");

          httplib::Client cli(ownerNode.address.c_str());
          httplib::Result forwarded_res = cli.Get(forward_path.c_str());

          if (!forwarded_res) {
            throw std::runtime_error("Failed to forward query to " + ownerNode.address + ": No response from peer.");
          }
          res.status = forwarded_res->status;
          res.set_content(forwarded_res->body, forwarded_res->get_header_value("Content-Type"));
        }
      } catch (const std::exception& e) {
        CALOR_ERROR("Error processing query for metric {}: {}", metricName, e.what());
        res.status = 500;
        res.set_content(std::string("Internal Server Error: ") + e.what(), "text/plain");
      }
    });

    // Start HTTP server in a background thread
    std::thread http_server_thread(RunHttpServer, &svr, http_host, http_port);

    // Wait for a signal (e.g., Ctrl+C) to initiate shutdown
    sigset_t wait_mask;
    sigemptyset(&wait_mask);
    sigaddset(&wait_mask, SIGINT);
    sigaddset(&wait_mask, SIGTERM);
    pthread_sigmask(SIG_BLOCK, &wait_mask, nullptr);
    CALOR_INFO("Calor node is running. Press Ctrl+C to exit.");
    int sig;
    sigwait(&wait_mask, &sig);

    CALOR_INFO("Shutdown signal ({}) received.", sig == SIGINT ? "SIGINT" : "SIGTERM");

    // --- gRPC Server Shutdown ---
    CALOR_INFO("Shutting down gRPC server...");
    // The gRPC server's Wait() call in its thread will return once Shutdown()
    // is called.
    grpc_server->Shutdown();
    grpc_server_thread.join();
    CALOR_INFO("gRPC server shut down.");

    // --- HTTP Server Shutdown ---
    CALOR_INFO("Shutting down HTTP server...");
    svr.stop();
    http_server_thread.join();
    CALOR_INFO("HTTP server shut down.");

  } catch (const std::exception& e) {
    CALOR_CRITICAL("Fatal error during startup or execution: {}", e.what());
    return 1;
  }

  return 0;
}
