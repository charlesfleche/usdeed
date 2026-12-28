#include "usdeed/core/context/dialog.h"

#include "usdeed/core/context/action.h"
#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/parameter.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/context/context.h>
#include <usdeed/base/context/state.h>
#include <usdeed/base/context/stateregistry.h>

#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>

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
  const auto asked = ActionRegistry::CreateAction(type);
  if (!asked->CanExecute(ctx)) {
    return;
  }
  // Copies: the caller can give the ones of the request.
  const TfType action = type;
  ParameterValues given = values;
  auto &actions = ctx.Get<ActionState>();
  std::vector<Parameter> missing = actions.GetMissingParameters(action, given);
  std::string question = asked->GetQuestion(ctx);
  if (!missing.empty() || !question.empty()) {
    Close();
    _request = Request{.type = action,
                       .label = ActionRegistry::GetActionLabel(action),
                       .question = std::move(question),
                       .missing = std::move(missing),
                       .values = std::move(given),
                       .mode = mode};
    return;
  }
  Start(action, given, mode);
}

void DialogState::Accept() {
  if (!_request) {
    return;
  }
  // A copy: Start() can reset the request.
  const Request request = *_request;
  // Not Run(), which asks again for a value that is still not there: the run
  // fails, and says so.
  Start(request.type, request.values, request.mode);
}

void DialogState::Start(const TfType &type, const ParameterValues &values,
                        DialogMode mode) {
  auto &actions = GetContext().Get<ActionState>();
  // A failure leaves the request, so that the user can correct its values. A
  // refused run also leaves the last run, and its dialog.
  const ActionResult result = actions.Run(type, values);
  if (result == ActionResult::Failed) {
    return;
  }
  _request.reset();
  _run = 0;
  if (result != ActionResult::Success) {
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
