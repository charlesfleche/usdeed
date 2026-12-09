#include "usdeed/core/command/select.h"

#include "usdeed/core/context/selection.h"

#include <usdeed/base/command/registry.h>
#include <usdeed/base/context/context.h>

#include <pxr/base/tf/diagnostic.h>
#include <pxr/base/tf/token.h>
#include <pxr/usd/sdf/path.h>

#include <format>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

void SelectCommand::_Do(Context &ctx) {
  if (_path.IsEmpty()) {
    SetObsolete(true);
    return;
  }

  SetText(std::format("{}: {}",
                      _action == Action::Select ? "Select" : "Deselect",
                      _path.GetString()));

  auto &sel = ctx.Get<SelectionState>();

  switch (_action) {
  case Action::Select:
    sel._AddTarget(_path);
    break;
  case Action::Deselect:
    sel._RemoveTarget(_path);
    break;
  default:
    break;
  }
}

void SelectCommand::_Undo(Context &ctx) {
  TF_AXIOM(!_path.IsEmpty());

  auto &sel = ctx.Get<SelectionState>();

  switch (_action) {
  case Action::Select:
    sel._RemoveTarget(_path);
    break;
  case Action::Deselect:
    sel._AddTarget(_path);
    break;
  default:
    break;
  }
}

void SelectCommand::SetPrim(const UsdPrim &prim) { _path = prim.GetPath(); }

void SelectCommand::SetAction(Action action) { _action = action; }

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_COMMAND(ED_NS::SelectCommand)
