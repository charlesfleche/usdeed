#include "usdeed/core/context/stage.h"

#include "usdeed/ed.h"
#include <usdeed/base/context/context.h>
#include <usdeed/base/context/state.h>
#include <usdeed/base/context/stateregistry.h>

#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/token.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>
#include <pxr/usd/sdf/declareHandles.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usd/collectionAPI.h>
#include <pxr/usd/usd/common.h>
#include <pxr/usd/usd/relationship.h>
#include <pxr/usd/usd/stage.h>
#include <pxr/usd/usd/tokens.h>

#include <algorithm>
#include <string>
#include <vector>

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

UsdCollectionAPI
StageState::GetSelectionCollection(const UsdStageWeakPtr &stage) {
  TF_AXIOM(stage);

  static const SdfPath collection_path =
      GetSelectionPrimPath().AppendProperty(TfToken("collection:selection"));
  return UsdCollectionAPI::Get(stage, collection_path);
}

std::vector<SdfLayerHandle>
StageState::GetUnsavedLayers(const UsdStageWeakPtr &stage) {
  // The layer stack of the stage, with and without its session layers.
  const SdfLayerHandleVector all = stage->GetLayerStack(true);
  const SdfLayerHandleVector own = stage->GetLayerStack(false);
  SdfLayerHandleVector unsaved = stage->GetUsedLayers();
  std::erase_if(unsaved, [&](const SdfLayerHandle &layer) {
    const bool session = std::ranges::find(all, layer) != all.end() &&
                         std::ranges::find(own, layer) == own.end();
    return session || !layer->IsDirty();
  });
  return unsaved;
}

SdfPathSet StageState::GetSelectedPaths(const UsdStageWeakPtr &stage) {
  SdfPathVector targets;
  if (const auto collection = GetSelectionCollection(stage)) {
    collection.GetIncludesRel().GetTargets(&targets);
  }
  return {targets.begin(), targets.end()};
}

UsdCollectionAPI
StageState::MakeSelectionCollection(const UsdStageWeakPtr &stage) {
  if (auto col = GetSelectionCollection(stage)) {
    return col;
  }

  auto col = UsdCollectionAPI::Apply(stage->DefinePrim(GetSelectionPrimPath()),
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

SdfPath FreeRootPath(const UsdStageWeakPtr &stage, const std::string &name,
                     int &index) {
  for (;;) {
    SdfPath path("/" + name + std::to_string(index++));
    if (!stage->GetPrimAtPath(path)) {
      return path;
    }
  }
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_CONTEXT_STATE(ED_NS::StageState);
