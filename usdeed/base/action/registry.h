#pragma once

#include "usdeed/base/action/base.h"
#include "usdeed/base/api.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/registryManager.h>
#include <pxr/base/tf/singleton.h>
#include <pxr/base/tf/token.h>
#include <pxr/base/tf/type.h>

#include <concepts>
#include <memory>
#include <pxr/pxr.h>
#include <set>
#include <string>

ED_NAMESPACE_OPEN_SCOPE

class ActionRegistry final {
public:
  [[nodiscard]] ED_BASE_API static ActionRegistry &GetInstance();

  // A new object for one run, or null when `type` is not an action.
  [[nodiscard]] ED_BASE_API static std::unique_ptr<ActionBase>
  CreateAction(const PXR_NS::TfType &type);
  // The same, by the name of the TfType, for a caller that has no class of the
  // action.
  [[nodiscard]] ED_BASE_API static std::unique_ptr<ActionBase>
  CreateAction(const PXR_NS::TfToken &typeName);

  // CanExecute() of the action of `type`, without an object of it. False when
  // `type` is not an action. It loads the plugin of the action.
  [[nodiscard]] ED_BASE_API static bool CanExecute(Context &ctx,
                                                   const PXR_NS::TfType &type);

  ED_BASE_API static void GetAllActionTypes(std::set<PXR_NS::TfType> &types);
  [[nodiscard]] ED_BASE_API static std::string
  GetActionLabel(const PXR_NS::TfType &type);

private:
  ED_DISABLE_COPY_AND_ASSIGN(ActionRegistry);

  ActionRegistry();
  ~ActionRegistry() = default;

  friend class PXR_NS::TfSingleton<ActionRegistry>;
};

class ED_BASE_API ActionFactoryBase : public PXR_NS::TfType::FactoryBase {
public:
  using ActionPtr = std::unique_ptr<ActionBase>;

  [[nodiscard]] virtual ActionPtr CreateNewAction() const = 0;
  [[nodiscard]] virtual bool CanExecute(Context &ctx) const = 0;
};

// What REGISTER_ACTION takes. CanExecute() says if the user can start the
// action from a button, before any parameter is set. The UI calls it at each
// frame: it must be fast, and not edit. It is static, so that no action is made
// for it.
template <typename T>
concept Action = std::derived_from<T, ActionBase> && requires(Context &ctx) {
  { T::CanExecute(ctx) } -> std::same_as<bool>;
};

template <Action T> class ActionFactory final : public ActionFactoryBase {
public:
  [[nodiscard]] ActionPtr CreateNewAction() const override {
    return std::make_unique<T>();
  }
  [[nodiscard]] bool CanExecute(Context &ctx) const override {
    return T::CanExecute(ctx);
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
