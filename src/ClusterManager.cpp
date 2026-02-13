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

#include "calor/ClusterManager.hpp"

#include <functional>  // For std::hash
#include <stdexcept>   // For std::runtime_error

#include "calor/Logger.hpp"    // For CALOR_DEBUG, CALOR_ERROR
#include "external/httplib.h"  // For httplib::Client and related functionalities

namespace calor {

/**
 * Constructs a ClusterManager instance.
 *
 * Initializes the manager with this node's unique identifier and a list of all
 * nodes in the cluster. It validates that selfId is present in the
 * initialNodes list and then builds the consistent hash ring.
 *
 * @param selfId The unique ID of the current node.
 * @param initialNodes A vector containing all nodes in the cluster.
 * @throws std::runtime_error if selfId is not found within initialNodes.
 */
ClusterManager::ClusterManager(std::string selfId, std::vector<Node> initialNodes)
    : selfId_(std::move(selfId)), nodes_(std::move(initialNodes)) {
  bool selfNodeFound = false;
  for (const auto& node : nodes_) {
    if (node.id == selfId_) {
      selfNode_ = node;
      selfNodeFound = true;
      break;
    }
  }
  if (!selfNodeFound) {
    throw std::runtime_error("Self ID '" + selfId_ + "' not found in node list.");
  }
  updateRing();
}

/**
 * (Re)builds the consistent hash ring.
 *
 * This private method populates ring_, which maps hash values to Node
 * pointers. To improve load distribution and minimize rebalancing during node
 * additions/removals, each physical node is assigned multiple "virtual nodes"
 * (here, 10 virtual nodes). A simple std::hash is used to generate hash
 * points on the ring. The mutex_ protects ring_ during updates.
 */
void ClusterManager::updateRing() {
  std::lock_guard<std::mutex> lock(mutex_);
  ring_.clear();
  for (const auto& node : nodes_) {
    // Assign 10 virtual nodes per physical node for better distribution.
    for (int i = 0; i < 10; ++i) {
      std::string virtualNodeId = node.id + "-" + std::to_string(i);
      uint32_t hash = std::hash<std::string>{}(virtualNodeId);
      ring_[hash] = &node;
    }
  }
}

/**
 * Forwards an HTTP request to a target peer node in the cluster.
 *
 * This method constructs an httplib::Client for the targetNode's address
 * and sends an HTTP POST or GET request based on the method parameter.
 * It handles network errors and non-200 HTTP status codes by throwing a
 * std::runtime_error, ensuring that the caller is aware of failed forwarding
 * attempts.
 *
 * @param targetNode The Node to which the request should be forwarded.
 * @param method The HTTP method (GET or POST) to use for the forwarded
 * request.
 * @param path The URL path (e.g., "/write", "/query") on the target node.
 * @param payload The HTTP body payload for POST requests (empty for GET).
 * @throws std::runtime_error if the forwarding fails due to network issues or
 * non-200 response.
 */
void ClusterManager::forwardRequest(const Node& targetNode, HttpMethod method, const std::string& path,
                                    const std::string& payload) {
  httplib::Client cli(targetNode.address.c_str());
  httplib::Result res;

  CALOR_DEBUG("Forwarding request to {}{} Method: {} Body size: {}", targetNode.address, path,
              (method == HttpMethod::GET ? "GET" : "POST"), payload.size());

  if (method == HttpMethod::POST) {
    res = cli.Post(path.c_str(), payload, "text/plain");
  } else {
    res = cli.Get(path.c_str());
  }

  if (!res) {
    throw std::runtime_error("Failed to forward request to " + targetNode.address + path +
                             ": Network error or no response: " + httplib::to_string(res.error()));
  }
  if (res->status != 200) {
    throw std::runtime_error("Failed to forward request to " + targetNode.address + path + ": HTTP status " +
                             std::to_string(res->status) + " - " + res->body);
  }
}
/**
 * Determines the owning node for a given metric using the consistent
 * hash ring.
 *
 * It hashes the metricName to find a point on the ring, then uses
 * lower_bound to find the first node whose hash point is greater than or
 * equal to the metric's hash. If no such node is found (i.e., it wraps around
 * the ring), it returns the first node. This ensures deterministic routing for
 * a given metric.
 *
 * @param metricName The name of the metric to resolve to an owning node.
 * @return A const reference to the Node that is responsible for this metric.
 * @throws std::runtime_error if the consistent hash ring is empty (implies
 * misconfiguration).
 */
const Node& ClusterManager::getNodeForMetric(const std::string& metricName) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (ring_.empty()) {
    throw std::runtime_error("Cluster ring is empty. ClusterManager not initialized correctly.");
  }
  uint32_t hash = std::hash<std::string>{}(metricName);

  auto it = ring_.lower_bound(hash);
  if (it == ring_.end()) {
    it = ring_.begin();
  }
  return *it->second;
}

/**
 * Returns the Node information for the current instance of the storage
 * node.
 * @return A const reference to the Node object representing this server
 * instance.
 */
const Node& ClusterManager::getSelfNode() const { return selfNode_; }

/**
 * Checks if a given Node object corresponds to the current
 * ClusterManager instance.
 *
 * Used to determine if an incoming request should be processed locally or
 * forwarded to a peer.
 *
 * @param node The Node object to compare.
 * @return true if node.id matches selfId_, false otherwise.
 */
bool ClusterManager::isSelf(const Node& node) const { return node.id == selfId_; }

}  // namespace calor
