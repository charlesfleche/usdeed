// The context states of usdeed/core/context.

#include "usdeed/base/context/context.h"
#include "usdeed/core/context/command.h"
#include "usdeed/core/context/selection.h"
#include "usdeed/core/context/stage.h"
#include "usdeed/core/context/ui.h"
#include "usdeed/ed.h"

#include <pxr/base/gf/vec2i.h>
#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/token.h>
#include <pxr/pxr.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usd/collectionAPI.h>
#include <pxr/usd/usd/common.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/stage.h>
#include <pxr/usd/usd/tokens.h>

#include <utility>

PXR_NAMESPACE_USING_DIRECTIVE

namespace {

void TestStage() {
  ED_NS::Context ctx;
  auto &state = ctx.Get<ED_NS::StageState>();

  // A stage in memory, the same for the life of the context.
  const auto stage = state.GetStage();
  TF_AXIOM(stage);
  TF_AXIOM(state.GetStage() == stage);
  TF_AXIOM(ED_NS::GetValidStage(ctx) == stage);
  TF_AXIOM(ED_NS::GetEditTargetLayer(ctx) == stage->GetRootLayer());

  const auto collection = state.GetSelectionCollection();
  TF_AXIOM(collection);
  TF_AXIOM(collection.GetPrim().GetStage() == stage);
  TF_AXIOM(collection.GetCollectionPath() ==
           SdfPath("/Selection.collection:selection"));
  TfToken rule;
  TF_AXIOM(collection.GetExpansionRuleAttr().Get(&rule));
  TF_AXIOM(rule == UsdTokens->explicitOnly);
  // The second time, it is the same collection.
  TF_AXIOM(ED_NS::StageState::GetSelectionCollection(stage).GetPrim() ==
           collection.GetPrim());
}

void TestSelection() {
  ED_NS::Context ctx;
  auto &selection = ctx.Get<ED_NS::SelectionState>();
  TF_AXIOM(selection.GetIncludedPathSet().empty());

  // A change of the stage updates the selection.
  auto &stageState = ctx.Get<ED_NS::StageState>();
  const auto prim = stageState.GetStage()->DefinePrim(SdfPath("/Prim"));
  TF_AXIOM(stageState.GetSelectionCollection().IncludePath(prim.GetPath()));
  TF_AXIOM(selection.GetIncludedPathSet() == SdfPathSet{prim.GetPath()});
  TF_AXIOM(selection.GetMembershipQuery().IsPathIncluded(prim.GetPath()));
}

// Only a read of the selection creates the prim that holds it, not a change of
// the stage.
void TestSelectionPrim() {
  ED_NS::Context ctx;
  auto &selection = ctx.Get<ED_NS::SelectionState>();
  const auto stage = ctx.Get<ED_NS::StageState>().GetStage();
  const auto &path = ED_NS::StageState::GetSelectionPrimPath();
  TF_AXIOM(stage->DefinePrim(SdfPath("/Prim")));
  TF_AXIOM(!stage->GetPrimAtPath(path));

  TF_AXIOM(selection.GetIncludedPathSet().empty());
  TF_AXIOM(stage->GetPrimAtPath(path));
  // It stays removed until the next read.
  TF_AXIOM(stage->RemovePrim(path));
  TF_AXIOM(!stage->GetPrimAtPath(path));
  TF_AXIOM(selection.GetIncludedPathSet().empty());
  TF_AXIOM(stage->GetPrimAtPath(path));
}

// An edit of a property of the collection updates the selection. Each read
// before an edit fills the cache.
void TestSelectionEdit() {
  ED_NS::Context ctx;
  auto &selection = ctx.Get<ED_NS::SelectionState>();
  auto &stageState = ctx.Get<ED_NS::StageState>();
  const SdfPath parent("/Prim");
  const SdfPath child("/Prim/Child");
  TF_AXIOM(stageState.GetStage()->DefinePrim(child));
  TF_AXIOM(selection.GetIncludedPathSet().empty());

  const auto collection = stageState.GetSelectionCollection();
  TF_AXIOM(collection.IncludePath(parent));
  TF_AXIOM(selection.GetIncludedPathSet() == SdfPathSet{parent});
  TF_AXIOM(collection.GetExpansionRuleAttr().Set(UsdTokens->expandPrims));
  TF_AXIOM(selection.GetIncludedPathSet() == (SdfPathSet{parent, child}));
}

void TestCommandStack() {
  ED_NS::Context ctx;
  auto &state = ctx.Get<ED_NS::CommandState>();
  TF_AXIOM(&std::as_const(state).GetCommandStack() == &state.GetCommandStack());
}

void TestUi() {
  ED_NS::Context ctx;
  auto &state = ctx.Get<ED_NS::UiState>();
  const GfVec2i size(200, 100);
  state.GetFramebufferSize() = size;
  TF_AXIOM(std::as_const(state).GetFramebufferSize() == size);
  // Twice as wide as high.
  TF_AXIOM(state.GetFramebufferAspectRatio() ==
           static_cast<double>(size[0]) / size[1]);
}

} // namespace

auto main() -> int {
  TestStage();
  TestSelection();
  TestSelectionPrim();
  TestSelectionEdit();
  TestCommandStack();
  TestUi();
  return 0;
}
