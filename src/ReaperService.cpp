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

#include "calor/ReaperService.hpp"

#include <chrono>        // For std::chrono::duration_cast, std::chrono::system_clock
#include <iostream>      // For std::cout (debugging/logging)
#include <shared_mutex>  // For std::shared_lock, std::shared_mutex

#include "calor/Logger.hpp"      // For CALOR_INFO, CALOR_DEBUG
#include "calor/ShardMap.hpp"    // For ShardMap and its methods
#include "calor/TimeSeries.hpp"  // For TimeSeries and its methods

namespace calor {

/**
 * Constructs a ReaperService instance.
 *
 * Initializes the service with a reference to the ShardMap it will manage,
 * the Time-To-Live (TTL) duration, and the check interval.
 *
 * @param map A reference to the global ShardMap managed by this node.
 *            The ReaperService will operate on this ShardMap.
 * @param ttl The Time-To-Live (TTL) for data blocks, in seconds. Blocks
 *            older than this duration will be reaped.
 * @param check_interval_ms The frequency (in milliseconds) at which the
 *                          reaper thread wakes up to perform its scan.
 */
ReaperService::ReaperService(ShardMap& map, uint64_t ttl, int check_interval_ms)
    : shardMap_(map), ttl_seconds_(ttl), interval_(check_interval_ms) {
  CALOR_INFO("ReaperService initialized with TTL: {}s, interval: {}ms.", ttl_seconds_, interval_.count());
}

/**
 * Destructor for ReaperService.
 * Ensures that the background worker thread is stopped and joined gracefully.
 */
ReaperService::~ReaperService() {
  stop();
  CALOR_INFO("ReaperService destroyed.");
}

/**
 * Starts the background ReaperService worker thread.
 *
 * Creates and detaches a new std::thread that executes the process()
 * method. If the worker thread is already joinable (meaning it's running), the
 * call is ignored.
 */
void ReaperService::start() {
  if (worker_.joinable()) return;
  stopSignal_ = false;
  worker_ = std::thread(&ReaperService::process, this);
  CALOR_INFO("ReaperService worker thread started.");
}

/**
 * Signals the background ReaperService worker thread to stop.
 *
 * Sets the stopSignal_ flag to true, notifies the condition variable (cv_)
 * to wake up the worker thread, and then join()s the worker thread to ensure
 * it completes before stop() returns.
 */
void ReaperService::stop() {
  stopSignal_ = true;
  cv_.notify_all();
  if (worker_.joinable()) worker_.join();
  CALOR_INFO("ReaperService worker thread stopped.");
}

/**
 * The main loop executed by the background worker thread.
 *
 * This method runs continuously until stopSignal_ is set. In each iteration,
 * it waits for interval_ (or until stop() is called), then calculates
 * the current threshold for data retention. It iterates through all shards
 * in the ShardMap and for each TimeSeries within those shards, it performs:
 * 1. Data Retention: Calls TimeSeries::reap() to purge old data blocks.
 * 2. Proactive Cooling: Calls TimeSeries::rotateBlock() if active
 *    blocks exceed certain age limits.
 */
void ReaperService::process() {
  CALOR_INFO("ReaperService process loop started.");
  while (!stopSignal_) {
    std::unique_lock<std::mutex> lock(cv_m_);
    cv_.wait_for(lock, interval_, [this] { return stopSignal_.load(); });

    if (stopSignal_) break;

    uint64_t now =
        std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    uint64_t threshold = now - ttl_seconds_;

    CALOR_DEBUG("ReaperService scan: Now={}, TTL={}, Threshold={}", now, ttl_seconds_, threshold);

    for (size_t i = 0; i < shardMap_.getShardCount(); ++i) {
      auto& shard = shardMap_.getShard(i);

      std::shared_lock<std::shared_mutex> read_lock(shard.rw_lock_);
      for (auto& ts : shard.getAllSeries()) {
        // Data Retention
        size_t reclaimed_bytes = ts->reap(threshold);
        if (reclaimed_bytes > 0) {
          CALOR_DEBUG("Reaped {} bytes from TimeSeries '{}'.", reclaimed_bytes, ts->getName());
        }

        // Proactive Cooling
        uint64_t currentBlockStartTime = ts->getCurrentBlockStartTime();
        if (currentBlockStartTime != 0 && (now - currentBlockStartTime >= 3600)) {
          CALOR_DEBUG("Rotating old active block for TimeSeries '{}'.", ts->getName());
          ts->rotateBlock();
        }
      }
    }
  }
  CALOR_INFO("ReaperService process loop stopped.");
}

}  // namespace calor
