#pragma once

#include "usdeed/core/undo/diff.h"
#include "usdeed/ed.h"
#include <pxr/pxr.h>

#include <pxr/base/tf/refPtr.h>
#include <pxr/base/tf/token.h>
#include <pxr/base/vt/value.h>
#include <pxr/usd/sdf/layerStateDelegate.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/sdf/types.h>

#include <memory>

ED_NAMESPACE_OPEN_SCOPE

// The state delegate of one layer. OpenUSD calls it before each edit of the
// layer, then does the edit itself. Between Start() and Stop(), it reads the
// old values. It also holds the dirty flag of the layer, as the default
// delegate.
class Recorder final : public PXR_NS::SdfLayerStateDelegateBase {
public:
  // Makes a recorder the state delegate of `layer`.
  [[nodiscard]] static PXR_NS::TfRefPtr<Recorder>
  Attach(const PXR_NS::SdfLayerHandle &layer);

  void Start();
  // The changes since Start().
  [[nodiscard]] Diff Stop();
  [[nodiscard]] bool IsRecording() const;

  // False when an other delegate replaced this one.
  [[nodiscard]] bool IsAttached() const;
  // True if the layer was edited through this delegate since Start().
  [[nodiscard]] bool WasEdited() const;

  // Protected, as in the base class: an override keeps the access.
protected:
  // OpenUSD gives these names to the functions to override.
  // NOLINTBEGIN(bugprone-reserved-identifier)
  bool _IsDirty() override;
  void _MarkCurrentStateAsClean() override;
  void _MarkCurrentStateAsDirty() override;
  void _OnSetLayer(const PXR_NS::SdfLayerHandle &layer) override;

  void _OnSetField(const PXR_NS::SdfPath &path, const PXR_NS::TfToken &field,
                   const PXR_NS::VtValue &value) override;
  void _OnSetField(const PXR_NS::SdfPath &path, const PXR_NS::TfToken &field,
                   const PXR_NS::SdfAbstractDataConstValue &value) override;
  void _OnSetFieldDictValueByKey(const PXR_NS::SdfPath &path,
                                 const PXR_NS::TfToken &field,
                                 const PXR_NS::TfToken &keyPath,
                                 const PXR_NS::VtValue &value) override;
  void _OnSetFieldDictValueByKey(
      const PXR_NS::SdfPath &path, const PXR_NS::TfToken &field,
      const PXR_NS::TfToken &keyPath,
      const PXR_NS::SdfAbstractDataConstValue &value) override;
  void _OnSetTimeSample(const PXR_NS::SdfPath &path, double time,
                        const PXR_NS::VtValue &value) override;
  void
  _OnSetTimeSample(const PXR_NS::SdfPath &path, double time,
                   const PXR_NS::SdfAbstractDataConstValue &value) override;
  void _OnCreateSpec(const PXR_NS::SdfPath &path, PXR_NS::SdfSpecType type,
                     bool inert) override;
  void _OnDeleteSpec(const PXR_NS::SdfPath &path, bool inert) override;
  void _OnMoveSpec(const PXR_NS::SdfPath &oldPath,
                   const PXR_NS::SdfPath &newPath) override;
  void _OnPushChild(const PXR_NS::SdfPath &parent, const PXR_NS::TfToken &field,
                    const PXR_NS::TfToken &value) override;
  void _OnPushChild(const PXR_NS::SdfPath &parent, const PXR_NS::TfToken &field,
                    const PXR_NS::SdfPath &value) override;
  void _OnPopChild(const PXR_NS::SdfPath &parent, const PXR_NS::TfToken &field,
                   const PXR_NS::TfToken &oldValue) override;
  void _OnPopChild(const PXR_NS::SdfPath &parent, const PXR_NS::TfToken &field,
                   const PXR_NS::SdfPath &oldValue) override;
  // NOLINTEND(bugprone-reserved-identifier)

private:
  Recorder() = default;

  // Each edit makes the layer dirty.
  void Edited();
  void Field(const PXR_NS::SdfPath &path, const PXR_NS::TfToken &field);
  void Sample(const PXR_NS::SdfPath &path, double time);

  bool _dirty = false;
  bool _edited = false;
  // Only between Start() and Stop(). It holds the layer: keeping it longer is a
  // cycle, and the layer is then never destroyed.
  std::unique_ptr<Diff> _diff;
};

ED_NAMESPACE_CLOSE_SCOPE
