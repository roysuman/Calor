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

#ifndef CALOR_CLUSTER_MANAGER_HPP
#define CALOR_CLUSTER_MANAGER_HPP

#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace calor {

/**
 * Represents a single node in the Calor cluster.
 *
 * This struct holds the unique identifier and network address (host:port)
 * for a storage node, enabling inter-node communication and routing.
 */
struct Node {
  std::string id;
  std::string address;
};

/**
 * Enumeration for supported HTTP methods in request forwarding.
 *
 * Used by the ClusterManager to specify the type of HTTP request
 * when forwarding operations to peer nodes.
 */
enum class HttpMethod {
  GET,  ///< HTTP GET method.
  POST  ///< HTTP POST method.
};

/**
 * Manages the cluster topology and routes requests using consistent
 * hashing.
 *
 * The ClusterManager is a core component for distributed operations in the
 * Calor storage node. It maintains a view of all nodes in the cluster and
 * uses a consistent hashing algorithm (based on std::hash and a virtual node
 * ring) to deterministically map a metric name to its owning node. This ensures
 * that write and read requests for a specific metric are always directed to the
 * same responsible node, adhering to the shared-nothing architecture.
 *
 * It also provides functionality to forward requests to peer nodes.
 */
class ClusterManager {
 public:
  /**
   * Constructs a ClusterManager for a specific node within a
   * cluster.
   *
   * Initializes the consistent hash ring based on the provided list of all
   * cluster nodes. It identifies the current node's own address and sets up
   * the mapping.
   *
   * @param selfId The unique identifier of this specific node.
   * @param initialNodes A list of all nodes participating in the cluster.
   * @throws std::runtime_error if selfId is not found in initialNodes.
   */
  explicit ClusterManager(std::string selfId, std::vector<Node> initialNodes);

  /**
   * Determines the owning node for a given metric using consistent
   * hashing.
   *
   * The metric name is hashed, and the consistent hash ring is traversed to
   * find the node responsible for that portion of the hash space.
   *
   * @param metricName The name of the metric to resolve to an owning node.
   * @return A const reference to the Node structure representing the owner.
   * @throws std::runtime_error if the cluster ring is empty (should not
   * happen after initialization).
   */
  const Node& getNodeForMetric(const std::string& metricName);

  /**
   * Returns the Node information for the current instance of the
   * storage node.
   * @return A const reference to the Node structure of this node.
   */
  const Node& getSelfNode() const;

  /**
   * Checks if a given Node represents the current instance of the
   * storage node.
   * @param node The Node to compare against this node.
   * @return true if node.id matches selfId_, false otherwise.
   */
  bool isSelf(const Node& node) const;

  /**
   * Forwards an HTTP request to a target peer node in the cluster.
   *
   * This method is used when a request arrives at a node that is not the
   * owner for the requested metric. It uses httplib::Client to send the
   * request to the actual owning node. The response (or an exception) from
   * the peer is propagated.
   *
   * @param targetNode The Node to which the request should be forwarded.
   * @param method The HTTP method (GET or POST) to use for the forwarded
   * request.
   * @param path The URL path (e.g., "/write", "/query") on the target node.
   * @param payload The HTTP body payload for POST requests (empty for GET).
   * @throws std::runtime_error if the forwarding fails (e.g., network
   * error, non-200 HTTP status).
   */
  void forwardRequest(const Node& targetNode, HttpMethod method, const std::string& path,
                      const std::string& payload = "");

 private:
  /**
   * (Re)builds the consistent hash ring.
   *
   * This private method is called during construction and can be called if
   * the cluster topology changes (e.g., nodes are added or removed). It
   * assigns multiple "virtual nodes" to each physical node to improve load
   * distribution across the hash space.
   */
  void updateRing();

  std::string selfId_;
  Node selfNode_;
  std::vector<Node> nodes_;
  std::map<uint32_t, const Node*> ring_;
  mutable std::mutex mutex_;
};

}  // namespace calor

#endif
