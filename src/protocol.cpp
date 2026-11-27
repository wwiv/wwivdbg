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

#include "protocol.h"
#include "httplib.h"
#include "strings.h"
#include "commands.h"
#include "fmt/format.h"
#include <string>
#include <optional>

#define Uses_TApplication

#include "tvision/tv.h"
#include <nlohmann/json.hpp>


DebugProtocol::DebugProtocol(TApplication *app, TView *desktop,
                             const std::string &host, int port)
    : app_(app), desktop_(desktop), host_(host), port_(port) {
  cli_ = std::make_unique<httplib::Client>(host_, port_);
}

DebugProtocol::~DebugProtocol() { 
  cli_.reset(nullptr);
}


bool DebugProtocol::UpdateSource() {
  if (auto source = Get("source")) {
    source_ = source.value();
    message(app_, evBroadcast, cmDebugSourceChanged, 0);
    return true;
  }
  return false;
}

using json = nlohmann::json;
bool DebugProtocol::UpdateState(const std::string& s, bool fireEvent) {
  try {
    const json j = json::parse(s);
    const auto& loc = j.at("location");
    DebugState state = state_;
    state.initial_module = j.at("initial_module").get<std::string>();
    state.module = loc.at("module").get<std::string>();
    state.pos = loc.at("pos").get<int>();
    state.row = loc.at("row").get<int>();
    state.col = loc.at("col").get<int>();

    std::vector<Variable> variables;
    for (const auto& v : j.at("vars")) {
      variables.push_back(v.get<Variable>());
    }

    std::vector<std::string> stack;
    for (const auto& v : j.at("stack")) {
      stack.push_back(v.get<std::string>());
    }

    // Parse the breakpoints into a copy so a bad one leaves ours untouched.
    auto breakpoints = breakpoints_;
    for (const auto& v : j.at("breakpoints")) {
      breakpoints.UpdateRemote(v);
    }

    state_ = std::move(state);
    variables_ = std::move(variables);
    stack_ = std::move(stack);
    breakpoints_ = std::move(breakpoints);
  } catch (const json::exception&) {
    // TODO(rushfan): Log error.
    return false;
  }

  if (fireEvent) {
    // State does not go into the queue
    message(app_, evBroadcast, cmBroadcastDebugStateChanged, 0);
  }
  return true;
}

bool DebugProtocol::UpdateState() { 
  if (auto state = Get("state")) {
    return UpdateState(state.value());
  }
  return false;
}



bool DebugProtocol::attached() const {
  return attached_;
}

void DebugProtocol::set_attached(bool a) {
  attached_ = a;
  if (!attached_) {
    variables_.clear();
    source_.clear();
    stack_.clear();
    state_.clear();
    // make all breakpoints local
    for (auto& b : breakpoints_.breakpoints) {
      b.published = false;
      b.remote_id = 0;
    }
  }
}

bool DebugProtocol::Attach() {
  if (attached()) {
    return false;
  }
  // Use the current host and port, which may have changed in Settings.
  cli_ = std::make_unique<httplib::Client>(host_, port_);
  if (auto body = Post("attach")) {
    try {
      const json j = json::parse(body.value());
      state_.initial_module = j.at("initial_module").get<std::string>();
    } catch (const json::exception&) {
      return false;
    }
    set_attached(true);
    message(app_, evBroadcast, cmDebugAttached, 0);
    return true;
  }
  return false;
}

bool DebugProtocol::Detach() {
  if (!attached()) {
    return false;
  }
  if (auto body = Post("detach")) {
    set_attached(false);
    message(app_, evBroadcast, cmDebugDetached, 0);
    return true;
  }
  // detach anyway if we got an error here.
  set_attached(false);
  message(app_, evBroadcast, cmDebugDetached, 0);
  return false;
}

bool DebugProtocol::CreateBreakpoint(const std::string& module, const std::string& typ, int line) {
  if (!attached()) {
    return false;
  }

  std::multimap<std::string, std::string> params;
  params.emplace("module", module);
  params.emplace("typ", typ);
  params.emplace("line", std::to_string(line));

  if (auto body = Post("breakpoint", params)) {
    try {
      breakpoints_.UpdateRemote(json::parse(body.value()));
    } catch (const json::exception&) {
      return false;
    }
    return true;
  }
  return false;
}

bool DebugProtocol::DeleteBreakpoint(int id) {
  if (!attached()) {
    return false;
  }
  if (auto state = Delete(fmt::format("breakpoint/{}", id))) {
    return true;
  }
  return false;
}

bool DebugProtocol::StepOver() {
  if (!attached()) {
    return false;
  }
  if (auto state = Post("stepover")) {
    return UpdateState(state.value());
  }
  return UpdateState();
}


bool DebugProtocol::TraceIn() {
  if (!attached()) {
    return false;
  }
  if (auto state = Post("tracein")) {
    return UpdateState(state.value());
  }
  return UpdateState();
}

bool DebugProtocol::Run() {
  if (!attached()) {
    return false;
  }
  if (auto state = Post("run")) {
    return UpdateState(state.value());
  }
  return UpdateState();
}

std::optional<std::string> DebugProtocol::Delete(const std::string& part) {
  const auto uri = fmt::format("/debug/v1/{}", part);
  auto res = cli_->Delete(uri);
  if (res) {
    if (res->status != 200) {
      // TODO(rushfan): Log error.
      return std::nullopt;
    }
    return res->body;
  }
  // Server has gone away, let's detach
  if (res.error() == httplib::Error::Connection) {
    set_attached(false);
    message(app_, evBroadcast, cmDebugDetached, 0);
  }
  return std::nullopt;
}

std::optional<std::string> DebugProtocol::Get(const std::string& part) {
  const auto uri = fmt::format("/debug/v1/{}", part);
  auto res = cli_->Get(uri);
  if (res) {
    if (res->status != 200) {
      // TODO(rushfan): Log error.
      return std::nullopt;
    }
    return res->body;
  }
  // Server has gone away, let's detach
  if (res.error() == httplib::Error::Connection) {
    set_attached(false);
    message(app_, evBroadcast, cmDebugDetached, 0);
  }
  return std::nullopt;
}

std::optional<std::string> DebugProtocol::Post(const std::string &part,
                                               const std::multimap<std::string, std::string> &params) {
  const auto uri = fmt::format("/debug/v1/{}", part);
  httplib::Params hp;
  for (const auto& [k, v] : params) {
    hp.emplace(k, v);
  }
  auto res = cli_->Post(uri, hp);
  if (res) {
    if (res->status != 200) {
      // TODO(rushfan): Log error.
      return std::nullopt;
    }
    return res->body;
  }
  // Server has gone away, let's detach
  if (res.error() == httplib::Error::Connection) {
    set_attached(false);
    message(app_, evBroadcast, cmDebugDetached, 0);
  }
  return std::nullopt;
}

std::optional<std::string> DebugProtocol::Post(const std::string& part) {
  const auto uri = fmt::format("/debug/v1/{}", part);
  auto res = cli_->Post(uri);
  if (res) {
    if (res->status != 200) {
      // TODO(rushfan): Log error.
      return std::nullopt;
    }
    return res->body;
  } 
  // Server has gone away, let's detach
  if (res.error() == httplib::Error::Connection) {
    set_attached(false);
    message(app_, evBroadcast, cmDebugDetached, 0);
  }
  return std::nullopt;
}

// JSON

void to_json(nlohmann::json& j, const Variable& v) {
  j = nlohmann::json{ 
    {"name", v.name}, 
    {"type", v.type}, 
    {"frame", v.frame}, 
    {"value", v.value} };
}

void from_json(const nlohmann::json& j, Variable& v) {
  j.at("name").get_to(v.name);
  j.at("type").get_to(v.type);
  j.at("frame").get_to(v.frame);
  j.at("value").get_to(v.value);
}


// Breakpoints

/*
"breakpoints": [
  {
    "function_name": "",
    "hit_count": 0,
    "id": 2,
    "line": 10,
    "module": "",
    "typ": "line"
  }
],
*/
void Breakpoints::UpdateRemote(const nlohmann::json& b) {
  // Throws nlohmann::json::exception if a field is missing or the wrong type.
  const auto module = b.at("module").get<std::string>();
  const auto line = b.at("line").get<int>();
  const auto typ = b.at("typ").get<std::string>();
  const auto remote_id = b.at("id").get<int>();
  const auto hit_count = b.at("hit_count").get<int>();

  for (auto it = breakpoints.begin(); it != breakpoints.end(); ++it) {
    auto& lb = *it;
    if (lb.remote_id == remote_id) {
      // Have one already on the server
      return;
    }
    else if ((lb.module.empty() || lb.module == module) && lb.line == line && typ == "line") {
      // Matching one on the server without the id.
      // Remove it and add it at the bottom.
      it = breakpoints.erase(it);
      break;
    }
  }

  // We have a new one, add it.
  Breakpoint newb{};
  newb.module =  module;
  newb.line = line;
  newb.published = true;
  newb.remote_id = remote_id;
  newb.typ = "line";
  newb.hit_count = hit_count;
  breakpoints.emplace_back(newb);
}

void Breakpoints::NewLocalLine(const std::string& module, int line) {
  for (auto& lb : breakpoints) {
    if ((lb.module.empty() || lb.module == module) && lb.line == line) {
      // Matching one, not on server.
      // TODO(rushfan): Push this one to the server and update ID
      return;
    }
  }
  Breakpoint newb;
  newb.module = module;
  newb.line = line;
  newb.published = false;
  newb.typ = "line";
  newb.hit_count = 0;
  newb.remote_id = 0;
  breakpoints.emplace_back(newb);

}

void DebugProtocol::NewLineBreakpoint(const std::string& module, int line) {
  if (!attached()) {
    breakpoints_.NewLocalLine(module, line);
    return;
  }

  CreateBreakpoint(module, "line", line);
  // CreateBreakpoint does not broadcast, do it now explicitly.
  message(app_, evBroadcast, cmBroadcastDebugStateChanged, 0);
}

void DebugProtocol::UpdateLocalBreakpoints() {
  std::vector<Breakpoint> toadd;
  for (auto& lb : breakpoints_.breakpoints) {
    if (!lb.published) {
      toadd.push_back(lb);
    }
  }
  for (const auto& b : toadd) {
    CreateBreakpoint(b.module, "line", b.line);
  }
  // Once complete, broadcase the changes to everyone.
  message(app_, evBroadcast, cmBroadcastDebugStateChanged, 0);
}

