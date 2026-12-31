#include "usdeed/core/context/selection.h"
#include "usdeed/core/context/stage.h"
#include "usdeed/ed.h"
#include <usdeed/base/context/state.h>

#include <usdeed/base/context/context.h>
#include <usdeed/base/context/stateregistry.h>

#include <pxr/base/tf/notice.h>
#include <pxr/base/tf/stringUtils.h>
#include <pxr/base/tf/weakPtr.h>
#include <pxr/pxr.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usd/collectionAPI.h>
#include <pxr/usd/usd/collectionMembershipQuery.h>

#include <pxr/usd/usd/notice.h>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

SelectionState::SelectionState(Context &ctx) : ContextStateBase(ctx) {
  noticeKey = TfNotice::Register(TfCreateWeakPtr(this),
                                 &SelectionState::OnObjectsChangedNotice,
                                 GetContext().Get<StageState>().GetStage());
}

SelectionState::~SelectionState() { TfNotice::Revoke(noticeKey); }

const UsdCollectionMembershipQuery &SelectionState::GetMembershipQuery() {
  ComputeAndUpdateIfNeeded();
  return query;
}

const SdfPathSet &SelectionState::GetIncludedPathSet() {
  ComputeAndUpdateIfNeeded();
  return paths;
}

void SelectionState::SetDirty() { dirty = true; }

// TODO: optimize this
void SelectionState::OnObjectsChangedNotice(
    const UsdNotice::ObjectsChanged &notice) {
  if (!notice.GetResyncedPaths().empty()) {
    SetDirty();
  }
  // Only collection properties feed the query. Do not compare prim paths: an
  // included collection in an instance changes under another path.
  for (const SdfPath &path : notice.GetChangedInfoOnlyPaths()) {
    if (path.IsPropertyPath() &&
        TfStringStartsWith(path.GetName(), "collection:")) {
      SetDirty();
    }
  }
}

void SelectionState::ComputeAndUpdateIfNeeded() {
  if (!dirty) {
    return;
  }
  auto stage = GetContext().Get<StageState>().GetStage();
  const auto collection = StageState::GetSelectionCollection(stage);
  // Without a collection, the query includes nothing.
  query = collection ? collection.ComputeMembershipQuery()
                     : UsdCollectionMembershipQuery();
  paths = UsdCollectionAPI ::ComputeIncludedPaths(query, stage);

  dirty = false;
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_CONTEXT_STATE(ED_NS::SelectionState)
