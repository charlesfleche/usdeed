#include "usdeed/core/context/selection.h"
#include "usdeed/core/context/stage.h"

#include <usdeed/base/context/context.h>
#include <usdeed/base/context/stateregistry.h>

#include <pxr/base/tf/notice.h>
#include <pxr/base/tf/weakPtr.h>
#include <pxr/usd/usd/collectionAPI.h>
#include <pxr/usd/usd/common.h>

#include <pxr/usd/usd/notice.h>
#include <pxr/usd/usd/relationship.h>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

static UsdCollectionAPI _GetSelectionCollection(UsdStageWeakPtr stage) {
  TF_AXIOM(stage);

  static const SdfPath prim_path("/Selection");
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

static UsdRelationship _GetIncludesRel(Context &ctx) {
  return _GetSelectionCollection(GetValidStage(ctx)).GetIncludesRel();
}

SelectionState::SelectionState(Context &ctx) : ContextStateBase(ctx) {
  noticeKey = TfNotice::Register(TfCreateWeakPtr(this),
                                 &SelectionState::_OnObjectsChangedNotice,
                                 _GetContext().Get<StageState>().GetStage());
}

SelectionState::~SelectionState() { TfNotice::Revoke(noticeKey); }

const UsdCollectionMembershipQuery &SelectionState::GetMembershipQuery() {
  _ComputeAndUpdateIfNeeded();
  return query;
}

const SdfPathSet &SelectionState::GetIncludedPathSet() {
  _ComputeAndUpdateIfNeeded();
  return paths;
}

void SelectionState::_SetDirty() { dirty = true; }

// TODO: optimize this
void SelectionState::_OnObjectsChangedNotice(
    const UsdNotice::ObjectsChanged &notice) {
  auto collection =
      _GetSelectionCollection(_GetContext().Get<StageState>().GetStage());
  if (notice.HasChangedFields(collection.GetPrim()) ||
      !notice.GetResyncedPaths().empty()) {
    _SetDirty();
  }
}

void SelectionState::_ComputeAndUpdateIfNeeded() {
  if (!dirty) {
    return;
  }
  auto stage = _GetContext().Get<StageState>().GetStage();
  query = _GetSelectionCollection(stage).ComputeMembershipQuery();
  paths = UsdCollectionAPI ::ComputeIncludedPaths(query, stage);

  dirty = false;
}

void SelectionState::_AddTarget(const SdfPath &path) {
  const auto ok = _GetIncludesRel(_GetContext()).AddTarget(path);
  TF_AXIOM(ok);
  _SetDirty();
}

void SelectionState::_RemoveTarget(const SdfPath &path) {
  const auto ok = _GetIncludesRel(_GetContext()).RemoveTarget(path);
  TF_AXIOM(ok);
  _SetDirty();
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_CONTEXT_STATE(ED_NS::SelectionState)
