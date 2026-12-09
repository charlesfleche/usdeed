#include "usdeed/core/context/selection.h"
#include "usdeed/core/context/stage.h"

#include <usdeed/base/command/registry.h>
#include <usdeed/base/context/context.h>

#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/sdf/path.h>

#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

class ActivateCommand : public CommandBase {
public:
  enum class Action { Activate = 0, Deactivate = 1, Toggle = 2 };

  ActivateCommand();

protected:
  virtual void _Do(Context &) override;
  virtual void _Undo(Context &) override;

  // TODO: void SetPaths(const SdfPathSet&);
  // TODO: void SetAction(Action);

private:
  typedef std::tuple<const SdfPath, bool, bool> Item;
  std::vector<Item> _paths_and_active;
  Action _action = Action::Toggle;
};

ActivateCommand::ActivateCommand() : CommandBase() {}

void ActivateCommand::_Do(Context &ctx) {
  auto &paths = ctx.Get<SelectionState>().GetIncludedPathSet();
  if (paths.empty()) {
    SetObsolete(true);
    return;
  }

  SetText(std::format("Activate [{}] {} prims", static_cast<int>(_action),
                      _paths_and_active.size()));

  auto layer = GetEditTargetLayer(ctx);
  TF_AXIOM(layer);

  _paths_and_active.clear();
  _paths_and_active.reserve(paths.size());

  SdfChangeBlock block;

  for (const auto &path : paths) {
    auto prim = layer->GetPrimAtPath(path);
    TF_AXIOM(prim);

    bool val = false;
    switch (_action) {
    case Action::Activate:
      val = true;
      break;
    case Action::Deactivate:
      val = false;
      break;
    case Action::Toggle:
      val = !prim->GetActive();
    }

    prim->SetActive(val);
    _paths_and_active.push_back(std::make_tuple(path, prim->HasActive(), val));
  }
}

void ActivateCommand::_Undo(Context &ctx) {
  TF_AXIOM(_paths_and_active.size() > 0);

  auto layer = GetEditTargetLayer(ctx);
  TF_AXIOM(layer);

  SdfChangeBlock block;

  for (const auto &[path, is_authored, active] : _paths_and_active) {
    auto prim = layer->GetPrimAtPath(path);
    TF_AXIOM(prim);

    is_authored ? prim->SetActive(!active) : prim->ClearActive();
  }
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_COMMAND(ED_NS::ActivateCommand)
