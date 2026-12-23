#pragma once

#include "usdeed/base/action/base.h"
#include "usdeed/base/api.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/registryManager.h>
#include <pxr/base/tf/singleton.h>
#include <pxr/base/tf/type.h>

#include <concepts>
#include <map>
#include <memory>
#include <pxr/pxr.h>
#include <set>
#include <string>

ED_NAMESPACE_OPEN_SCOPE

// No destructor: nothing destroys this singleton, and no test can run it.
// NOLINTNEXTLINE(cppcoreguidelines-special-member-functions)
class ActionRegistry final {
public:
  [[nodiscard]] ED_BASE_API static ActionRegistry &GetInstance();

  [[nodiscard]] ED_BASE_API ActionBase &GetAction(const PXR_NS::TfType &type);

  ED_BASE_API static void GetAllActionTypes(std::set<PXR_NS::TfType> &types);
  [[nodiscard]] ED_BASE_API static std::string
  GetActionLabel(const PXR_NS::TfType &type);

private:
  ED_DISABLE_COPY_AND_ASSIGN(ActionRegistry);

  ActionRegistry();

  std::map<PXR_NS::TfType, std::unique_ptr<ActionBase>> _actions;

  friend class PXR_NS::TfSingleton<ActionRegistry>;
};

class ED_BASE_API ActionFactoryBase : public PXR_NS::TfType::FactoryBase {
public:
  using ActionPtr = std::unique_ptr<ActionBase>;

  [[nodiscard]] virtual ActionPtr CreateNewAction() const = 0;
};

template <std::derived_from<ActionBase> T>
class ActionFactory final : public ActionFactoryBase {
public:
  [[nodiscard]] ActionPtr CreateNewAction() const override {
    return std::make_unique<T>();
  }
};

ED_NAMESPACE_CLOSE_SCOPE

// NOLINTBEGIN(bugprone-macro-parentheses): a type name in parentheses does not
// compile.
#define REGISTER_ACTION(ActionType)                                            \
  PXR_NAMESPACE_OPEN_SCOPE                                                     \
                                                                               \
  TF_REGISTRY_FUNCTION(TfType) {                                               \
    TfType::Define<ActionType, TfType::Bases<ED_NS::ActionBase>>()             \
        .SetFactory<ED_NS::ActionFactory<ActionType>>();                       \
  }                                                                            \
  PXR_NAMESPACE_CLOSE_SCOPE
// NOLINTEND(bugprone-macro-parentheses)
