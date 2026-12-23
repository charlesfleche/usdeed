// The types of the plugin, used from outside of it: this guards the functions
// that usdeed_base exports. The symbols.txt lists guard the type information:
// libstdc++ compares type names when the addresses differ, so this test cannot.

#include "usdeed/base/action/base.h"
#include "usdeed/base/action/registry.h"
#include "usdeed/base/context/context.h"
#include "usdeed/base/context/state.h"
#include "usdeed/base/context/stateregistry.h"
#include "usdeed/base/panel/base.h"
#include "usdeed/base/panel/type.h"
#include "usdeed/ed.h"

#include <pxr/base/plug/registry.h>
#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/errorMark.h>
#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>

#include <set>

PXR_NAMESPACE_USING_DIRECTIVE

int main() {
  TF_AXIOM(
      !PlugRegistry::GetInstance().RegisterPlugins(ED_CORE_PLUGINFO).empty());
  const TfErrorMark mark;
  ED_NS::Context ctx;

  // GetFactory loads the plugin, and does a dynamic_cast on an object that the
  // plugin made.
  std::set<TfType> panels;
  TfType::Find<ED_NS::PanelBase>().GetAllDerivedTypes(&panels);
  TF_AXIOM(!panels.empty());
  for (const auto &type : panels) {
    auto *factory = type.GetFactory<ED_NS::PanelFactoryBase>();
    TF_AXIOM(factory);
    TF_AXIOM(factory->CreateNewPanel());
  }

  std::set<TfType> states;
  TfType::Find<ED_NS::ContextStateBase>().GetAllDerivedTypes(&states);
  TF_AXIOM(!states.empty());
  for (const auto &type : states) {
    auto *factory = type.GetFactory<ED_NS::ContextStateFactoryBase>();
    TF_AXIOM(factory);
    TF_AXIOM(factory->CreateNewContextState(ctx));
  }

  // The registry is in usdeed_base. An action gets the states of the context in
  // the plugin, with Context::Get.
  std::set<TfType> actions;
  ED_NS::ActionRegistry::GetAllActionTypes(actions);
  TF_AXIOM(!actions.empty());
  for (const auto &type : actions) {
    ED_NS::ActionRegistry::GetInstance().GetAction(type).Execute(ctx);
  }

  TF_AXIOM(mark.IsClean());
  return 0;
}
