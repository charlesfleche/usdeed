#pragma once

#include "usdeed/base/api.h"
#include "usdeed/ed.h"

ED_NAMESPACE_OPEN_SCOPE

class Context;

// What the user works with directly in the viewport. A context has one active
// tool, or none. A tool is made when it becomes active, and destroyed when it
// stops to be: its members last as long as that.
class ED_BASE_API ToolBase {
public:
  ToolBase() = default;
  // Out of line: all the libraries then use the vtable of usdeed_base.
  virtual ~ToolBase();

  // Once in each frame while the tool is active, inside the ImGui frame: a
  // tool can draw its own window here.
  virtual void Update(Context &ctx) = 0;

private:
  ED_DISABLE_COPY_AND_ASSIGN(ToolBase);
};

ED_NAMESPACE_CLOSE_SCOPE
