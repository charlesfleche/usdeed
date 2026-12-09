#pragma once

#include "usdeed/ed.h"

#include <pxr/base/tf/singleton.h>

#include <memory>
#include <vector>

ED_NAMESPACE_OPEN_SCOPE

class PanelBase;
struct Context;

class PanelRegistry {
  PanelRegistry(const PanelRegistry &) = delete;
  PanelRegistry &operator=(const PanelRegistry &) = delete;

public:
  static PanelRegistry &GetInstance();

  void Draw(Context &);

private:
  friend class PXR_NS::TfSingleton<PanelRegistry>;

  PanelRegistry();
  virtual ~PanelRegistry() = default;

  std::vector<std::unique_ptr<PanelBase>> _panels;
};

ED_NAMESPACE_CLOSE_SCOPE
