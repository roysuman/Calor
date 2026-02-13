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

#ifndef CALOR_REAPER_SERVICE_HPP
#define CALOR_REAPER_SERVICE_HPP

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace calor {

class ShardMap;  // Forward declaration: ReaperService interacts with ShardMap.

/**
 * Manages the lifecycle and retention of time-series data blocks.
 *
 * The ReaperService operates as a background thread responsible for
 * periodically scanning the ShardMap for expired or aged out data blocks.
 * It enforces data retention policies (Time-To-Live - TTL) by purging old
 * blocks from memory and disk. It also triggers proactive block rotations if
 * active blocks exceed certain age limits.
 *
 * This service is critical for preventing indefinite memory growth and
 * maintaining the overall health and performance of the storage node.
 */
class ReaperService {
 public:
  /**
   * Constructs a ReaperService instance.
   *
   * @param map A reference to the global ShardMap managed by this node.
   *            The ReaperService will operate on this ShardMap.
   * @param ttl The Time-To-Live (TTL) for data blocks, in seconds. Blocks
   *            older than this duration will be reaped.
   * @param check_interval_ms The frequency (in milliseconds) at which the
   *                          reaper thread wakes up to perform its scan.
   */
  ReaperService(ShardMap& map, uint64_t ttl, int check_interval_ms = 5000);

  /**
   * Destructor for ReaperService.
   * Ensures that the background worker thread is stopped and joined
   * gracefully.
   */
  ~ReaperService();

  /**
   * Starts the background ReaperService worker thread.
   *
   * The worker thread will begin executing the process() method.
   * If the thread is already running, this call has no effect.
   */
  void start();

  /**
   * Signals the background ReaperService worker thread to stop.
   *
   * This method sets a stop signal and notifies the worker thread's condition
   * variable. It then waits for the worker thread to finish its execution
   * (join()).
   */
  void stop();

 private:
  /**
   * The main loop executed by the background worker thread.
   *
   * This method periodically wakes up (based on interval_), scans the
   * ShardMap for expired data blocks (reap), and triggers rotations for
   * active blocks that have exceeded their age limits (rotateBlock).
   */
  void process();

  std::atomic<bool> stopSignal_{false};
  std::thread worker_;
  std::mutex cv_m_;
  std::condition_variable cv_;

  ShardMap& shardMap_;
  uint64_t ttl_seconds_;
  std::chrono::milliseconds interval_;
};

}  // namespace calor

#endif
