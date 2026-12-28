// The types of the plugin, used from outside of it: this guards the functions
// that usdeed_base exports. The symbols.txt lists guard the type information:
// libstdc++ compares type names when the addresses differ, so this test cannot.

#include "usdeed/base/action/base.h"
#include "usdeed/base/action/parameter.h"
#include "usdeed/base/action/registry.h"
#include "usdeed/base/context/context.h"
#include "usdeed/base/context/state.h"
#include "usdeed/base/context/stateregistry.h"
#include "usdeed/base/panel/base.h"
#include "usdeed/base/panel/type.h"
#include "usdeed/ed.h"

#include <pxr/base/plug/registry.h>
#include <pxr/base/tf/callContext.h>
#include <pxr/base/tf/diagnostic.h>
#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/diagnosticMgr.h>
#include <pxr/base/tf/error.h>
#include <pxr/base/tf/errorMark.h>
#include <pxr/base/tf/status.h>
#include <pxr/base/tf/type.h>
#include <pxr/base/tf/warning.h>
#include <pxr/pxr.h>

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <set>
#include <sstream>
#include <streambuf>
#include <string>
#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE

namespace {

// A fatal error aborts, and then the process writes no coverage. This delegate
// comes after the one of the Diagnostic panel: it exits, with a success if that
// one printed the error.
class ExitOnFatalError final : public TfDiagnosticMgr::Delegate {
public:
  ExitOnFatalError() : _cerr(std::cerr.rdbuf(_log.rdbuf())) {}

  void IssueError(const TfError & /*error*/) override {}
  void IssueStatus(const TfStatus & /*status*/) override {}
  void IssueWarning(const TfWarning & /*warning*/) override {}
  void IssueFatalError(const TfCallContext & /*context*/,
                       const std::string & /*msg*/) override {
    std::cerr.rdbuf(_cerr);
    const bool printed =
        _log.str().find("Fatal: a fatal error of testPlugin") !=
        std::string::npos;
    // The test has one thread.
    // NOLINTNEXTLINE(concurrency-mt-unsafe)
    exit(printed ? EXIT_SUCCESS : EXIT_FAILURE);
  }

private:
  std::ostringstream _log;
  std::streambuf *_cerr;
};

} // namespace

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
  // Kept for the fatal error at the end, which the Diagnostic panel prints.
  std::vector<std::unique_ptr<ED_NS::PanelBase>> alive;
  alive.reserve(panels.size());
  for (const auto &type : panels) {
    auto *factory = type.GetFactory<ED_NS::PanelFactoryBase>();
    TF_AXIOM(factory);
    // One panel that is destroyed, and one that stays.
    TF_AXIOM(factory->CreateNewPanel());
    alive.push_back(factory->CreateNewPanel());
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
    const auto action = ED_NS::ActionRegistry::CreateAction(type);
    ED_NS::Parameters params;
    const auto parameters = action->GetParameters();
    for (const auto &parameter : parameters) {
      if (parameter.requirement == ED_NS::Requirement::Optional) {
        params.Set(parameter.name, parameter.value);
      }
    }
    action->Prepare(ctx, params);
    // An action whose required value only the user has cannot run here.
    if (std::ranges::all_of(parameters, [&](const auto &parameter) {
          return params.Has(parameter.name);
        })) {
      TF_AXIOM(action->Execute(ctx, params) == ED_NS::ActionResult::Success);
    }
  }

  TF_AXIOM(mark.IsClean());

  // Last: it ends the test.
  ExitOnFatalError exitOnFatalError;
  TfDiagnosticMgr::GetInstance().AddDelegate(&exitOnFatalError);
  TF_FATAL_ERROR("a fatal error of testPlugin");
}
