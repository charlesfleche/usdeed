#pragma once

#include "usdeed/ed.h"

#include <pxr/base/tf/singleton.h>

#include <memory>

ED_NAMESPACE_OPEN_SCOPE

class Context;

class ContextManager {
  typedef std::unique_ptr<Context> ContextPtr;

  ContextManager(const ContextManager &) = delete;
  ContextManager &operator=(const ContextManager &) = delete;

public:
  static ContextManager &GetInstance();

  Context &GetCurrentContext();
  void SetNextContext(ContextPtr);
  void UpdateCurrentContextIfNeeded();

private:
  friend class PXR_NS::TfSingleton<ContextManager>;

  ContextManager();
  virtual ~ContextManager() = default;

  ContextPtr _current;
  ContextPtr _next;
};

ED_NAMESPACE_CLOSE_SCOPE
