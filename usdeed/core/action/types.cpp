#include "usdeed/core/action/types.h"

#include "usdeed/ed.h"
#include <pxr/base/tf/staticTokens.h>
#include <pxr/pxr.h>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

// The macro of OpenUSD declares it so.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
TF_DEFINE_PUBLIC_TOKENS(
    ActionTypeTokens,
    ((activate, "ed::ActivateAction"))((addSphere, "ed::AddSphereAction"))(
        (redo, "ed::RedoAction"))((select, "ed::SelectAction"))(
        (setActiveTool, "ed::SetActiveToolAction"))(
        (transform, "ed::TransformAction"))((undo, "ed::UndoAction")));

ED_NAMESPACE_CLOSE_SCOPE
