#include "usdeed/core/context/tool.h"

#include "usdeed/core/context/viewport.h"
#include "usdeed/ed.h"
#include <usdeed/base/context/context.h>
#include <usdeed/base/context/state.h>
#include <usdeed/base/context/stateregistry.h>
#include <usdeed/base/tool/base.h>
#include <usdeed/base/tool/registry.h>

#include <pxr/base/tf/token.h>
#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>

#include <memory>
#include <utility>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

ToolState::ToolState(Context &ctx) : ContextStateBase(ctx) {}

bool ToolState::SetActive(const TfToken &typeName) {
  // The unknown type for an empty name.
  TfType type;
  std::unique_ptr<ToolBase> tool;
  if (!typeName.IsEmpty()) {
    type = TfType::FindByName(typeName.GetString());
    if (type == _type && _tool) {
      return true;
    }
    tool = ToolRegistry::CreateTool(type);
    if (!tool) {
      return false;
    }
  }
  _type = type;
  _tool = std::move(tool);
  // Those of the tool before.
  GetContext().Get<ViewportState>().ClearMeshes();
  return true;
}

void ToolState::Update() {
  if (_tool) {
    _tool->Update(GetContext());
  }
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_CONTEXT_STATE(ED_NS::ToolState)
