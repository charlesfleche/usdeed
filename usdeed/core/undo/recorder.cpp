#include "usdeed/core/undo/recorder.h"

#include "usdeed/core/undo/diff.h"
#include "usdeed/ed.h"
#include <pxr/pxr.h>

#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/refPtr.h>
#include <pxr/base/tf/token.h>
#include <pxr/base/vt/value.h>
#include <pxr/usd/sdf/abstractData.h>
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/sdf/types.h>

#include <memory>
#include <utility>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

TfRefPtr<Recorder> Recorder::Attach(const SdfLayerHandle &layer) {
  // Read the flag before: SetStateDelegate() loses it in an SdfChangeBlock
  // after an edit.
  const bool dirty = layer->IsDirty();
  // The TfRefPtr owns it: the constructor is private, and a TfRefPtr takes a
  // raw pointer.
  // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
  auto recorder = TfCreateRefPtr(new Recorder);
  layer->SetStateDelegate(recorder);
  if (dirty) {
    recorder->_MarkCurrentStateAsDirty();
  } else {
    recorder->_MarkCurrentStateAsClean();
  }
  return recorder;
}

void Recorder::Start() {
  _edited = false;
  // std::make_unique cannot call the private constructor.
  // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
  _diff.reset(new Diff(_GetLayer()));
}

Diff Recorder::Stop() {
  TF_AXIOM(_diff);
  _diff->Finish();
  Diff diff = std::move(*_diff);
  _diff.reset();
  return diff;
}

bool Recorder::IsRecording() const { return _diff != nullptr; }

bool Recorder::IsAttached() const { return static_cast<bool>(_GetLayer()); }

bool Recorder::WasEdited() const { return _edited; }

void Recorder::Edited() {
  _MarkCurrentStateAsDirty();
  _edited = true;
}

bool Recorder::_IsDirty() { return _dirty; }

void Recorder::_MarkCurrentStateAsClean() { _dirty = false; }

void Recorder::_MarkCurrentStateAsDirty() { _dirty = true; }

void Recorder::_OnSetLayer(const SdfLayerHandle & /*layer*/) {}

void Recorder::Field(const SdfPath &path, const TfToken &field) {
  Edited();
  if (_diff) {
    _diff->RecordField(path, field);
  }
}

void Recorder::Sample(const SdfPath &path, double time) {
  Edited();
  if (_diff) {
    _diff->RecordSample(path, time);
  }
}

void Recorder::_OnSetField(const SdfPath &path, const TfToken &field,
                           const VtValue & /*value*/) {
  Field(path, field);
}

void Recorder::_OnSetField(const SdfPath &path, const TfToken &field,
                           const SdfAbstractDataConstValue & /*value*/) {
  Field(path, field);
}

void Recorder::_OnSetFieldDictValueByKey(const SdfPath &path,
                                         const TfToken &field,
                                         const TfToken & /*keyPath*/,
                                         const VtValue & /*value*/) {
  Field(path, field);
}

void Recorder::_OnSetFieldDictValueByKey(
    const SdfPath &path, const TfToken &field, const TfToken & /*keyPath*/,
    const SdfAbstractDataConstValue & /*value*/) {
  Field(path, field);
}

void Recorder::_OnSetTimeSample(const SdfPath &path, double time,
                                const VtValue & /*value*/) {
  Sample(path, time);
}

void Recorder::_OnSetTimeSample(const SdfPath &path, double time,
                                const SdfAbstractDataConstValue & /*value*/) {
  Sample(path, time);
}

void Recorder::_OnCreateSpec(const SdfPath &path, SdfSpecType /*type*/,
                             bool /*inert*/) {
  Edited();
  if (_diff) {
    _diff->RecordSpec(path);
  }
}

void Recorder::_OnDeleteSpec(const SdfPath &path, bool /*inert*/) {
  Edited();
  if (_diff) {
    _GetLayer()->Traverse(
        path, [this](const SdfPath &spec) { _diff->RecordSpec(spec); });
  }
}

void Recorder::_OnMoveSpec(const SdfPath &oldPath, const SdfPath &newPath) {
  Edited();
  if (_diff) {
    _GetLayer()->Traverse(oldPath, [&](const SdfPath &spec) {
      _diff->RecordSpec(spec);
      // As SdfLayer moves them: the target paths stay.
      _diff->RecordSpec(
          spec.ReplacePrefix(oldPath, newPath, /*fixTargetPaths=*/false));
    });
  }
}

void Recorder::_OnPushChild(const SdfPath &parent, const TfToken &field,
                            const TfToken & /*value*/) {
  Field(parent, field);
}

void Recorder::_OnPushChild(const SdfPath &parent, const TfToken &field,
                            const SdfPath & /*value*/) {
  Field(parent, field);
}

void Recorder::_OnPopChild(const SdfPath &parent, const TfToken &field,
                           const TfToken & /*oldValue*/) {
  Field(parent, field);
}

void Recorder::_OnPopChild(const SdfPath &parent, const TfToken &field,
                           const SdfPath & /*oldValue*/) {
  Field(parent, field);
}

ED_NAMESPACE_CLOSE_SCOPE
