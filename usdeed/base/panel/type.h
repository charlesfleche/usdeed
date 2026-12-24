#pragma once

#include "usdeed/base/api.h"
#include "usdeed/base/panel/base.h"
#include "usdeed/ed.h"

#include "pxr/base/tf/registryManager.h"
#include "pxr/base/tf/type.h"
#include <pxr/pxr.h>

#include <concepts>
#include <memory>

ED_NAMESPACE_OPEN_SCOPE

class ED_BASE_API PanelFactoryBase : public PXR_NS::TfType::FactoryBase {
public:
  [[nodiscard]] virtual auto CreateNewPanel() const
      -> std::unique_ptr<PanelBase> = 0;
};

template <std::derived_from<PanelBase> PanelType>
class PanelFactory final : public PanelFactoryBase {
public:
  [[nodiscard]] auto CreateNewPanel() const
      -> std::unique_ptr<PanelBase> override {
    return std::make_unique<PanelType>();
  }
};

ED_NAMESPACE_CLOSE_SCOPE

// NOLINTBEGIN(bugprone-macro-parentheses): a type name in parentheses does not
// compile.
#define REGISTER_PANEL(PanelType)                                              \
  PXR_NAMESPACE_OPEN_SCOPE                                                     \
  TF_REGISTRY_FUNCTION(TfType) {                                               \
    TfType::Define<PanelType, TfType::Bases<ED_NS::PanelBase>>()               \
        .SetFactory<ED_NS::PanelFactory<PanelType>>();                         \
  }                                                                            \
  PXR_NAMESPACE_CLOSE_SCOPE
// NOLINTEND(bugprone-macro-parentheses)
