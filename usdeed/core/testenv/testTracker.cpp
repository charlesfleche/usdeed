// The layers of a stage get a recorder, their diffs make one, and the edits
// without a recorder are found.

#include "usdeed/core/context/stage.h"
#include "usdeed/core/context/tracker.h"
#include "usdeed/core/undo/diff.h"
#include "usdeed/core/undo/recorder.h"
#include "usdeed/ed.h"
#include <usdeed/base/context/context.h>

#include <pxr/base/arch/fileSystem.h>
#include <pxr/base/gf/vec2d.h>
#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/errorMark.h>
#include <pxr/base/tf/fileUtils.h>
#include <pxr/base/tf/notice.h>
#include <pxr/base/tf/refPtr.h>
#include <pxr/base/tf/weakBase.h>
#include <pxr/base/tf/weakPtr.h>
#include <pxr/base/tf/weakPtrFacade.h>
#include <pxr/base/vt/array.h>
#include <pxr/pxr.h>
#include <pxr/usd/sdf/assetPath.h>
#include <pxr/usd/sdf/changeBlock.h>
#include <pxr/usd/sdf/declareHandles.h>
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/sdf/layerStateDelegate.h>
#include <pxr/usd/sdf/notice.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/sdf/primSpec.h>
#include <pxr/usd/sdf/reference.h>
#include <pxr/usd/sdf/schema.h>
#include <pxr/usd/sdf/types.h>
#include <pxr/usd/usd/attribute.h>
#include <pxr/usd/usd/clipsAPI.h>
#include <pxr/usd/usd/common.h>
#include <pxr/usd/usd/editContext.h>
#include <pxr/usd/usd/payloads.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/references.h>
#include <pxr/usd/usd/stage.h>
#include <pxr/usd/usd/variantSets.h>

#include <algorithm>
#include <functional>
#include <string>
#include <utility>
#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE

namespace {

using ED_NS::LayersDiff;
using ED_NS::Recorder;
using ED_NS::TrackerState;
using Edit = std::function<void()>;

[[nodiscard]] std::string Text(const SdfLayerHandle &layer) {
  std::string text;
  TF_AXIOM(layer->ExportToString(&text));
  return text;
}

[[nodiscard]] std::vector<std::string>
Texts(const std::vector<SdfLayerHandle> &layers) {
  std::vector<std::string> texts(layers.size());
  std::ranges::transform(layers, texts.begin(), Text);
  return texts;
}

[[nodiscard]] bool HasRecorder(const SdfLayerHandle &layer) {
  return dynamic_cast<Recorder *>(get_pointer(layer->GetStateDelegate())) !=
         nullptr;
}

// For a strong and a weak pointer: a conversion to a weak pointer makes
// clang-analyzer report a leak in OpenUSD.
void Comment(const auto &layer, const std::string &comment) {
  layer->SetComment(comment);
}

// A new file with a prim "/A", the default one.
SdfLayerRefPtr NewLayer(const std::string &path) {
  SdfLayerRefPtr layer = SdfLayer::CreateNew(path);
  TF_AXIOM(layer);
  SdfCreatePrimInLayer(layer, SdfPath("/A"))->SetSpecifier(SdfSpecifierDef);
  layer->SetDefaultPrim(SdfPath("/A").GetNameToken());
  TF_AXIOM(layer->Save());
  return layer;
}

// NOLINTBEGIN(misc-non-private-member-variables-in-classes): the
// members are what the tests use.
struct Fixture final {
  ED_NS::Context ctx;
  UsdStageWeakPtr stage = ED_NS::GetValidStage(ctx);
  TrackerState &tracker = ctx.Get<TrackerState>();
  SdfLayerHandle root = stage->GetRootLayer();

  [[nodiscard]] TrackerState::Record Record(const Edit &edit) const {
    // cppcheck takes Context::Get() for a temporary: it returns a reference to
    // a state that the context keeps.
    // cppcheck-suppress danglingTempReference
    tracker.Start();
    edit();
    // As above.
    // cppcheck-suppress danglingTempReference
    return tracker.Stop();
  }

  [[nodiscard]] bool Misses(const Edit &edit) const {
    return Record(edit).missed;
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// Records `edit`, then undoes and redoes it in all the `layers`.
LayersDiff Check(const Fixture &fixture,
                 const std::vector<SdfLayerHandle> &layers, const Edit &edit) {
  const auto before = Texts(layers);
  auto record = fixture.Record(edit);
  TF_AXIOM(!record.missed);
  TF_AXIOM(!record.diff.IsEmpty());
  const auto after = Texts(layers);
  TF_AXIOM(before != after);
  for (int i = 0; i < 2; ++i) {
    TF_AXIOM(record.diff.CanUndo() && record.diff.Undo());
    TF_AXIOM(Texts(layers) == before);
    TF_AXIOM(record.diff.CanRedo() && record.diff.Redo());
    TF_AXIOM(Texts(layers) == after);
  }
  return record.diff;
}

void TestJoinAndLeave(const std::string &dir) {
  const SdfLayerRefPtr material = NewLayer(dir + "/material.usda");
  const SdfLayerRefPtr asset = NewLayer(dir + "/asset.usda");
  asset->InsertSubLayerPath(material->GetIdentifier());
  TF_AXIOM(asset->Save());
  const SdfLayerRefPtr payload = NewLayer(dir + "/payload.usda");
  const SdfLayerRefPtr variant = NewLayer(dir + "/variant.usda");
  const SdfLayerRefPtr empty = SdfLayer::CreateNew(dir + "/empty.usda");
  const SdfLayerRefPtr nested = SdfLayer::CreateNew(dir + "/nested.usda");
  const SdfLayerRefPtr block = NewLayer(dir + "/block.usda");

  const Fixture fixture;
  TF_AXIOM(HasRecorder(fixture.root));
  TF_AXIOM(HasRecorder(fixture.stage->GetSessionLayer()));
  const UsdPrim prim = fixture.stage->DefinePrim(SdfPath("/R"));

  // A reference, and an edit of the referenced layers just after.
  Check(fixture, {fixture.root, asset, material}, [&] {
    TF_AXIOM(prim.GetReferences().AddReference(asset->GetIdentifier()));
    Comment(asset, "asset");
    Comment(material, "material");
  });
  TF_AXIOM(HasRecorder(asset) && HasRecorder(material));

  // A payload, unloaded and loaded again.
  const UsdPrim loaded = fixture.stage->DefinePrim(SdfPath("/P"));
  TF_AXIOM(loaded.GetPayloads().AddPayload(payload->GetIdentifier()));
  Check(fixture, {payload}, [&] { Comment(payload, "one"); });
  loaded.Unload();
  TF_AXIOM(fixture.Misses([&] { Comment(payload, "unloaded"); }));
  loaded.Load();
  Check(fixture, {payload}, [&] { Comment(payload, "two"); });

  // A reference in a variant.
  const UsdPrim varying = fixture.stage->DefinePrim(SdfPath("/V"));
  auto set = varying.GetVariantSets().AddVariantSet("k");
  TF_AXIOM(set.AddVariant("on") && set.AddVariant("off"));
  TF_AXIOM(set.SetVariantSelection("on"));
  {
    const UsdEditContext context(set.GetVariantEditContext());
    TF_AXIOM(varying.GetReferences().AddReference(variant->GetIdentifier()));
  }
  Check(fixture, {variant}, [&] { Comment(variant, "variant"); });

  // An empty sublayer of the stage, and of a referenced layer: no prim changes.
  Check(fixture, {fixture.root, empty}, [&] {
    fixture.root->InsertSubLayerPath(empty->GetIdentifier());
    Comment(empty, "empty");
  });
  Check(fixture, {asset, nested}, [&] {
    asset->InsertSubLayerPath(nested->GetIdentifier());
    Comment(nested, "nested");
  });

  // A reference made in a change block.
  Check(fixture, {fixture.root}, [&] {
    const SdfChangeBlock changes;
    SdfCreatePrimInLayer(fixture.root, SdfPath("/B"))
        ->GetReferenceList()
        .Prepend(SdfReference(block->GetIdentifier()));
  });
  TF_AXIOM(HasRecorder(block));
  // In the same block, the edit of the new layer comes before its recorder.
  const SdfLayerRefPtr late = NewLayer(dir + "/late.usda");
  TF_AXIOM(fixture.Misses([&] {
    const SdfChangeBlock changes;
    SdfCreatePrimInLayer(fixture.root, SdfPath("/C"))
        ->GetReferenceList()
        .Prepend(SdfReference(late->GetIdentifier()));
    Comment(late, "late");
  }));
  // A layer that leaves during a record keeps its record until the end.
  Check(fixture, {fixture.root, asset}, [&] {
    Comment(asset, "before it leaves");
    TF_AXIOM(prim.GetReferences().ClearReferences());
    Comment(asset, "after it left");
  });
  TF_AXIOM(fixture.Misses([&] { Comment(asset, "gone"); }));
}

void TestManyLayers() {
  const Fixture fixture;
  const SdfLayerRefPtr strong = SdfLayer::CreateAnonymous("strong");
  const SdfLayerRefPtr weak = SdfLayer::CreateAnonymous("weak");
  SdfLayerRefPtr other = SdfLayer::CreateAnonymous("other");
  fixture.root->InsertSubLayerPath(strong->GetIdentifier());
  fixture.root->InsertSubLayerPath(weak->GetIdentifier());
  fixture.root->InsertSubLayerPath(other->GetIdentifier());
  const SdfLayerHandle session = fixture.stage->GetSessionLayer();
  const std::vector<SdfLayerHandle> layers{fixture.root, session, strong, weak,
                                           other};
  const SdfPath path("/P");
  TF_AXIOM(SdfCreatePrimInLayer(weak, path));

  // Edits that move between two sublayers, the session layer, and an other
  // sublayer.
  LayersDiff first = Check(fixture, layers, [&] {
    weak->RemoveRootPrim(weak->GetPrimAtPath(path));
    TF_AXIOM(SdfCreatePrimInLayer(strong, path));
    {
      const UsdEditContext context(fixture.stage, session);
      TF_AXIOM(fixture.stage->OverridePrim(path).SetActive(false));
    }
    Comment(other, "one");
  });
  const auto middle = Texts(layers);
  TF_AXIOM(first.Undo());
  TF_AXIOM(first.Redo());

  // One layer changed: none is undone.
  Comment(other, "foreign");
  const auto foreign = Texts(layers);
  TF_AXIOM(!first.CanUndo() && !first.Undo());
  // Undo() and Redo() edit the layers, which cppcheck does not see.
  // cppcheck-suppress knownConditionTrueFalse
  TF_AXIOM(Texts(layers) == foreign);
  Comment(other, "one");
  TF_AXIOM(first.Undo());
  Comment(other, "foreign");
  TF_AXIOM(!first.CanRedo() && !first.Redo());
  other->EraseField(SdfPath::AbsoluteRootPath(), SdfFieldKeys->Comment);
  TF_AXIOM(first.Redo());
  // As above, for Redo().
  // cppcheck-suppress knownConditionTrueFalse
  TF_AXIOM(Texts(layers) == middle);

  // Changes that cancel each other leave nothing.
  Comment(fixture.root, "base");
  TF_AXIOM(fixture
               .Record([&] {
                 Comment(fixture.root, "there");
                 Comment(fixture.root, "base");
               })
               .diff.IsEmpty());
  TF_AXIOM(fixture.Record([] {}).diff.IsEmpty());

  // The diff keeps its layers, also one that left the stage.
  fixture.root->RemoveSubLayerPath(2);
  const SdfLayerHandle kept = other;
  other = nullptr;
  TF_AXIOM(kept);
  TF_AXIOM(first.Undo() && first.Redo());
}

// Edits a layer again from a notice about an edit of this layer.
// NOLINTBEGIN(cppcoreguidelines-non-private-member-variables-in-classes,misc-non-private-member-variables-in-classes):
// the members are what the tests use.
class Listener final : public TfWeakBase {
public:
  SdfLayerHandle layer;

  void OnLayersDidChange(const SdfNotice::LayersDidChange & /*notice*/) {
    Edit();
  }
  void OnInfoDidChange(const SdfNotice::LayerInfoDidChange & /*notice*/) {
    Edit();
  }
  void OnDirtinessChanged(const SdfNotice::LayerDirtinessChanged & /*notice*/) {
    Edit();
  }

private:
  void Edit() {
    if (static_cast<bool>(layer) && !_editing) {
      _editing = true;
      layer->SetDocumentation(layer->GetDocumentation() + "x");
      _editing = false;
    }
  }

  bool _editing = false;
};
// NOLINTEND(cppcoreguidelines-non-private-member-variables-in-classes,misc-non-private-member-variables-in-classes)

// The notices of these edits come before the ones of the edit that they follow.
// All is recorded.
void TestEditsInNotices() {
  // The order of the listeners of a notice is not documented: register before
  // and after the tracker.
  for (const int method : {0, 1, 2}) {
    for (const bool before : {true, false}) {
      Listener listener;
      const auto registerListener = [&] {
        const auto self = TfCreateWeakPtr(&listener);
        if (method == 0) {
          TfNotice::Register(self, &Listener::OnLayersDidChange);
        } else if (method == 1) {
          TfNotice::Register(self, &Listener::OnInfoDidChange);
        } else {
          TfNotice::Register(self, &Listener::OnDirtinessChanged);
        }
      };
      if (before) {
        registerListener();
      }
      // It makes the tracker.
      const Fixture fixture;
      if (!before) {
        registerListener();
      }
      // OpenUSD refuses an edit of a layer of the stage in a notice of the
      // layers. This one leaves the stage during the record, so it keeps its
      // recorder until the end.
      const SdfLayerRefPtr layer = SdfLayer::CreateAnonymous();
      TF_AXIOM(!fixture.Misses([&] {
        fixture.root->InsertSubLayerPath(layer->GetIdentifier());
        fixture.root->RemoveSubLayerPath(0);
        listener.layer = layer;
        Comment(layer, "comment");
      }));
      TF_AXIOM(!layer->GetDocumentation().empty());
    }
  }
}

// The stage opens a layer of value clips when it first reads a value of it, and
// sends no notice.
void TestValueClips(const std::string &dir) {
  const std::string clip = dir + "/clip.usda";
  const std::string manifest = dir + "/manifest.usda";
  for (const auto &[path, attribute] :
       {std::pair{clip, "double x.timeSamples = {\n 0: 1,\n }"},
        std::pair{manifest, "double x"}}) {
    const SdfLayerRefPtr layer = SdfLayer::CreateNew(path);
    TF_AXIOM(layer->ImportFromString(std::string("#usda 1.0\ndef \"A\"\n{\n") +
                                     attribute + "\n}\n"));
    TF_AXIOM(layer->Save());
  }

  const Fixture fixture;
  const UsdPrim prim = fixture.stage->DefinePrim(SdfPath("/M"));
  const UsdAttribute clipped =
      prim.CreateAttribute(TfToken("x"), SdfValueTypeNames->Double);
  UsdClipsAPI clips(prim);
  TF_AXIOM(clips.SetClipAssetPaths(VtArray<SdfAssetPath>{SdfAssetPath(clip)}));
  TF_AXIOM(clips.SetClipManifestAssetPath(SdfAssetPath(manifest)));
  TF_AXIOM(clips.SetClipPrimPath("/A"));
  TF_AXIOM(clips.SetClipActive(VtVec2dArray{GfVec2d(0, 0)}));
  TF_AXIOM(!SdfLayer::Find(clip));

  double value = 0;
  TF_AXIOM(clipped.Get(&value, 0.0) && value == 1.0);
  const SdfLayerHandle opened = SdfLayer::Find(clip);
  TF_AXIOM(opened);
  TF_AXIOM(!fixture.Misses([&] { Comment(opened, "clip"); }));
}

void TestMissed(const std::string &dir) {
  const Fixture fixture;
  const SdfLayerRefPtr layer = NewLayer(dir + "/missed.usda");

  // Without a recorder. Edits outside of a record do not count.
  TF_AXIOM(fixture.Misses([&] { Comment(layer, "missed"); }));
  Comment(layer, "outside");
  TF_AXIOM(!fixture.Misses([] {}));
  fixture.root->InsertSubLayerPath(layer->GetIdentifier());
  TF_AXIOM(!fixture.Misses([&] { Comment(layer, "recorded"); }));

  // A new name and a reload of the same content are not edits.
  TF_AXIOM(layer->Save());
  TF_AXIOM(!fixture.Misses([&] { TF_AXIOM(layer->Reload(true)); }));
  TF_AXIOM(
      !fixture.Misses([&] { layer->SetIdentifier(dir + "/renamed.usda"); }));

  // A binary layer streams its data: Clear() replaces it without the delegate.
  TF_AXIOM(NewLayer(dir + "/binary.usdc"));
  const SdfLayerRefPtr binary = SdfLayer::FindOrOpen(dir + "/binary.usdc");
  TF_AXIOM(binary && binary->StreamsData());
  fixture.root->InsertSubLayerPath(binary->GetIdentifier());
  TF_AXIOM(fixture.Misses([&] { binary->Clear(); }));

  // An other delegate replaces the recorder, during a record, then before one.
  // An other layer: the renamed one left the stage.
  const SdfLayerRefPtr replaced = NewLayer(dir + "/replaced.usda");
  fixture.root->InsertSubLayerPath(replaced->GetIdentifier());
  TF_AXIOM(HasRecorder(replaced));
  TF_AXIOM(fixture.Misses([&] {
    replaced->SetStateDelegate(SdfSimpleLayerStateDelegate::New());
    Comment(replaced, "other delegate");
  }));
  TF_AXIOM(fixture.Misses([&] { Comment(replaced, "still"); }));
  TF_AXIOM(!HasRecorder(replaced));

  // A layer that leaves the stage and is destroyed is forgotten.
  SdfLayerRefPtr gone = SdfLayer::CreateAnonymous("gone");
  fixture.root->InsertSubLayerPath(gone->GetIdentifier(), 0);
  // Find() and not a weak pointer: clang-analyzer takes its test after the
  // last strong one for a use of freed memory.
  const std::string identifier = gone->GetIdentifier();
  gone = nullptr;
  TF_AXIOM(SdfLayer::Find(identifier));
  fixture.root->RemoveSubLayerPath(0);
  TF_AXIOM(!SdfLayer::Find(identifier));
  TF_AXIOM(!fixture.Misses([] {}));
}

} // namespace

int main() {
  const TfErrorMark mark;
  const std::string dir = ArchMakeTmpSubdir(ArchGetTmpDir(), "testTracker");
  TF_AXIOM(!dir.empty());
  TestJoinAndLeave(dir);
  TestManyLayers();
  TestValueClips(dir);
  TestMissed(dir);
  TestEditsInNotices();
  TfRmTree(dir);
  TF_AXIOM(mark.IsClean());
}
