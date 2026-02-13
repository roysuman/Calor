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

#include "calor/ClusterServiceImpl.hpp"

#include "calor/Logger.hpp"

namespace calor {

ClusterServiceImpl::ClusterServiceImpl(std::shared_ptr<ClusterManager> clusterManager,
                                       std::shared_ptr<ShardMap> shardMap)
    : clusterManager_(std::move(clusterManager)), shardMap_(std::move(shardMap)) {}

grpc::Status ClusterServiceImpl::RegisterNode(grpc::ServerContext* context, const cluster::RegisterNodeRequest* request,
                                              cluster::RegisterNodeResponse* response) {
  CALOR_INFO("Received RegisterNode request from {}: Node ID={}, Address={}:{}", context->peer(), request->node_id(),
             request->address(), request->port());
  // TODO: Implement actual node registration logic
  response->set_success(true);
  response->set_message("Node registered successfully (mock).");
  return grpc::Status::OK;
}

grpc::Status ClusterServiceImpl::ReplicateData(grpc::ServerContext* context,
                                               const cluster::ReplicateDataRequest* request,
                                               cluster::ReplicateDataResponse* response) {
  CALOR_INFO(
      "Received ReplicateData request from {} for node {} with {} data "
      "points.",
      context->peer(), request->target_node_id(), request->data_points_size());
  // TODO: Implement actual data replication logic
  response->set_success(true);
  response->set_message("Data replicated successfully (mock).");
  return grpc::Status::OK;
}

grpc::Status ClusterServiceImpl::GetNodeStatus(grpc::ServerContext* context,
                                               const cluster::GetNodeStatusRequest* request,
                                               cluster::GetNodeStatusResponse* response) {
  CALOR_INFO("Received GetNodeStatus request from {} for node {}.", context->peer(), request->node_id());
  // TODO: Implement actual node status logic
  response->set_online(true);
  response->set_status_message("Node is online (mock).");
  response->set_active_shards(shardMap_->getShardCount());  // Example: return actual shard count
  // No managed metrics for now
  return grpc::Status::OK;
}

}  // namespace calor
