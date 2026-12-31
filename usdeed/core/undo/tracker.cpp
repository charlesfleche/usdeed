#include "usdeed/core/undo/tracker.h"

#include "usdeed/core/undo/diff.h"
#include "usdeed/core/undo/recorder.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/diagnostic.h>
#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/notice.h>
#include <pxr/base/tf/weakPtr.h>
#include <pxr/pxr.h>
#include <pxr/usd/sdf/changeList.h>
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/sdf/notice.h>
#include <pxr/usd/sdf/schema.h>
#include <pxr/usd/usd/common.h>
#include <pxr/usd/usd/notice.h>
#include <pxr/usd/usd/schemaRegistry.h>
#include <pxr/usd/usd/stage.h>

#include <algorithm>
#include <set>
#include <utility>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

namespace {

// The content of a streamed layer is replaced without its state delegate.
[[nodiscard]] bool IsReplaced(const SdfChangeList &changes) {
  return std::ranges::any_of(changes.GetEntryList(), [](const auto &entry) {
    return entry.second.flags.didReplaceContent;
  });
}

// A new name, or a reload that changes nothing, is not an edit.
[[nodiscard]] bool IsEdited(const SdfChangeList &changes) {
  return std::ranges::any_of(changes.GetEntryList(), [](const auto &item) {
    const SdfChangeList::Entry &entry = item.second;
    const bool other = entry.flags.didChangeIdentifier ||
                       entry.flags.didChangeResolvedPath ||
                       entry.flags.didReloadContent;
    return !other || !entry.infoChanged.empty() ||
           !entry.subLayerChanges.empty();
  });
}

// True when the list of the used layers can have changed.
[[nodiscard]] bool ChangesLayers(const UsdNotice::ObjectsChanged &notice) {
  if (!notice.GetResyncedPaths().empty()) {
    return true;
  }
  // An empty sublayer changes no prim.
  const auto paths = notice.GetChangedInfoOnlyPaths();
  // Not a range of C++20.
  // NOLINTNEXTLINE(modernize-loop-convert)
  for (auto path = paths.begin(); path != paths.end(); ++path) {
    if (std::ranges::count(notice.GetChangedFields(*path),
                           SdfFieldKeys->SubLayers) != 0) {
      return true;
    }
  }
  return false;
}

} // namespace

LayerTracker::LayerTracker(UsdStageWeakPtr stage) : _stage(std::move(stage)) {
  // The registry edits layers of its own when it is made, on its first use. In
  // a record, they would be missed edits: make it now.
  static_cast<void>(UsdSchemaRegistry::GetInstance());
  const auto self = TfCreateWeakPtr(this);
  // Without the stage as the sender: clang-analyzer then reports a leak in
  // OpenUSD. OnObjectsChanged() checks the stage instead.
  TfNotice::Register(self, &LayerTracker::OnLayersDidChange);
  TfNotice::Register(self, &LayerTracker::OnObjectsChanged);
  Sync();
}

void LayerTracker::Add(const SdfLayerHandle &layer) {
  if (_recorders.contains(layer)) {
    return;
  }
  const auto recorder = Recorder::Attach(layer);
  if (_recording) {
    recorder->Start();
  }
  _recorders.emplace(layer, recorder);
}

void LayerTracker::Sync() {
  const SdfLayerHandleVector used = _stage->GetUsedLayers();
  std::set<SdfLayerHandle> layers(used.begin(), used.end());
  // A muted layer is not used, but it stays the edit target, and takes edits.
  // It is null when the muting destroyed it.
  if (const SdfLayerHandle target = _stage->GetEditTarget().GetLayer()) {
    layers.insert(target);
  }
  for (const SdfLayerHandle &layer : layers) {
    Add(layer);
  }
  if (!_recording) {
    // clang-tidy takes an other header for the one of std::erase_if.
    // NOLINTNEXTLINE(misc-include-cleaner)
    std::erase_if(_recorders, [&](const auto &item) {
      return !layers.contains(item.first);
    });
  }
}

void LayerTracker::Start() {
  TF_AXIOM(!_recording);
  // The notices keep the recorders up to date, except for two changes without
  // one: a layer left during the last record, and the stage opens a layer of
  // value clips when it first reads a value there.
  Sync();
  _recording = true;
  _missed = false;
  for (const auto &[layer, recorder] : _recorders) {
    if (!recorder->IsAttached()) {
      TF_WARN("The edits of @%s@ are not recorded: an other state delegate "
              "replaced the recorder",
              layer->GetIdentifier().c_str());
      continue;
    }
    recorder->Start();
  }
}

bool LayerTracker::IsRecording() const { return _recording; }

LayerTracker::Record LayerTracker::Stop() {
  TF_AXIOM(_recording);
  _recording = false;
  Record record{.diff = {}, .missed = _missed};
  for (const auto &[layer, recorder] : _recorders) {
    if (recorder->IsRecording()) {
      record.diff.Add(recorder->Stop());
    }
  }
  return record;
}

bool LayerTracker::TakeOutsideEdit() {
  return std::exchange(_outsideEdit, false);
}

bool LayerTracker::IsUntouched() const {
  return !_missed && std::ranges::none_of(_recorders, [](const auto &item) {
    return item.second->IsRecording() && item.second->WasEdited();
  });
}

void LayerTracker::OnObjectsChanged(const UsdNotice::ObjectsChanged &notice) {
  if (notice.GetStage() == _stage && ChangesLayers(notice)) {
    Sync();
  }
}

// OpenUSD sends this notice before the one that the stage uses, so before the
// stage changes its layers: a layer that the edits of the notice add to the
// stage has no recorder yet. A recorder can get the edits of the other
// listeners before this notice, so nothing here clears it.
void LayerTracker::OnLayersDidChange(const SdfNotice::LayersDidChange &notice) {
  if (!_recording) {
    _outsideEdit = true;
    return;
  }
  for (const auto &[layer, changes] : notice.GetChangeListVec()) {
    const auto found = _recorders.find(layer);
    const bool recorded = found != _recorders.end() &&
                          found->second->IsAttached() &&
                          found->second->WasEdited();
    if (IsReplaced(changes) || (!recorded && IsEdited(changes))) {
      _missed = true;
    }
  }
}

ED_NAMESPACE_CLOSE_SCOPE
