// The context states of usdeed/core/context.

#include "usdeed/base/context/context.h"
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
#include <pxr/usd/usd/inherits.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/relationship.h>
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

  // A read does not make the collection.
  const auto &path = ED_NS::StageState::GetSelectionPrimPath();
  TF_AXIOM(!ED_NS::StageState::GetSelectionCollection(stage));
  TF_AXIOM(!stage->GetPrimAtPath(path));

  const auto collection = ED_NS::StageState::MakeSelectionCollection(stage);
  TF_AXIOM(collection);
  TF_AXIOM(collection.GetPrim().GetStage() == stage);
  TF_AXIOM(collection.GetCollectionPath() ==
           SdfPath("/Selection.collection:selection"));
  TfToken rule;
  TF_AXIOM(collection.GetExpansionRuleAttr().Get(&rule));
  TF_AXIOM(rule == UsdTokens->explicitOnly);
  // Then it is there, and it is not made again.
  TF_AXIOM(ED_NS::StageState::GetSelectionCollection(stage).GetPrim() ==
           collection.GetPrim());
  TF_AXIOM(ED_NS::StageState::MakeSelectionCollection(stage).GetPrim() ==
           collection.GetPrim());
}

void TestSelection() {
  ED_NS::Context ctx;
  auto &selection = ctx.Get<ED_NS::SelectionState>();
  TF_AXIOM(selection.GetIncludedPathSet().empty());

  // A change of the stage updates the selection.
  auto &stageState = ctx.Get<ED_NS::StageState>();
  const auto prim = stageState.GetStage()->DefinePrim(SdfPath("/Prim"));
  TF_AXIOM(ED_NS::StageState::MakeSelectionCollection(stageState.GetStage())
               .IncludePath(prim.GetPath()));
  TF_AXIOM(selection.GetIncludedPathSet() == SdfPathSet{prim.GetPath()});
  TF_AXIOM(selection.GetMembershipQuery().IsPathIncluded(prim.GetPath()));
}

// A read of the selection does not edit the stage, and the cache follows the
// removal of the prim that holds it.
void TestSelectionPrim() {
  ED_NS::Context ctx;
  auto &selection = ctx.Get<ED_NS::SelectionState>();
  const auto stage = ctx.Get<ED_NS::StageState>().GetStage();
  const auto &path = ED_NS::StageState::GetSelectionPrimPath();
  const SdfPath prim("/Prim");
  TF_AXIOM(stage->DefinePrim(prim));

  TF_AXIOM(selection.GetIncludedPathSet().empty());
  TF_AXIOM(!selection.GetMembershipQuery().IsPathIncluded(prim));
  TF_AXIOM(!stage->GetPrimAtPath(path));

  TF_AXIOM(ED_NS::StageState::MakeSelectionCollection(stage).IncludePath(prim));
  TF_AXIOM(selection.GetIncludedPathSet() == SdfPathSet{prim});
  TF_AXIOM(stage->RemovePrim(path));
  TF_AXIOM(selection.GetIncludedPathSet().empty());
  TF_AXIOM(!selection.GetMembershipQuery().IsPathIncluded(prim));
  TF_AXIOM(!stage->GetPrimAtPath(path));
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

  const auto collection =
      ED_NS::StageState::MakeSelectionCollection(stageState.GetStage());
  TF_AXIOM(collection.IncludePath(parent));
  TF_AXIOM(selection.GetIncludedPathSet() == SdfPathSet{parent});
  TF_AXIOM(collection.GetExpansionRuleAttr().Set(UsdTokens->expandPrims));
  TF_AXIOM(selection.GetIncludedPathSet() == (SdfPathSet{parent, child}));
}

// An edit of an included collection, also a nested one, updates the selection.
void TestSelectionIncludedCollection() {
  ED_NS::Context ctx;
  auto &selection = ctx.Get<ED_NS::SelectionState>();
  auto &stageState = ctx.Get<ED_NS::StageState>();
  const auto stage = stageState.GetStage();
  const SdfPath bTarget("/BTarget");
  const SdfPath cTarget("/CTarget");
  const SdfPath added("/Added");
  for (const auto &path : {bTarget, cTarget, added}) {
    TF_AXIOM(stage->DefinePrim(path));
  }
  // The selection includes B, and B includes C.
  const auto collectionB =
      UsdCollectionAPI::Apply(stage->DefinePrim(SdfPath("/B")), TfToken("x"));
  const auto collectionC =
      UsdCollectionAPI::Apply(stage->DefinePrim(SdfPath("/C")), TfToken("x"));
  TF_AXIOM(collectionC.IncludePath(cTarget));
  TF_AXIOM(collectionB.IncludePath(bTarget));
  TF_AXIOM(collectionB.IncludePath(collectionC.GetCollectionPath()));
  TF_AXIOM(ED_NS::StageState::MakeSelectionCollection(stage).IncludePath(
      collectionB.GetCollectionPath()));
  TF_AXIOM(selection.GetIncludedPathSet() == (SdfPathSet{bTarget, cTarget}));

  // The relationships exist, so these edits change only values.
  TF_AXIOM(collectionC.GetIncludesRel().RemoveTarget(cTarget));
  TF_AXIOM(selection.GetIncludedPathSet() == SdfPathSet{bTarget});
  TF_AXIOM(collectionB.GetIncludesRel().AddTarget(added));
  TF_AXIOM(selection.GetIncludedPathSet() == (SdfPathSet{added, bTarget}));
}

// The included collection is in an instance: the edit is on the inherited prim,
// so the notice does not have the path of the included collection.
void TestSelectionInstancedCollection() {
  ED_NS::Context ctx;
  auto &selection = ctx.Get<ED_NS::SelectionState>();
  auto &stageState = ctx.Get<ED_NS::StageState>();
  const auto stage = stageState.GetStage();
  const SdfPath target("/Target");
  const SdfPath added("/Added");
  TF_AXIOM(stage->DefinePrim(target));
  TF_AXIOM(stage->DefinePrim(added));
  const auto collection = UsdCollectionAPI::Apply(
      stage->DefinePrim(SdfPath("/Class/G")), TfToken("x"));
  TF_AXIOM(collection.IncludePath(target));
  const auto instance = stage->DefinePrim(SdfPath("/Instance"));
  TF_AXIOM(instance.GetInherits().AddInherit(SdfPath("/Class")));
  TF_AXIOM(instance.SetInstanceable(true));
  TF_AXIOM(ED_NS::StageState::MakeSelectionCollection(stage).IncludePath(
      SdfPath("/Instance/G.collection:x")));
  TF_AXIOM(selection.GetIncludedPathSet() == SdfPathSet{target});

  TF_AXIOM(collection.GetIncludesRel().AddTarget(added));
  TF_AXIOM(selection.GetIncludedPathSet() == (SdfPathSet{added, target}));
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

int main() {
  TestStage();
  TestSelection();
  TestSelectionPrim();
  TestSelectionEdit();
  TestSelectionIncludedCollection();
  TestSelectionInstancedCollection();
  TestUi();
  return 0;
}
