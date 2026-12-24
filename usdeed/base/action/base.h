#pragma once

#include "usdeed/base/api.h"
#include "usdeed/ed.h"

ED_NAMESPACE_OPEN_SCOPE

class Context;

class ED_BASE_API ActionBase {
public:
  ActionBase() = default;
  virtual ~ActionBase() = default;

  virtual void Execute(Context &) = 0;

private:
  ED_DISABLE_COPY_AND_ASSIGN(ActionBase);
};

ED_NAMESPACE_CLOSE_SCOPE
