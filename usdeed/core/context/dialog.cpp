#include "usdeed/core/context/dialog.h"

#include "usdeed/core/context/action.h"
#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/parameter.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/context/context.h>
#include <usdeed/base/context/state.h>
#include <usdeed/base/context/stateregistry.h>

#include <pxr/base/tf/token.h>
#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>

#include <memory>
#include <string>
#include <utility>
#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

DialogState::DialogState(Context &ctx) : ContextStateBase(ctx) {}

void DialogState::Run(const TfType &type, const ParameterValues &values,
                      DialogMode mode) {
  Context &ctx = GetContext();
  // Not the free function: a click may load the plugin of the action.
  if (!ActionRegistry::CanExecute(ctx, type)) {
    return;
  }
  auto action = ActionRegistry::CreateAction(type);
  for (const auto &[name, value] : values) {
    // It reports a wrong one itself. The last run goes on.
    if (!action->SetParameter(name, value)) {
      return;
    }
  }
  std::vector<TfToken> missing;
  for (const Parameter &parameter : action->GetParameters()) {
    if (action->NeedsValue(ctx, parameter)) {
      missing.push_back(parameter.GetName());
    }
  }
  std::string question = action->GetQuestion(ctx);
  if (!missing.empty() || !question.empty()) {
    Close();
    _request = Request{.type = type,
                       .label = ActionRegistry::GetActionLabel(type),
                       .question = std::move(question),
                       .missing = std::move(missing),
                       .action = std::move(action),
                       .mode = mode};
    return;
  }
  Start(std::move(action), mode);
}

void DialogState::Accept() {
  if (!_request) {
    return;
  }
  // Run() takes the action: it gets a copy, and the request keeps its values
  // for a next try.
  auto action = ActionRegistry::CreateAction(_request->type);
  for (const Parameter &parameter : _request->action->GetParameters()) {
    action->SetParameter(parameter.GetName(), parameter.GetValue());
  }
  // Not Run(), which asks again for a value that is still not there: the run
  // fails, and says so.
  Start(std::move(action), _request->mode);
}

void DialogState::Start(std::unique_ptr<ActionBase> action, DialogMode mode) {
  auto &actions = GetContext().Get<ActionState>();
  // A failure leaves the request, so that the user can correct its values.
  const ActionResult result = actions.Run(std::move(action));
  if (result == ActionStatus::Failed) {
    return;
  }
  _request.reset();
  _run = 0;
  if (result != ActionStatus::Success) {
    return;
  }
  const ActionState::RunInfo *run = actions.GetLastRun();
  if (mode == DialogMode::Open && run != nullptr) {
    _run = run->number;
  }
}

DialogState::Request *DialogState::GetRequest() {
  return _request ? &*_request : nullptr;
}

const ActionState::RunInfo *DialogState::GetRun() {
  const ActionState::RunInfo *run =
      GetContext().Get<ActionState>().GetLastRun();
  return run != nullptr && run->number == _run ? run : nullptr;
}

void DialogState::Close() {
  _request.reset();
  _run = 0;
  GetContext().Get<ActionState>().EndRun();
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_CONTEXT_STATE(ED_NS::DialogState)
