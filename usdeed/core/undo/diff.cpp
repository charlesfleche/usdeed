// The default check level of cppcheck does not follow all the branches of this
// file. It reports this as a finding, which fails tools/check.sh.
// cppcheck-suppress-file normalCheckLevelMaxBranches
#include "usdeed/core/undo/diff.h"

#include "usdeed/ed.h"
#include <pxr/pxr.h>

#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/token.h>
#include <pxr/base/vt/value.h>
#include <pxr/usd/sdf/changeBlock.h>
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/sdf/layerStateDelegate.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/sdf/schema.h>
#include <pxr/usd/sdf/types.h>

#include <algorithm>
#include <map>
#include <utility>
#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

Diff::Diff(const SdfLayerHandle &layer) : _layer(layer) {}

bool Diff::IsEmpty() const { return _specs.empty(); }

bool Diff::CanUndo() const { return CanApply(Direction::Undo); }

bool Diff::CanRedo() const { return CanApply(Direction::Redo); }

bool Diff::Undo() {
  if (!CanUndo()) {
    return false;
  }
  Apply(Direction::Undo);
  return true;
}

bool Diff::Redo() {
  if (!CanRedo()) {
    return false;
  }
  Apply(Direction::Redo);
  return true;
}

Diff::Spec &Diff::Record(const SdfPath &path) {
  const auto [entry, added] = _specs.try_emplace(path);
  if (added) {
    entry->second.type.before = _layer->GetSpecType(path);
  }
  return entry->second;
}

void Diff::RecordField(const SdfPath &path, const TfToken &field) {
  Spec &spec = Record(path);
  if (spec.complete || spec.fields.contains(field)) {
    return;
  }
  VtValue value = _layer->GetField(path, field);
  // The field has the samples that were already set one by one: put back their
  // old values, and keep only the field.
  if (field == SdfFieldKeys->TimeSamples && !spec.samples.empty()) {
    value = WithSamples(value, spec.samples, &Change<VtValue>::before);
    spec.samples.clear();
  }
  spec.fields[field].before = value;
}

void Diff::RecordSample(const SdfPath &path, double time) {
  Spec &spec = Record(path);
  if (spec.complete || spec.fields.contains(SdfFieldKeys->TimeSamples)) {
    return;
  }
  const auto [entry, added] = spec.samples.try_emplace(time);
  if (added) {
    entry->second.before = Sample(path, time);
  }
}

void Diff::RecordSpec(const SdfPath &path) {
  for (const TfToken &field : _layer->ListFields(path)) {
    RecordField(path, field);
  }
  // Also when it is missing: Merge() then knows that there are no samples.
  RecordField(path, SdfFieldKeys->TimeSamples);
  Record(path).complete = true;
}

void Diff::Finish() {
  for (auto &[path, spec] : _specs) {
    spec.type.after = _layer->GetSpecType(path);
    if (spec.complete) {
      for (const TfToken &field : _layer->ListFields(path)) {
        spec.fields.try_emplace(field);
      }
    }
    for (auto &[field, change] : spec.fields) {
      change.after = _layer->GetField(path, field);
    }
    for (auto &[time, change] : spec.samples) {
      change.after = Sample(path, time);
    }
  }
  Prune();
}

void Diff::Prune() {
  // clang-tidy takes an other header for the one of std::erase_if.
  // NOLINTNEXTLINE(misc-include-cleaner)
  std::erase_if(_specs, [](auto &item) {
    Spec &spec = item.second;
    // A spec of an other type is deleted and made again: it needs all its
    // fields.
    if (spec.type.before != spec.type.after) {
      return false;
    }
    const auto same = [](const auto &value) {
      return value.second.before == value.second.after;
    };
    std::erase_if(spec.fields, same);
    std::erase_if(spec.samples, same);
    return spec.fields.empty() && spec.samples.empty();
  });
}

void Diff::Merge(const Diff &later) {
  TF_AXIOM(_layer == later._layer);
  const TfToken &timeSamples = SdfFieldKeys->TimeSamples;
  for (const auto &[path, next] : later._specs) {
    const auto [entry, added] = _specs.try_emplace(path, next);
    if (added) {
      continue;
    }
    Spec &spec = entry->second;
    spec.type.after = next.type.after;

    const auto whole = next.fields.find(timeSamples);
    if (whole != next.fields.end() && !spec.samples.empty()) {
      spec.fields[timeSamples].before = WithSamples(
          whole->second.before, spec.samples, &Change<VtValue>::before);
      spec.samples.clear();
    }
    for (const auto &[field, change] : next.fields) {
      const auto [mine, isNew] = spec.fields.try_emplace(field, change);
      mine->second.after = change.after;
    }
    if (const auto mine = spec.fields.find(timeSamples);
        mine != spec.fields.end()) {
      mine->second.after = WithSamples(mine->second.after, next.samples,
                                       &Change<VtValue>::after);
    } else {
      for (const auto &[time, change] : next.samples) {
        const auto [sample, isNew] = spec.samples.try_emplace(time, change);
        sample->second.after = change.after;
      }
    }
  }
  Prune();
}

bool LayersDiff::IsEmpty() const { return _diffs.empty(); }

bool LayersDiff::CanUndo() const {
  return std::ranges::all_of(_diffs, &Diff::CanUndo);
}

bool LayersDiff::CanRedo() const {
  return std::ranges::all_of(_diffs, &Diff::CanRedo);
}

bool LayersDiff::Undo() { return Apply(Direction::Undo); }

bool LayersDiff::Redo() { return Apply(Direction::Redo); }

bool LayersDiff::Apply(Direction direction) {
  if (!std::ranges::all_of(_diffs, [direction](const Diff &diff) {
        return diff.CanApply(direction);
      })) {
    return false;
  }
  const SdfChangeBlock block;
  for (Diff &diff : _diffs) {
    diff.Apply(direction);
  }
  return true;
}

void LayersDiff::Add(Diff diff) {
  if (!diff.IsEmpty()) {
    _diffs.push_back(std::move(diff));
  }
}

std::vector<SdfLayerHandle> LayersDiff::GetLayers() const {
  std::vector<SdfLayerHandle> layers(_diffs.size());
  std::ranges::transform(_diffs, layers.begin(), &Diff::_layer);
  return layers;
}

void LayersDiff::Merge(LayersDiff later) {
  for (Diff &diff : later._diffs) {
    const auto mine = std::ranges::find(_diffs, diff._layer, &Diff::_layer);
    if (mine == _diffs.end()) {
      _diffs.push_back(std::move(diff));
    } else {
      mine->Merge(diff);
    }
  }
  // clang-tidy takes an other header for the one of std::erase_if.
  // NOLINTNEXTLINE(misc-include-cleaner)
  std::erase_if(_diffs, [](const Diff &diff) { return diff.IsEmpty(); });
}

VtValue Diff::Sample(const SdfPath &path, double time) const {
  VtValue value;
  _layer->QueryTimeSample(path, time, &value);
  return value;
}

VtValue Diff::WithSamples(const VtValue &field, const Samples &samples,
                          VtValue Change<VtValue>::*side) {
  auto map = field.GetWithDefault<SdfTimeSampleMap>();
  for (const auto &[time, change] : samples) {
    if ((change.*side).IsEmpty()) {
      map.erase(time);
    } else {
      map[time] = change.*side;
    }
  }
  // A layer has no empty timeSamples field.
  return map.empty() ? VtValue() : VtValue(map);
}

// shortcut: a NaN is not equal to itself, so a diff with a single NaN value
// cannot be undone, and the run that made it cannot be rolled back. Compare the
// bits if a scene needs it.
bool Diff::CanApply(Direction direction) const {
  const bool redo = direction == Direction::Redo;
  const auto from = redo ? &Change<VtValue>::before : &Change<VtValue>::after;
  // A crate layer computes the specs of the targets and the connections, and
  // their lists of children, from targetPaths and connectionPaths. They are not
  // as recorded, and checking these two fields is enough.
  const auto computed = [](const TfToken &field) {
    return field == SdfChildrenKeys->RelationshipTargetChildren ||
           field == SdfChildrenKeys->ConnectionChildren;
  };
  return _layer->PermissionToEdit() &&
         std::ranges::all_of(_specs, [&](const auto &item) {
           const auto &[path, spec] = item;
           if (path.IsTargetPath()) {
             return true;
           }
           const auto type = redo ? spec.type.before : spec.type.after;
           if (_layer->GetSpecType(path) != type) {
             return false;
           }
           for (const auto &[field, change] : spec.fields) {
             if (!computed(field) &&
                 _layer->GetField(path, field) != change.*from) {
               return false;
             }
           }
           for (const auto &[time, change] : spec.samples) {
             if (Sample(path, time) != change.*from) {
               return false;
             }
           }
           // A spec to delete must have no field that the diff does not know,
           // for example a new child: it would be lost.
           return spec.type.before == spec.type.after ||
                  std::ranges::all_of(
                      _layer->ListFields(path), [&](const TfToken &field) {
                        return computed(field) || spec.fields.contains(field);
                      });
         });
}

void Diff::Apply(Direction direction) {
  const bool redo = direction == Direction::Redo;
  const auto target = redo ? &Change<VtValue>::after : &Change<VtValue>::before;
  const auto fromType =
      redo ? &Change<SdfSpecType>::before : &Change<SdfSpecType>::after;
  const auto toType =
      redo ? &Change<SdfSpecType>::after : &Change<SdfSpecType>::before;
  const SdfChangeBlock block;
  const auto delegate = _layer->GetStateDelegate();

  // Delete first: the delegate deletes a spec with all the specs below it,
  // which it finds with their fields of children.
  for (const auto &[path, spec] : _specs) {
    // No spec: there is nothing to delete, or it is already deleted.
    if (spec.type.*fromType != spec.type.*toType && _layer->HasSpec(path)) {
      delegate->DeleteSpec(path, /*inert=*/false);
    }
  }
  for (const auto &[path, spec] : _specs) {
    if (spec.type.*toType == SdfSpecTypeUnknown) {
      continue;
    }
    if (spec.type.*fromType != spec.type.*toType) {
      delegate->CreateSpec(path, spec.type.*toType, /*inert=*/false);
    }
    for (const auto &[field, change] : spec.fields) {
      // An empty value erases the field.
      if (!(change.*target).IsEmpty() ||
          !_layer->GetField(path, field).IsEmpty()) {
        delegate->SetField(path, field, change.*target);
      }
    }
    for (const auto &[time, change] : spec.samples) {
      delegate->SetTimeSample(path, time, change.*target);
    }
  }
}

ED_NAMESPACE_CLOSE_SCOPE
