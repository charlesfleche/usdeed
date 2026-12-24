#pragma once

#include "usdeed/base/api.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/singleton.h>
#include <pxr/pxr.h>

#include <memory>

ED_NAMESPACE_OPEN_SCOPE

class Context;

class ContextManager final {
  using ContextPtr = std::unique_ptr<Context>;

public:
  [[nodiscard]] ED_BASE_API static auto GetInstance() -> ContextManager &;

  [[nodiscard]] ED_BASE_API auto GetCurrentContext() -> Context &;
  ED_BASE_API void SetNextContext(ContextPtr ctx);
  ED_BASE_API void UpdateCurrentContextIfNeeded();

private:
  friend class PXR_NS::TfSingleton<ContextManager>;

  ED_DISABLE_COPY_AND_ASSIGN(ContextManager);

  ContextManager();
  ~ContextManager() = default;

  ContextPtr _current;
  ContextPtr _next;
};

ED_NAMESPACE_CLOSE_SCOPE
