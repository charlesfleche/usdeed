#pragma once

#include "usdeed/ed.h"

ED_NAMESPACE_OPEN_SCOPE

class Context;

class PanelBase {
public:
  virtual ~PanelBase() = default;

  virtual void Draw(Context &) = 0;
};

ED_NAMESPACE_CLOSE_SCOPE
