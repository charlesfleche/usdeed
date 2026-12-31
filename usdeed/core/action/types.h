#pragma once

#include "usdeed/ed.h"
#include <pxr/pxr.h>

#include <pxr/base/tf/staticData.h>
#include <pxr/base/tf/staticTokens.h>
#include <pxr/base/tf/token.h>

ED_NAMESPACE_OPEN_SCOPE

// The macro of OpenUSD writes these names without their namespace.
using PXR_NS::TfStaticData;
using PXR_NS::TfToken;

// The names of the TfType of the actions that the panels start, for
// ActionRegistry::CreateAction().
// The macro of OpenUSD declares a global object with public members.
// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables,misc-non-private-member-variables-in-classes)
TF_DECLARE_PUBLIC_TOKENS(
    ActionTypeTokens,
    ((activate, "ed::ActivateAction"))((addSphere, "ed::AddSphereAction"))(
        (redo, "ed::RedoAction"))((select, "ed::SelectAction"))(
        (setActiveTool, "ed::SetActiveToolAction"))(
        (transform, "ed::TransformAction"))((undo, "ed::UndoAction")));
// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables,misc-non-private-member-variables-in-classes)

ED_NAMESPACE_CLOSE_SCOPE
