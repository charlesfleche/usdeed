#pragma once

#include "usdeed/base/api.h"
#include "usdeed/ed.h"

ED_NAMESPACE_OPEN_SCOPE

class Context;

class ED_BASE_API PanelBase {
public:
  PanelBase() = default;
  virtual ~PanelBase() = default;

  virtual void Draw(Context &) = 0;

private:
  ED_DISABLE_COPY_AND_ASSIGN(PanelBase);
};

ED_NAMESPACE_CLOSE_SCOPE
