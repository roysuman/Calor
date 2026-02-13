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

#ifndef CALOR_CLUSTER_SERVICE_IMPL_HPP
#define CALOR_CLUSTER_SERVICE_IMPL_HPP

#include <grpcpp/grpcpp.h>

#include <memory>

#include "calor/ClusterManager.hpp"
#include "calor/ShardMap.hpp"
#include "cluster.grpc.pb.h"  // Generated gRPC header

namespace calor {

/**
 * Implements the gRPC ClusterService for inter-node communication.
 *
 * This class provides the server-side implementation for the RPC methods
 * defined in `cluster.proto`. It interacts with the `ClusterManager` and
 * `ShardMap` to handle distributed operations such as node registration,
 * data replication, and node status queries.
 */
class ClusterServiceImpl final : public cluster::ClusterService::Service {
 public:
  /**
   * Constructs a ClusterServiceImpl instance.
   *
   * @param clusterManager A shared pointer to the ClusterManager instance.
   * @param shardMap A shared pointer to the ShardMap instance.
   */
  ClusterServiceImpl(std::shared_ptr<ClusterManager> clusterManager, std::shared_ptr<ShardMap> shardMap);

  /**
   * Implements the RegisterNode RPC.
   *
   * Allows other nodes to register themselves with this node or announce
   * their presence.
   *
   * @param context Server context for the RPC.
   * @param request The RegisterNodeRequest message.
   * @param response The RegisterNodeResponse message.
   * @return grpc::Status indicating the success or failure of the RPC.
   */
  grpc::Status RegisterNode(grpc::ServerContext* context, const cluster::RegisterNodeRequest* request,
                            cluster::RegisterNodeResponse* response) override;

  /**
   * Implements the ReplicateData RPC.
   *
   * Handles incoming data replication requests from other nodes.
   *
   * @param context Server context for the RPC.
   * @param request The ReplicateDataRequest message.
   * @param response The ReplicateDataResponse message.
   * @return grpc::Status indicating the success or failure of the RPC.
   */
  grpc::Status ReplicateData(grpc::ServerContext* context, const cluster::ReplicateDataRequest* request,
                             cluster::ReplicateDataResponse* response) override;

  /**
   * Implements the GetNodeStatus RPC.
   *
   * Provides status information about this node to other cluster members.
   *
   * @param context Server context for the RPC.
   * @param request The GetNodeStatusRequest message.
   * @param response The GetNodeStatusResponse message.
   * @return grpc::Status indicating the success or failure of the RPC.
   */
  grpc::Status GetNodeStatus(grpc::ServerContext* context, const cluster::GetNodeStatusRequest* request,
                             cluster::GetNodeStatusResponse* response) override;

 private:
  std::shared_ptr<ClusterManager> clusterManager_;  ///< Manages cluster topology and routing.
  std::shared_ptr<ShardMap> shardMap_;              ///< Manages local time series data.
};

}  // namespace calor

#endif  // CALOR_CLUSTER_SERVICE_IMPL_HPP
