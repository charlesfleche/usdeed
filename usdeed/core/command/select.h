#pragma once

#include <usdeed/base/command/base.h>

#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usd/stage.h>

ED_NAMESPACE_OPEN_SCOPE

class SelectCommand : public CommandBase {

public:
  enum class Action { Select, Deselect };

  void SetPrim(const PXR_NS::UsdPrim &);
  void SetAction(Action);

protected:
  virtual void _Do(Context &) override;
  virtual void _Undo(Context &) override;

private:
  PXR_NS::UsdStageWeakPtr _stage;
  PXR_NS::SdfPath _path;
  Action _action = Action::Select;
};

ED_NAMESPACE_CLOSE_SCOPE
