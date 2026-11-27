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

#include "poller.h"
#include "httplib.h"

#include <memory>

StatePoller::StatePoller(std::chrono::milliseconds interval)
    : interval_(interval), thread_([this] { Run(); }) {}

StatePoller::~StatePoller() {
  {
    std::lock_guard lock(mu_);
    exit_ = true;
  }
  cv_.notify_all();
  thread_.join();
}

void StatePoller::Start(const std::string& host, int port) {
  {
    std::lock_guard lock(mu_);
    host_ = host;
    port_ = port;
    active_ = true;
    ++generation_;
    result_.reset();
  }
  cv_.notify_all();
}

void StatePoller::Stop() {
  {
    std::lock_guard lock(mu_);
    active_ = false;
    ++generation_;
    result_.reset();
  }
  cv_.notify_all();
}

std::optional<StatePoller::Result> StatePoller::TakeResult() {
  std::lock_guard lock(mu_);
  auto r = std::move(result_);
  result_.reset();
  return r;
}

void StatePoller::Run() {
  std::unique_ptr<httplib::Client> cli;
  std::string cli_host;
  int cli_port = 0;

  std::unique_lock lock(mu_);
  while (true) {
    // Wait out the interval, waking early for Start(), Stop() or exit.
    const auto gen = generation_;
    cv_.wait_for(lock, interval_, [&] { return exit_ || generation_ != gen; });
    if (exit_) {
      return;
    }
    if (!active_) {
      continue;
    }

    const auto host = host_;
    const auto port = port_;
    const auto request_gen = generation_;
    lock.unlock();

    if (!cli || host != cli_host || port != cli_port) {
      cli = std::make_unique<httplib::Client>(host, port);
      // Short timeouts so a hung server can't stall shutdown for long.
      cli->set_connection_timeout(std::chrono::seconds(2));
      cli->set_read_timeout(std::chrono::seconds(5));
      cli_host = host;
      cli_port = port;
    }
    Result r;
    if (auto res = cli->Get("/debug/v1/state"); res && res->status == 200) {
      r.body = std::move(res->body);
    } else {
      r.error = true;
    }

    lock.lock();
    if (exit_) {
      return;
    }
    if (active_ && generation_ == request_gen) {
      result_ = std::move(r);
    }
  }
}
