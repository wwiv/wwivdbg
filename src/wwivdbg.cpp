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

#include <fstream>
#include "tvision/tv.h"
#include "tvcommon/form.h"
#include "tvcommon/inputline.h"
#include "fmt/format.h"
#include "breakpoints.h"
#include "commands.h"
#include "editor.h"
#include "menu.h"
#include "poller.h"
#include "protocol.h"
#include "source.h"
#include "stack.h"
#include "utils.h"
#include "vars.h"
#include "wwivdbg.h"
#include <memory>
#include <string>
#include <nlohmann/json.hpp>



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

  auto result = poller_->TakeResult();
  if (!result || !debug_->attached()) {
    return;
  }
  if (result->error) {
    // The remote went away or returned an error; treat it as detached.
    debug_->set_attached(false);
    message(this, evBroadcast, cmDebugDetached, 0);
  } else if (debug_->UpdateState(result->body, false)) {
    messageInt(this, evBroadcast, cmBroadcastDebugStateChanged,
      eventDebugStateChangedNoUpdateLocation);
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

TDebuggerApp::TDebuggerApp()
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
  disableCommands(attached_cmds_);

  detached_cmds_ += cmDebugAttach;
  enableCommands(detached_cmds_);

  poller_ = std::make_unique<StatePoller>();
}

using json = nlohmann::json;
static constexpr char SETTINGS_JSON_FILENAME[] = "wwivdbg.json";

void TDebuggerApp::loadSettings() {
  std::ifstream f(SETTINGS_JSON_FILENAME);
  if (!f.is_open()) {
    return;
  }
  try {
    settings_ = json::parse(f).get<Settings>();
  } catch (const json::exception&) {
    // Ignore a damaged settings file and keep the defaults.
    settings_ = Settings{};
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
  // Stop the poller thread before tearing down the protocol.
  poller_.reset();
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
    poller_->Start(debug_->host(), debug_->port());

    enableCommands(attached_cmds_);
    disableCommands(detached_cmds_);
  } break;
  case cmDebugDetached: {
    poller_->Stop();
    enableCommands(detached_cmds_);
    disableCommands(attached_cmds_);
    message(this, evBroadcast, cmBroadcastDebugStateChanged, 0);
  }
  break;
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
  case cmDebugAttach: {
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

int main() {
  TDebuggerApp editorApp;
  editorApp.run();
  editorApp.shutDown();
  return 0;
}

