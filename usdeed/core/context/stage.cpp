#include "usdeed/core/context/stage.h"

#include <usdeed/base/context/context.h>
#include <usdeed/base/context/stateregistry.h>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

SdfLayerRefPtr GetEditTargetLayer(Context &ctx) {
  return GetValidStage(ctx)->GetEditTarget().GetLayer();
}

StageState::StageState(Context &ctx) : ContextStateBase(ctx) {}

UsdStageWeakPtr StageState::GetStage() {
  if (!_stage) {
    _stage = UsdStage::CreateInMemory();
  }
  return _stage;
}

const SdfPath &StageState::GetSelectionPrimPath() {
  static const SdfPath path("/Selection");
  return path;
}

UsdCollectionAPI StageState::GetSelectionCollection() {
  return GetSelectionCollection(GetStage());
}

UsdCollectionAPI StageState::GetSelectionCollection(UsdStageWeakPtr stage) {
  TF_AXIOM(stage);

  const SdfPath &prim_path = GetSelectionPrimPath();
  static const SdfPath collection_path =
      prim_path.AppendProperty(TfToken("collection:selection"));

  if (auto col = UsdCollectionAPI::Get(stage, collection_path)) {
    return col;
  }

  auto col = UsdCollectionAPI::Apply(stage->DefinePrim(prim_path),
                                     TfToken("selection"));
  TF_AXIOM(col);

  col.CreateExpansionRuleAttr(VtValue(UsdTokens->explicitOnly));
  col.CreateIncludesRel();

  return col;
}

PXR_NS::UsdStageWeakPtr GetValidStage(Context &ctx) {
  auto stage = ctx.Get<StageState>().GetStage();
  TF_AXIOM(stage);
  return stage;
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_CONTEXT_STATE(ED_NS::StageState);
