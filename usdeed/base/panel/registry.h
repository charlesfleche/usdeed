#pragma once

#include "usdeed/base/api.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/singleton.h>
#include <pxr/pxr.h>

#include <memory>
#include <vector>

ED_NAMESPACE_OPEN_SCOPE

class PanelBase;
class Context;

// No destructor: nothing destroys this singleton, and no test can run it.
// NOLINTNEXTLINE(cppcoreguidelines-special-member-functions)
class PanelRegistry final {
public:
  [[nodiscard]] ED_BASE_API static PanelRegistry &GetInstance();

  ED_BASE_API void Draw(Context &ctx);

private:
  friend class PXR_NS::TfSingleton<PanelRegistry>;

  ED_DISABLE_COPY_AND_ASSIGN(PanelRegistry);

  PanelRegistry();

  std::vector<std::unique_ptr<PanelBase>> _panels;
};

ED_NAMESPACE_CLOSE_SCOPE
