#pragma once

#include "usdeed/ed.h"
#include <usdeed/base/context/state.h>
#include <usdeed/base/tool/base.h>

#include <pxr/base/tf/token.h>
#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>

#include <memory>

ED_NAMESPACE_OPEN_SCOPE

// The active tool of a context, and its object. A new context has none.
class ToolState final : public ContextStateBase {
public:
  explicit ToolState(Context &ctx);
  ~ToolState() override = default;

  // The unknown type when no tool is active.
  [[nodiscard]] const PXR_NS::TfType &GetActiveType() const { return _type; }

  // Makes the tool of the TfType named `typeName` the active one, and destroys
  // the one before. An empty name means no tool. The tool that is already
  // active keeps its object. A change removes the meshes of the viewport.
  // False when the name is not the one of a tool: nothing changes. The first
  // activation of a tool loads its plugin.
  //
  // Not from the Update() of a tool: it would destroy the tool that runs.
  [[nodiscard]] bool SetActive(const PXR_NS::TfToken &typeName);

  // Updates the active tool. Once in each frame.
  void Update();

private:
  ED_DISABLE_COPY_AND_ASSIGN(ToolState);

  PXR_NS::TfType _type;
  // Null when no tool is active.
  std::unique_ptr<ToolBase> _tool;
};

ED_NAMESPACE_CLOSE_SCOPE
