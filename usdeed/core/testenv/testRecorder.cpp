// The diff of one layer. Most cases compare the text of the layer after undo,
// redo, and undo again.

#include "usdeed/core/undo/diff.h"
#include "usdeed/core/undo/recorder.h"
#include "usdeed/ed.h"

#include <pxr/base/arch/fileSystem.h>
#include <pxr/base/gf/vec3d.h>
#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/errorMark.h>
#include <pxr/base/tf/refPtr.h>
#include <pxr/base/tf/token.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>
#include <pxr/usd/sdf/abstractData.h>
#include <pxr/usd/sdf/attributeSpec.h>
#include <pxr/usd/sdf/changeBlock.h>
#include <pxr/usd/sdf/declareHandles.h>
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/sdf/layerStateDelegate.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/sdf/primSpec.h>
#include <pxr/usd/sdf/relationshipSpec.h>
#include <pxr/usd/sdf/schema.h>
#include <pxr/usd/sdf/types.h>
#include <pxr/usd/usd/attribute.h>
#include <pxr/usd/usd/common.h>
#include <pxr/usd/usd/namespaceEditor.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/relationship.h>
#include <pxr/usd/usd/stage.h>
#include <pxr/usd/usd/variantSets.h>
#include <pxr/usd/usdGeom/sphere.h>
#include <pxr/usd/usdGeom/xformCommonAPI.h>

#include <functional>
#include <string>
#include <utility>
#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE

namespace {

using ED_NS::Diff;
using ED_NS::Recorder;
using Edit = std::function<void()>;

// The numbers of this file are values that the tests write and read.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

[[nodiscard]] std::string Text(const SdfLayerHandle &layer) {
  std::string text;
  TF_AXIOM(layer->ExportToString(&text));
  return text;
}

// The format of the layers of the fixtures.
std::string &Format() {
  static std::string format;
  return format;
}

// NOLINTBEGIN(misc-non-private-member-variables-in-classes): the
// members are what the tests use.
struct Fixture final {
  UsdStageRefPtr owner = UsdStage::Open(SdfLayer::CreateAnonymous(Format()));
  // Made here: clang-analyzer reports a leak in OpenUSD where the first weak
  // pointer of an object is made in a function that it follows.
  UsdStageWeakPtr stage = owner;
  SdfLayerHandle layer = stage->GetRootLayer();
  TfRefPtr<Recorder> recorder = Recorder::Attach(layer);

  [[nodiscard]] Diff Record(const Edit &edit) const {
    recorder->Start();
    edit();
    return recorder->Stop();
  }

  [[nodiscard]] SdfPrimSpecHandle Prim(const char *path) const {
    return SdfCreatePrimInLayer(layer, SdfPath(path));
  }

  [[nodiscard]] SdfAttributeSpecHandle Attribute(const char *prim,
                                                 const char *name) const {
    return SdfAttributeSpec::New(Prim(prim), name, SdfValueTypeNames->Double);
  }

  void Remove(const char *path) const {
    TF_AXIOM(stage->RemovePrim(SdfPath(path)));
  }

  void SetSample(const char *path, double time, double value) const {
    layer->SetTimeSample(SdfPath(path), time, value);
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// Undo, redo, undo, redo: `diff` goes from `before` to the current text.
void CheckRoundTrip(Diff &diff, const SdfLayerHandle &layer,
                    const std::string &before) {
  const std::string after = Text(layer);
  for (int i = 0; i < 2; ++i) {
    TF_AXIOM(diff.CanUndo());
    TF_AXIOM(diff.Undo());
    TF_AXIOM(Text(layer) == before);
    TF_AXIOM(diff.CanRedo());
    TF_AXIOM(diff.Redo());
    TF_AXIOM(Text(layer) == after);
  }
}

Diff Check(const Fixture &fixture, const Edit &edit) {
  const std::string before = Text(fixture.layer);
  Diff diff = fixture.Record(edit);
  // A diff can also hold what the text does not show, such as an empty list.
  TF_AXIOM(!diff.IsEmpty() || Text(fixture.layer) == before);
  CheckRoundTrip(diff, fixture.layer, before);
  return diff;
}

// Two records, merged.
Diff CheckMerge(const Fixture &fixture, const Edit &first, const Edit &second) {
  const std::string before = Text(fixture.layer);
  Diff diff = fixture.Record(first);
  diff.Merge(fixture.Record(second));
  CheckRoundTrip(diff, fixture.layer, before);
  return diff;
}

void TestUsdEdits() {
  const Fixture fixture;
  const SdfPath path("/A/S");
  Check(fixture, [&] {
    auto sphere = UsdGeomSphere::Define(fixture.stage, path);
    TF_AXIOM(sphere.GetRadiusAttr().Set(2.0));
    TF_AXIOM(UsdGeomXformCommonAPI(sphere).SetTranslate(GfVec3d(1, 2, 3)));
    TF_AXIOM(sphere.GetRadiusAttr().Set(5.0, 1.0));
    TF_AXIOM(sphere.GetRadiusAttr().Set(6.0, 2.0));
  });
  const UsdGeomSphere sphere(fixture.stage->GetPrimAtPath(path));
  // Samples that change, appear, and disappear.
  Check(fixture, [&] {
    TF_AXIOM(sphere.GetRadiusAttr().Set(7.0, 1.0));
    TF_AXIOM(sphere.GetRadiusAttr().Set(8.0, 3.0));
    TF_AXIOM(sphere.GetRadiusAttr().ClearAtTime(2.0));
  });
  Check(fixture, [&] { TF_AXIOM(sphere.GetPrim().SetActive(false)); });
  TF_AXIOM(!sphere.GetPrim().IsActive());

  Diff rename = Check(fixture, [&] {
    UsdNamespaceEditor editor(fixture.stage);
    TF_AXIOM(editor.MovePrimAtPath(SdfPath("/A"), SdfPath("/C")));
    TF_AXIOM(editor.ApplyEdits());
    fixture.SetSample("/C/S.radius", 4.0, 9.0);
  });
  // The stage follows the undo.
  TF_AXIOM(rename.Undo());
  TF_AXIOM(fixture.stage->GetPrimAtPath(path));
  TF_AXIOM(!fixture.stage->GetPrimAtPath(SdfPath("/C")));
  TF_AXIOM(rename.Redo());

  // A sample that is set, then the attribute is removed.
  Check(fixture, [&] {
    fixture.SetSample("/C/S.radius", 1.0, 10.0);
    fixture.Remove("/C");
  });
}

// The path of a variant, /A{k=on}, does not start with the one of its variant
// set, /A{k=}, but it is deleted with it.
void TestVariantSet() {
  const Fixture fixture;
  const UsdPrim prim = fixture.stage->DefinePrim(SdfPath("/A"));
  Check(fixture, [&] {
    TF_AXIOM(prim.GetVariantSets().AddVariantSet("k").AddVariant("on"));
  });
}

// A crate layer computes the specs of the targets and the connections, and
// their lists of children, from targetPaths and connectionPaths.
void TestTargets() {
  for (const bool remove : {false, true}) {
    for (const bool merged : {false, true}) {
      const Fixture fixture;
      const UsdPrim prim = fixture.stage->DefinePrim(SdfPath("/A"));
      const auto relationship = prim.CreateRelationship(TfToken("r"));
      const auto attribute =
          prim.CreateAttribute(TfToken("x"), SdfValueTypeNames->Double);
      const Edit add = [&] {
        TF_AXIOM(relationship.AddTarget(SdfPath("/B")));
        TF_AXIOM(attribute.AddConnection(SdfPath("/B.y")));
      };
      const Edit then = [&] {
        if (remove) {
          fixture.Remove("/A");
        } else {
          TF_AXIOM(fixture.Prim("/A")->SetName("C"));
        }
      };
      if (merged) {
        CheckMerge(fixture, add, then);
      } else {
        Check(fixture, [&] {
          add();
          then();
        });
      }
    }
  }
}

void TestSdfEdits() {
  const Fixture fixture;
  Check(fixture, [&] {
    const SdfChangeBlock block;
    for (int i = 0; i < 20; ++i) {
      const std::string path = "/B/S" + std::to_string(i);
      auto prim = fixture.Prim(path.c_str());
      prim->SetSpecifier(SdfSpecifierDef);
      prim->SetTypeName("Sphere");
      auto radius =
          SdfAttributeSpec::New(prim, "radius", SdfValueTypeNames->Double);
      TF_AXIOM(radius->SetDefaultValue(VtValue(1.0 * i)));
    }
  });
  // With children, properties, and a target.
  auto relationship = SdfRelationshipSpec::New(fixture.Prim("/B/S1"), "rel");
  relationship->GetTargetPathList().Prepend(SdfPath("/B/S2"));
  // A rename moves them, with their target specs.
  Check(fixture, [&] { TF_AXIOM(fixture.Prim("/B")->SetName("M")); });
  Check(fixture, [&] { fixture.Remove("/M"); });
  // Variants.
  Check(fixture, [&] {
    TF_AXIOM(SdfCreatePrimInLayer(fixture.layer, SdfPath("/V{set=one}Child")));
  });
  Check(fixture, [&] { TF_AXIOM(fixture.Prim("/V")->SetName("N")); });
  Check(fixture, [&] { fixture.Remove("/N"); });

  Check(fixture,
        [&] { TF_AXIOM(fixture.layer->ImportFromString("#usda 1.0\n")); });
  Check(fixture, [&] {
    TF_AXIOM(fixture.layer->ImportFromString(
        "#usda 1.0\ndef Cube \"X\" { double size.timeSamples = {1: 2}\n}\n"));
  });
  Check(fixture, [&] { fixture.layer->Clear(); });
}

void TestSameRecord() {
  const Fixture fixture;
  fixture.Attribute("/A", "x")->SetDefaultValue(VtValue(1.0));
  fixture.Prim("/A/B")->SetComment("b");
  fixture.SetSample("/A.x", 1.0, 2.0);

  // Made and deleted: nothing changed.
  TF_AXIOM(Check(fixture, [&] {
             TF_AXIOM(fixture.Prim("/New/Child"));
             fixture.Remove("/New");
           }).IsEmpty());
  // Set and set back.
  TF_AXIOM(Check(fixture, [&] {
             fixture.Prim("/A")->SetActive(false);
             fixture.Prim("/A")->ClearActive();
             fixture.SetSample("/A.x", 1.0, 3.0);
             fixture.SetSample("/A.x", 1.0, 2.0);
           }).IsEmpty());
  // Deleted, and made again as before: nothing changed.
  const std::string text = Text(fixture.layer);
  TF_AXIOM(Check(fixture, [&] {
             fixture.Remove("/A");
             TF_AXIOM(fixture.layer->ImportFromString(text));
           }).IsEmpty());
  // Deleted, and made again with other values.
  Check(fixture, [&] {
    fixture.Remove("/A");
    fixture.Prim("/A/C")->SetComment("c");
    fixture.Attribute("/A", "x")->SetDefaultValue(VtValue(5.0));
  });
  // An other type of spec at the same path.
  fixture.SetSample("/A.x", 1.0, 2.0);
  Check(fixture, [&] {
    auto prim = fixture.Prim("/A");
    prim->RemoveProperty(fixture.layer->GetPropertyAtPath(SdfPath("/A.x")));
    TF_AXIOM(SdfRelationshipSpec::New(prim, "x"));
  });
}

void TestMerge() {
  const Fixture fixture;
  fixture.Attribute("/A", "x")->SetDefaultValue(VtValue(1.0));
  const char *xPath = "/A.x";

  // Values, and specs.
  CheckMerge(
      fixture, [&] { fixture.Prim("/A")->SetComment("one"); },
      [&] {
        fixture.Prim("/A")->SetComment("two");
        fixture.Prim("/A")->SetActive(false);
        TF_AXIOM(fixture.Prim("/D"));
      });
  // Samples, then other samples.
  CheckMerge(
      fixture, [&] { fixture.SetSample(xPath, 1.0, 1.0); },
      [&] {
        fixture.SetSample(xPath, 1.0, 2.0);
        fixture.SetSample(xPath, 2.0, 3.0);
      });
  // Samples, then the whole field.
  CheckMerge(
      fixture, [&] { fixture.SetSample(xPath, 3.0, 1.0); },
      [&] { fixture.Remove("/A"); });
  // The whole field, then samples.
  CheckMerge(
      fixture, [&] { TF_AXIOM(fixture.Attribute("/A", "x")); },
      [&] { fixture.SetSample(xPath, 1.0, 1.0); });
  // All the samples are erased, then the prim.
  CheckMerge(
      fixture, [&] { fixture.layer->EraseTimeSample(SdfPath(xPath), 1.0); },
      [&] { fixture.Remove("/A"); });
  // A rename, then an edit, and a rename back.
  TF_AXIOM(fixture.Attribute("/A", "x"));
  CheckMerge(
      fixture, [&] { TF_AXIOM(fixture.Prim("/A")->SetName("E")); },
      [&] { fixture.Prim("/E")->SetComment("e"); });
  CheckMerge(
      fixture, [&] { fixture.Remove("/E"); },
      [&] { TF_AXIOM(fixture.Prim("/E")); });
  // Made and deleted, and set and set back: nothing changed.
  TF_AXIOM(CheckMerge(
               fixture,
               [&] {
                 TF_AXIOM(fixture.Prim("/F"));
                 fixture.Prim("/E")->SetActive(false);
               },
               [&] {
                 fixture.Remove("/F");
                 fixture.Prim("/E")->ClearActive();
               })
               .IsEmpty());
}

// Edits that only the delegate has: OpenUSD calls them in rare cases.
void TestDelegate() {
  const Fixture fixture;
  TF_AXIOM(fixture.Prim("/A"));
  const SdfPath path("/A");
  const TfToken names("testNames");
  const TfToken paths("testPaths");
  const TfToken &data = SdfFieldKeys->CustomData;
  const TfToken key("key");
  const auto delegate = fixture.layer->GetStateDelegate();
  const double one = 1.0;
  const SdfAbstractDataConstTypedValue<double> value(&one);

  Diff diff = fixture.Record([&] {
    delegate->PushChild(path, names, TfToken("a"));
    delegate->PushChild(path, names, TfToken("b"));
    delegate->PopChild(path, names, TfToken("b"));
    delegate->PushChild(path, paths, SdfPath("/a"));
    delegate->PushChild(path, paths, SdfPath("/b"));
    delegate->PopChild(path, paths, SdfPath("/b"));
    delegate->SetFieldDictValueByKey(path, data, key, VtValue(1.0));
    delegate->SetFieldDictValueByKey(path, data, key, value);
    delegate->SetField(path, SdfFieldKeys->Comment, value);
    delegate->SetTimeSample(path, 1.0, value);
    delegate->SetTimeSample(path, 2.0, VtValue(2.0));
  });
  const auto all = [&] {
    return std::vector<VtValue>{
        fixture.layer->GetField(path, names),
        fixture.layer->GetField(path, paths),
        fixture.layer->GetField(path, data),
        fixture.layer->GetField(path, SdfFieldKeys->Comment),
        fixture.layer->GetField(path, SdfFieldKeys->TimeSamples)};
  };
  const auto after = all();
  TF_AXIOM(diff.Undo());
  TF_AXIOM(all() == std::vector<VtValue>(after.size()));
  TF_AXIOM(diff.Redo());
  TF_AXIOM(all() == after);
}

// An edit between the record and the undo: nothing changes.
// The names of the parameters say which edit comes first.
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
void CheckConflict(const Fixture &fixture, const Edit &edit,
                   const Edit &other) {
  Diff diff = fixture.Record(edit);
  other();
  const std::string text = Text(fixture.layer);
  TF_AXIOM(!diff.CanUndo());
  TF_AXIOM(!diff.Undo());
  TF_AXIOM(Text(fixture.layer) == text);
}

void TestConflicts() {
  const Fixture fixture;
  fixture.Attribute("/A", "x")->SetDefaultValue(VtValue(1.0));
  fixture.SetSample("/A.x", 1.0, 1.0);

  // A prim that was removed.
  CheckConflict(
      fixture, [&] { TF_AXIOM(fixture.Prim("/Z")); },
      [&] { fixture.Remove("/Z"); });
  CheckConflict(
      fixture, [&] { fixture.Prim("/Y")->SetActive(false); },
      [&] { fixture.Remove("/Y"); });
  // A prim that was made again.
  TF_AXIOM(fixture.Prim("/W"));
  CheckConflict(
      fixture, [&] { fixture.Remove("/W"); },
      [&] { TF_AXIOM(fixture.Prim("/W")); });
  // A new sibling, a new child, and a new property.
  CheckConflict(
      fixture, [&] { TF_AXIOM(fixture.Prim("/V")); },
      [&] { TF_AXIOM(fixture.Prim("/U")); });
  CheckConflict(
      fixture, [&] { TF_AXIOM(fixture.Prim("/T")); },
      [&] { TF_AXIOM(fixture.Prim("/T/C")); });
  CheckConflict(
      fixture, [&] { TF_AXIOM(fixture.Prim("/S")); },
      [&] { fixture.Prim("/S")->SetComment("s"); });
  // An other type of spec, with the same value: only the type differs.
  TF_AXIOM(fixture.Attribute("/A", "y"));
  CheckConflict(
      fixture,
      [&] {
        fixture.layer->GetPropertyAtPath(SdfPath("/A.y"))->SetComment("y");
      },
      [&] {
        auto prim = fixture.Prim("/A");
        prim->RemoveProperty(fixture.layer->GetPropertyAtPath(SdfPath("/A.y")));
        auto relationship = SdfRelationshipSpec::New(prim, "y");
        TF_AXIOM(relationship);
        relationship->SetComment("y");
      });
  // Other values.
  CheckConflict(
      fixture, [&] { fixture.Prim("/A")->SetComment("mine"); },
      [&] { fixture.Prim("/A")->SetComment("other"); });
  CheckConflict(
      fixture, [&] { fixture.SetSample("/A.x", 1.0, 2.0); },
      [&] { fixture.SetSample("/A.x", 1.0, 3.0); });

  // The same before a redo.
  Diff diff = fixture.Record([&] { TF_AXIOM(fixture.Prim("/R")); });
  TF_AXIOM(diff.Undo());
  TF_AXIOM(fixture.Prim("/Q"));
  const std::string text = Text(fixture.layer);
  TF_AXIOM(!diff.CanRedo());
  TF_AXIOM(!diff.Redo());
  // Redo() can edit the layer, which cppcheck does not see.
  // cppcheck-suppress knownConditionTrueFalse
  TF_AXIOM(Text(fixture.layer) == text);

  Diff locked = fixture.Record([&] { fixture.Prim("/A")->SetActive(false); });
  fixture.layer->SetPermissionToEdit(false);
  TF_AXIOM(!locked.Undo());
  fixture.layer->SetPermissionToEdit(true);
  TF_AXIOM(locked.Undo());
}

void TestFileLayer() {
  const std::string path = ArchMakeTmpFileName("testRecorder", ".usda");
  SdfLayerRefPtr layer = SdfLayer::CreateNew(path);
  TF_AXIOM(layer && !layer->IsDirty());

  // A recorder keeps the dirty flag, also in a change block.
  TF_AXIOM(Recorder::Attach(layer));
  TF_AXIOM(!layer->IsDirty());
  TF_AXIOM(SdfCreatePrimInLayer(layer, SdfPath("/A")));
  TF_AXIOM(layer->IsDirty());
  TF_AXIOM(Recorder::Attach(layer));
  TF_AXIOM(layer->IsDirty());
  TF_AXIOM(layer->Save());
  TF_AXIOM(!layer->IsDirty());
  TfRefPtr<Recorder> recorder;
  {
    const SdfChangeBlock block;
    TF_AXIOM(SdfCreatePrimInLayer(layer, SdfPath("/B")));
    recorder = Recorder::Attach(layer);
    TF_AXIOM(layer->IsDirty());
  }
  TF_AXIOM(layer->IsDirty());

  TF_AXIOM(layer->Save());
  recorder->Start();
  TF_AXIOM(SdfCreatePrimInLayer(layer, SdfPath("/C")));
  Diff diff = recorder->Stop();
  TF_AXIOM(layer->Save());
  TF_AXIOM(diff.Undo());
  TF_AXIOM(layer->IsDirty());

  // Reload goes back to the file.
  const std::string edited = Text(layer);
  recorder->Start();
  TF_AXIOM(layer->Reload());
  Diff reload = recorder->Stop();
  TF_AXIOM(!reload.IsEmpty());
  CheckRoundTrip(reload, layer, edited);

  // A clean layer stays clean, when it gets its recorder in a change block
  // that edited an other layer.
  TF_AXIOM(layer->Save());
  {
    const SdfChangeBlock block;
    const SdfLayerRefPtr other = SdfLayer::CreateAnonymous();
    other->SetComment("edited");
    TF_AXIOM(Recorder::Attach(layer));
    TF_AXIOM(!layer->IsDirty());
    recorder = Recorder::Attach(layer);
  }
  TF_AXIOM(!layer->IsDirty());

  // Neither the recorder nor a diff that is gone keeps the layer.
  diff = reload;
  TF_AXIOM(layer->GetStateDelegate() == recorder);
  {
    // They take the diffs, to destroy them at the end of the block.
    // cppcheck-suppress unreadVariable
    const Diff last = std::move(diff);
    // cppcheck-suppress unreadVariable
    const Diff other = std::move(reload);
  }
  layer = nullptr;
  TF_AXIOM(!SdfLayer::Find(path));
  TF_AXIOM(ArchUnlinkFile(path.c_str()) == 0);
}

// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

} // namespace

int main() {
  const TfErrorMark mark;
  for (const char *format : {".usda", ".usdc"}) {
    Format() = format;
    TestUsdEdits();
    TestVariantSet();
    TestTargets();
    TestSdfEdits();
    TestSameRecord();
    TestMerge();
    TestDelegate();
    TestConflicts();
  }
  TestFileLayer();
  TF_AXIOM(mark.IsClean());
}
