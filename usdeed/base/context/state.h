#pragma once

#include "usdeed/ed.h"

ED_NAMESPACE_OPEN_SCOPE

class Context;

class ContextStateBase {
public:
  explicit ContextStateBase(Context &ctx);
  virtual ~ContextStateBase() = default;

protected:
  // The OpenUSD style that the context states of core use: a new name changes
  // the API.
  // NOLINTNEXTLINE(bugprone-reserved-identifier)
  Context &_GetContext();

private:
  ED_DISABLE_COPY_AND_ASSIGN(ContextStateBase);

  Context &_context;
};

ED_NAMESPACE_CLOSE_SCOPE
