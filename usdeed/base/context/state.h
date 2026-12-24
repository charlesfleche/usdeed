#pragma once

#include "usdeed/base/api.h"
#include "usdeed/ed.h"

ED_NAMESPACE_OPEN_SCOPE

class Context;

class ED_BASE_API ContextStateBase {
public:
  explicit ContextStateBase(Context &ctx);
  virtual ~ContextStateBase() = default;

protected:
  [[nodiscard]] auto GetContext() -> Context &;

private:
  ED_DISABLE_COPY_AND_ASSIGN(ContextStateBase);

  Context &_context;
};

ED_NAMESPACE_CLOSE_SCOPE
