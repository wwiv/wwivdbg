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
#define Uses_TFrame
#define Uses_THistory
#define Uses_TIndicator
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

#include "tvision/tv.h"
#include "fmt/format.h"
#include "commands.h"
#include "protocol.h"
#include "source.h"
#include "utils.h"
#include <sstream>
#include <string>


TSourcePane::TSourcePane(const TRect &bounds, TScrollBar *hsb, TScrollBar *vsb,
                         TIndicator *indicator, DebugProtocol *debug)
    : TWCSourceViewer(bounds, hsb, vsb, indicator), debug_(debug) {
  context_menu_enabled = true;
  normalCursor();
}

bool TSourcePane::hilightCurrentLine() {
  return debug_ && debug_->attached();
}


TMenuItem& TSourcePane::initContextMenu(TPoint) {
  return // *new TMenuItem("~C~opy", cmCopy, kbCtrlC, hcNoContext, "Ctrl-C") + newLine() +
    *new TMenuItem("Add ~B~reakpoint", cmBreakpointAdd, kbCtrlB, hcNoContext, "Ctrl-B");
}

TScrollBar *TSourceWindow::standardScrollBar(ushort aOptions) {
  TRect r = getExtent();
  if ((aOptions & sbVertical) != 0) {
    r = TRect(r.b.x - 1, r.a.y + 1, r.b.x, r.b.y - 1);
  } else {
    r = TRect(r.a.x + 18, r.b.y - 1, r.b.x - 2, r.b.y);
  }

  TScrollBar *s = new TScrollBar(r);
  insert(s);
  if ((aOptions & sbHandleKeyboard) != 0) {
    s->options |= ofPostProcess;
  }
  return s;
}

TSourceWindow::TSourceWindow(TRect r, const std::string &title,
                             const std::string initial_module,
                             const std::shared_ptr<DebugProtocol> &debug)
    : TWindowInit(TWindow::initFrame), TWindow(r, title, 0), debug_(debug),
      module_(initial_module), initial_module_(initial_module) {

  hsb = standardScrollBar(sbHorizontal | sbHandleKeyboard);
  vsb = standardScrollBar(sbVertical | sbHandleKeyboard);
  insert(indicator_ = new TIndicator(TRect(2, size.y - 1, 16, size.y)));
  insert(fp = new TSourcePane(getClipRect().grow(-1, -1), hsb, vsb, indicator_, debug.get()));
  UpdateLineColorMap();
  fp->SetText(debug->source());

  if (debug_->attached()) {
    fp->enableCommand(cmBreakpointAdd);
  }
  else {
    fp->disableCommand(cmBreakpointAdd);
  }

}

TSourceWindow ::~TSourceWindow() = default;

// Only handle broadcast events in here for now.
void TSourceWindow::handleEvent(TEvent &event) {
  if (event.what == evKeyDown && event.keyDown.keyCode == kbCtrlB) {
    // Ctrl-B adds a breakpoint from the keyboard too, not only from the
    // right-click menu.
    if (debug_->attached()) {
      event.what = evCommand;
      event.message.command = cmBreakpointAdd;
      event.message.infoPtr = nullptr;
    } else {
      clearEvent(event);
      return;
    }
  }
  if (event.what != evBroadcast && event.what != evCommand) {
    TWindow::handleEvent(event);
    return;
  }
  switch (event.message.command) {
  case cmFindWindow: {
    if (event.message.infoInt == cmViewSource) {
      clearEvent(event);
      return;
    }
  } break;
  case cmBreakpointAdd: {
    const auto line = fp->currentLine();
    debug_->CreateBreakpoint(module_, "line", line);
    UpdateLineColorMap();
    fp->draw();
    clearEvent(event);
    message(TProgram::deskTop, evBroadcast, cmBreakpointsChanged, 0);
    return;
  } break;
  case cmDebugSourceChanged:
    if (!debug_->source_module().empty()) {
      module_ = debug_->source_module();
    }
    fp->SetText(debug_->source());
    UpdateTitle();
    UpdateLineColorMap();
    fp->draw();
    clearEvent(event);
    return;
  case cmBroadcastDebugStateChanged: {
    const auto s = debug_->state();
    if (debug_->attached() && !s.module.empty() && !SameModule(s.module, debug_->source_module())) {
      // The script moved into another file (an IMPORTed one, or back out of
      // one): show that file's source before moving to the location.
      if (debug_->UpdateSource(s.module, false)) {
        fp->SetText(debug_->source());
      }
      module_ = s.module;
      fp->SetSelectedPosition(s.pos, s.row, s.col);
    } else if (event.message.infoInt != eventDebugStateChangedNoUpdateLocation) {
      fp->SetSelectedPosition(s.pos, s.row, s.col);
    }
    if (!s.module.empty()) {
      module_ = s.module;
    }
    UpdateTitle();
    UpdateLineColorMap();
    fp->draw();
    if (debug_->attached()) {
      enableCommand(cmBreakpointAdd);
    }
    else {
      disableCommand(cmBreakpointAdd);
    }
    // DO NOT CLEAR event
  } break;
  }
  TWindow::handleEvent(event);
}

void TSourceWindow::SetText(const std::vector<std::string> &text) {
  fp->SetText(text);
}

void TSourceWindow::SetText(const std::string &text) {
  fp->SetText(text);
}

void TSourceWindow::setState(ushort state, Boolean enable) {
  TWindow::setState(state, enable);
  if (frame == nullptr) {
    // Was getting a random crash on closing the window because of getting
    // called here to make these not visible while shutting down the view.
    return;
  }
  switch (state) {
  case sfActive:
    if (hsb != 0)
      hsb->setState(sfVisible, enable);
    if (vsb != 0)
      vsb->setState(sfVisible, enable);
    if (indicator_) {
      indicator_->setState(sfVisible, enable);
    }
    //updateCommands();
    break;

  case sfExposed:
    //if (enable == True)
    //  unlock();
    break;
  }
}

void TSourceWindow::UpdateLineColorMap() {
  std::map<int, int> m;
  for (const auto& b : debug_->breakpoints().breakpoints) {
    // A breakpoint without a module is in whichever module is shown.
    if (b.module.empty() || module_.empty() || SameModule(b.module, module_)) {
      m[b.line] = 12; // breakpoint
    }
  }
  fp->setLineColorMap(m);
}

void TSourceWindow::UpdateTitle() {
  const auto s = debug_->state();
  auto t = fmt::format("Module: '{}'", module_);
  if (debug_->attached() && !s.status.empty()) {
    t += fmt::format(" [{}]", s.status);
  }
  if (title && t == title) {
    return;
  }
  delete[] const_cast<char*>(title);
  title = newStr(t.c_str());
  if (frame) {
    frame->drawView();
  }
}

