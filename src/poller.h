/*
 * Copyright (C)2023 WWIV Software Services
 *
 * Licensed  under the  Apache License, Version  2.0 (the "License");
 * you may not use this  file  except in compliance with the License.
 * You may obtain a copy of the License at:
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless  required  by  applicable  law  or agreed to  in  writing,
 * software  distributed  under  the  License  is  distributed on an
 * "AS IS"  BASIS, WITHOUT  WARRANTIES  OR  CONDITIONS OF ANY  KIND,
 * either  express  or implied.  See  the  License for  the specific
 * language governing permissions and limitations under the License.
 */

#ifndef INCLUDED_WWIVDBG_POLLER_H
#define INCLUDED_WWIVDBG_POLLER_H

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

/**
 * Polls the debuggee's state on a background thread while attached.
 *
 * The poller only fetches the raw state JSON, using its own HTTP client. It
 * never touches DebugProtocol, so all debugger state stays on the UI thread,
 * which picks up results with TakeResult() (from TApplication::idle()).
 */
class StatePoller {
public:
  struct Result {
    // True if the request failed (server went away or returned an error).
    bool error{false};
    // The state JSON when error is false.
    std::string body;
  };

  explicit StatePoller(std::chrono::milliseconds interval = std::chrono::seconds(5));
  ~StatePoller();
  StatePoller(const StatePoller&) = delete;
  StatePoller& operator=(const StatePoller&) = delete;

  // Starts polling host:port, replacing any previous target.
  void Start(const std::string& host, int port);
  // Stops polling. Results from before this call are dropped.
  void Stop();
  // Returns the newest result since the last call, if any.
  std::optional<Result> TakeResult();

private:
  void Run();

  const std::chrono::milliseconds interval_;
  std::mutex mu_;
  std::condition_variable cv_;
  bool exit_{false};
  bool active_{false};
  // Bumped by Start() and Stop() so stale requests are dropped.
  uint64_t generation_{0};
  std::string host_;
  int port_{0};
  std::optional<Result> result_;
  std::thread thread_;
};

#endif
