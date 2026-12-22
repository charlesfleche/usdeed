#pragma once

#include "usdeed/ed.h"

#include <pxr/base/tf/singleton.h>

#include <memory>

ED_NAMESPACE_OPEN_SCOPE

class Context;

class ContextManager {
  using ContextPtr = std::unique_ptr<Context>;

public:
  static ContextManager &GetInstance();

  Context &GetCurrentContext();
  void SetNextContext(ContextPtr ctx);
  void UpdateCurrentContextIfNeeded();

private:
  friend class PXR_NS::TfSingleton<ContextManager>;

  ED_DISABLE_COPY_AND_ASSIGN(ContextManager);

  ContextManager();
  ~ContextManager() = default;

  ContextPtr _current;
  ContextPtr _next;
};

ED_NAMESPACE_CLOSE_SCOPE
