#pragma once

#include "usdeed/ed.h"
#include <pxr/base/tf/weakBase.h>
#include <pxr/pxr.h>
#include <usdeed/base/context/notice.h>
#include <usdeed/base/context/state.h>

#include <pxr/base/tf/notice.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usd/collectionAPI.h>
#include <pxr/usd/usd/notice.h>

ED_NAMESPACE_OPEN_SCOPE
#if 0
class SelectionChanged : public ContextNotice {
public:
  virtual ~SelectionChanged() = default;
};
#endif
class SelectCommand;

class SelectionState : public ContextStateBase, public PXR_NS::TfWeakBase {
public:
  SelectionState(Context &);
  virtual ~SelectionState();

  const PXR_NS::UsdCollectionMembershipQuery &GetMembershipQuery();
  const PXR_NS::SdfPathSet &GetIncludedPathSet();

private:
  void _SetDirty();

  void _OnObjectsChangedNotice(const PXR_NS::UsdNotice::ObjectsChanged &);
  void _ComputeAndUpdateIfNeeded();

  bool dirty = true;
  PXR_NS::TfNotice::Key noticeKey;
  PXR_NS::UsdCollectionMembershipQuery query;
  PXR_NS::SdfPathSet paths;

  // Private API for the SelectCommand

  void _AddTarget(const PXR_NS::SdfPath &);
  void _RemoveTarget(const PXR_NS::SdfPath &);

  friend class SelectCommand;
};

ED_NAMESPACE_CLOSE_SCOPE
