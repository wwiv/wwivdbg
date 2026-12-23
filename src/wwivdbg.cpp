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

#define Uses_MsgBox
#define Uses_TApplication
#define Uses_TButton
#define Uses_TChDirDialog
#define Uses_TCheckBoxes
#define Uses_TDeskTop
#define Uses_TDialog
#define Uses_TEditor
#define Uses_TEditWindow
#define Uses_TFileDialog
#define Uses_TFileEditor
#define Uses_THistory
#define Uses_TInputLine
#define Uses_TKeys
#define Uses_TLabel
#define Uses_TMenuBar
#define Uses_TMenuItem
#define Uses_TObject
#define Uses_TPoint
#define Uses_TProgram
#define Uses_TRect
#define Uses_TSItem
#define Uses_TStatusDef
#define Uses_TStatusItem
#define Uses_TStatusLine
#define Uses_TSubMenu

#include <chrono>
#include <fstream>
#include "tvision/tv.h"
#include "tvcommon/form.h"
#include "tvcommon/inputline.h"
#include "fmt/format.h"
#include "breakpoints.h"
#include "commands.h"
#include "editor.h"
#include "menu.h"
#include "protocol.h"
#include "source.h"
#include "stack.h"
#include "utils.h"
#include "vars.h"
#include "wwivdbg.h"
#include <memory>
#include <string>
#include <thread>
#include <nlohmann/json.hpp>

using namespace std::chrono;


void to_json(nlohmann::json& j, const Settings& p) {
  j = nlohmann::json{
    {"host", p.host},
    {"port", p.port} };
}

void from_json(const nlohmann::json& j, Settings& p) {
  j.at("host").get_to(p.host);
  j.at("port").get_to(p.port);
}


TMenuBar *TDebuggerApp::initMenuBar(TRect r) { 
  return CreateMenuBar(r); 
}

TStatusLine *TDebuggerApp::initStatusLine(TRect r) {
  return CreateStatusLine(r);
}

void TDebuggerApp::outOfMemory() {
  messageBox("Not enough memory for this operation.", mfError | mfOKButton);
}

void TDebuggerApp::getEvent(TEvent& event) {

  TApplication::getEvent(event);
  if (event.what == evBroadcast && event.message.command == cmDebugAttached) {
#ifdef _WIN32
    OutputDebugString("cmDebugAttached");
#endif
  }
}

void TDebuggerApp::idle() { 
  TApplication::idle(); 

  bool update = false;
  bool error = false;
  {
    std::lock_guard lock(idle_mu_);
    update = need_update_message_;
    error = async_update_remote_error_;
    need_update_message_ = false;
    async_update_remote_error_ = false;
  }
  bool moved = false;
  {
    std::lock_guard lock(idle_mu_);
    moved = need_location_update_;
    need_location_update_ = false;
  }
  if (error) {
    // handle remote detaching.
    message(this, evBroadcast, cmDebugDetached, 0);
  } else if (update) {
    // handle updates if no errors. Only move the cursor when the script
    // moved (such as stopping at a breakpoint after Run), so that polling
    // doesn't take the cursor away from where the user put it.
    messageInt(this, evBroadcast, cmBroadcastDebugStateChanged,
               moved ? eventDebugStateChangedNormal : eventDebugStateChangedNoUpdateLocation);
  }
}



TEditWindow *TDebuggerApp::openEditor(const std::string& fileName, Boolean visible) {
  TRect r = deskTop->getExtent();
  if (auto *p = ValidView(this, new TEditWindow(r, fileName, wnNoNumber))) {
    if (!visible) {
      p->show();
    }
    deskTop->insert(p);
    return p;
  }
  return nullptr;
}

TStackWindow *TDebuggerApp::findStackWindow() {
  ptrdiff_t cmd = cmViewStack;
  if (auto *o = message(deskTop, evBroadcast, cmFindWindow,
                        reinterpret_cast<void *>(cmd))) {
    auto *window = reinterpret_cast<TStackWindow *>(o);
    window->select();
    return window;
  } 
  //openStackWindow
  TRect r = deskTop->getExtent();
  // Move down 70%
  r.a.y = (r.b.y * .7);
  auto *window = new TStackWindow(r, debug_);
  deskTop->insert(window);
  return window;
}

TSourceWindow* TDebuggerApp::findSourceWindow() {
  ptrdiff_t cmd = cmViewSource;
  if (auto *o = message(deskTop, evBroadcast, cmFindWindow,
                        reinterpret_cast<void *>(cmd))) {
    auto *window = reinterpret_cast<TSourceWindow *>(o);
    window->select();
    return window;
  }
  
  // openSourceWindow(
  TRect r = deskTop->getExtent();
  // cap botton at 70%
  r.b.y = r.b.y * .7;
  const auto title = fmt::format("Module: '{}'", debug_->state().initial_module);
  auto *window = new TSourceWindow(r, title, debug_->state().initial_module, debug_);
  deskTop->insert(window);
  return window;
}

TVarsWindow* TDebuggerApp::findVarsWindow() {
  ptrdiff_t cmd = cmViewVars;
  if (auto* o = message(deskTop, evBroadcast, cmFindWindow,
    reinterpret_cast<void*>(cmd))) {
    auto* window = reinterpret_cast<TVarsWindow*>(o);
    window->select();
    return window;
  }

  TRect r = deskTop->getExtent();
  // Move down 70% 
  r.a.y = (r.b.y * 0.7);
  auto* window = new TVarsWindow(r, debug_);
  deskTop->insert(window);
  return window;
}

TBreakpointsWindow *TDebuggerApp::findBreakpointsWindow() {
  ptrdiff_t cmd = cmViewBreakpoints;
  if (auto *o = message(deskTop, evBroadcast, cmFindWindow,
                        reinterpret_cast<void *>(cmd))) {
    auto *window = reinterpret_cast<TBreakpointsWindow *>(o);
    window->select();
    return window;
  }

  // create breakpoints window
  TRect r = deskTop->getExtent();
  // Move down 70%
  r.a.y = (r.b.y * .7);
  auto *window = new TBreakpointsWindow(r, debug_);
  deskTop->insert(window);
  return window;
}

TDebuggerApp::TDebuggerApp(int argc, char **argv)
    : TProgInit(TDebuggerApp::initStatusLine, TDebuggerApp::initMenuBar,
                TDebuggerApp::initDeskTop),
      TApplication() {
  loadSettings();
  UpdateInitialEditorCommandState(this);
  cascade();

  debug_ = std::make_shared<DebugProtocol>(this, deskTop, settings_.host, settings_.port);
  disableCommand(cmDebugDetach);
  attached_cmds_ += cmDebugDetach;
  attached_cmds_ += cmDebugRun;
  attached_cmds_ += cmDebugStepOver;
  attached_cmds_ += cmDebugTraceIn;
  attached_cmds_ += cmDebugStop;
  disableCommands(attached_cmds_);

  detached_cmds_ += cmDebugAttach;
  enableCommands(detached_cmds_);

  last_state_update = std::chrono::steady_clock::now();
  idle_thread = std::thread([this] {
  auto last_poll = steady_clock::now() - hours(1);
  while (true) {
    {
      std::lock_guard lock(idle_mu_);
      if (async_thread_need_to_exit_) {
        return;
      }
    }
    // Poll often while the script runs, so stopping at a breakpoint shows
    // up quickly, and slowly otherwise.
    const auto before = debug_->state();
    const auto interval = before.running() ? milliseconds(500) : milliseconds(5000);
    if (debug_->attached() && steady_clock::now() - last_poll >= interval) {
      last_poll = steady_clock::now();
      auto s = debug_->GetState();
      if (!s.second) {
        // No error, update the state.
        debug_->UpdateState(s.first, false);
        const auto after = debug_->state();
        const auto moved = before.module != after.module || before.row != after.row ||
                           before.col != after.col;
        std::lock_guard lock(idle_mu_);
        need_update_message_ = true;
        need_location_update_ = need_location_update_ || moved;
      }
      else if (s.second) {
        std::lock_guard lock(idle_mu_);
        async_update_remote_error_ = true;
      }
    }
    std::this_thread::sleep_for(milliseconds(100));
  }
  });

}

using json = nlohmann::json;
static constexpr char SETTINGS_JSON_FILENAME[] = "wwivdbg.json";

void TDebuggerApp::loadSettings() {
  std::ifstream f(SETTINGS_JSON_FILENAME);
  if (f.is_open()) {
    json data = json::parse(f);
    settings_ = data.get<Settings>();
  }
}

void TDebuggerApp::saveSettings() {
  std::ofstream f(SETTINGS_JSON_FILENAME);
  if (f.is_open()) {
    json data = settings_;
    f << std::setw(4) << data << std::endl;
  }
}

TDebuggerApp::~TDebuggerApp() { 
  {
    std::lock_guard lock(idle_mu_);
    async_thread_need_to_exit_ = true;
  }
  idle_thread.join();
  debug_.reset(); 
}

void TDebuggerApp::fileOpen() {
  char fileName[MAXPATH];
  strcpy(fileName, "*.*");

  if (execDialog(
          new TFileDialog("*.*", "Open file", "~N~ame", fdOpenButton, 100),
          fileName) != cmCancel) {
    openEditor(fileName, True);
  }
}

void TDebuggerApp::fileNew() { openEditor("", True); }

void TDebuggerApp::changeDir() { execDialog(new TChDirDialog(cdNormal, 0), 0); }

void TDebuggerApp::handleEvent(TEvent &event) {
  TApplication::handleEvent(event);
  switch (event.what) { 
  case evCommand:
    handleCommand(event);
    break;
  case evBroadcast:
    handleBroadcast(event);
    break;
  }
}
void TDebuggerApp::handleBroadcast(TEvent &event) {
  switch (event.message.command) { 
  case cmDebugAttached: {
    // Ensure the source window is open
    findSourceWindow();
    debug_->UpdateSource();
    debug_->UpdateLocalBreakpoints();

    enableCommands(attached_cmds_);
    disableCommands(detached_cmds_);
  } break;
  case cmDebugDetached: {
    enableCommands(detached_cmds_);
    disableCommands(attached_cmds_);
    message(this, evBroadcast, cmBroadcastDebugStateChanged, 0);
  }
  break;
  case cmBroadcastDebugStateChanged: {
    // Once the script has finished there's nothing left to run or step;
    // only Detach stays on.
    if (debug_->attached()) {
      TCommandSet running;
      running += cmDebugRun;
      running += cmDebugStepOver;
      running += cmDebugTraceIn;
      running += cmDebugStop;
      if (debug_->state().finished()) {
        disableCommands(running);
      } else {
        enableCommands(running);
      }
    }
    // Other views need this too.
    return;
  }
  default:
    return;
  }
  clearEvent(event);
}

void TDebuggerApp::handleCommand(TEvent &event) {
  switch (event.message.command) {
  case cmOpen:
    fileOpen();
    break;
  case cmNew:
    fileNew();
    break;
  case cmChangeDrct:
    changeDir();
    break;
  case cmViewStack: {
    findStackWindow();
  } break;
  case cmViewBreakpoints: {
    findBreakpointsWindow();
  } break;
  case cmViewSource: {
    findSourceWindow();
  } break;
  case cmViewVars: {
    findVarsWindow();
  } break;
  case cmDebugRun:
    if (!debug_->Run()) {
      messageBox("Error response from Run Command", mfOKButton | mfError);
    }
    break;
  case cmDebugTraceIn:
    if (!debug_->TraceIn()) {
      messageBox("Error response from TraceIn", mfOKButton | mfError);
    }
    break;
  case cmDebugStepOver:
    if (!debug_->StepOver()) {
      messageBox("Error response from StepOver", mfOKButton | mfError);
    }
    break;
  case cmDebugStop:
    if (!debug_->Stop()) {
      messageBox("Error response from Stop", mfOKButton | mfError);
    }
    break;
  case cmDebugAttach: {
    {
      std::lock_guard lock(idle_mu_);
      async_update_remote_error_ = false;
      need_update_message_ = false;
    }
    if (!debug_->Attach()) {
      messageBox("Error attaching to BBS.", mfOKButton | mfError);
    }
  } break;
  case cmDebugDetach: {
    if (!debug_->Detach()) {
      messageBox("Error detaching to BBS.", mfOKButton | mfError);
    }
  } break;
  case cmHelpAbout:
    ShowAboutBox();
    break;
  case cmSettings: {
    if (SettingsDialog()) {
      debug_->setHost(settings_.host);
      debug_->setPort(settings_.port);
    }
  } break;
  case cmHelpFoo: {
    auto *s = findSourceWindow();
    s->SetText("this\nis\na\ntest\n\nHello\nWorld\nthis\nis\na\ntest\n\nHello\n"
               "World\nthis\nis\na\ntest\n\nHello\nWorld\nthis\nis\na\ntest\n\n"
               "Hello\nWorld\n\n");
  } break;
  case cmHelpNewBpDialog: {
    Breakpoint b;
    b.module = "FooModule";
    b.line = 1222;
    b.published = true;
    b.remote_id = 2112;
    b.hit_count = 11;
    showInfoDialog(b);
    clearEvent(event);

  } break;
  default:
    return;
  }
  clearEvent(event);
}

void TDebuggerApp::eventError(TEvent &event) {
  if (event.what == evBroadcast && event.message.command >= 100) {
    auto text = fmt::format("Event Error: cmd:{} data:{}\n",
                            event.message.command, event.message.infoLong);
#ifdef _WIN32
    OutputDebugString(text.c_str());
#endif
  }
}

bool TDebuggerApp::valid(ushort cmd) { 
  if (cmd == cmQuit && debug_->attached()) {
    debug_->Detach();
  }
  return TApplication::valid(cmd); 
}



void TDebuggerApp::ShowAboutBox() {
  TDialog *aboutBox = new TDialog(TRect(0, 0, 59, 11), "About");
  aboutBox->insert(new TStaticText(TRect(9, 2, 50, 7),
                                   "\003WWIVbasic Debugger\n\n"
                                   "\003Copyright (c) 2023\n\n"
                                   "\003WWIV Software Services"));

  aboutBox->insert(new TButton(TRect(24, 8, 35, 10), " OK", cmOK, bfDefault));
  aboutBox->options |= ofCentered;

  executeDialog(aboutBox);
}

bool TDebuggerApp::SettingsDialog() {
  TFormColumn c(8, 30, TFormColumn::LabelPosition::left);
  c.add("Host:", new TFormInputLine(&settings_.host, 80));
  c.add("Port:", new TFormNumberInputLine(&settings_.port));
  TForm form(&c);
  form.addOKButton();
  if (auto o = form.createDialog("Settings")) {
    if (execDialog(o.value()) == cmOK) {
      saveSettings();
      return true;
    }
  }
  return false;
}

int main(int argc, char **argv) {
  TDebuggerApp editorApp(argc, argv);
  editorApp.run();
  editorApp.shutDown();
  return 0;
}

