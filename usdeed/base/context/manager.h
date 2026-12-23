#pragma once

#include "usdeed/base/api.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/singleton.h>
#include <pxr/pxr.h>

#include <memory>

ED_NAMESPACE_OPEN_SCOPE

class Context;

// No destructor: nothing destroys this singleton, and no test can run it.
// NOLINTNEXTLINE(cppcoreguidelines-special-member-functions)
class ContextManager final {
  using ContextPtr = std::unique_ptr<Context>;

public:
  [[nodiscard]] ED_BASE_API static ContextManager &GetInstance();

  [[nodiscard]] ED_BASE_API Context &GetCurrentContext();
  ED_BASE_API void SetNextContext(ContextPtr ctx);
  ED_BASE_API void UpdateCurrentContextIfNeeded();

private:
  friend class PXR_NS::TfSingleton<ContextManager>;

  ED_DISABLE_COPY_AND_ASSIGN(ContextManager);

  ContextManager();

  ContextPtr _current;
  ContextPtr _next;
};

ED_NAMESPACE_CLOSE_SCOPE
