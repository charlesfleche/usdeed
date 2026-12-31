// The UI tests: Dear ImGui Test Engine clicks in the panels of the app, and the
// tests check the state of the editor. Only the ED_UI_TESTS build has this
// file. It does nothing unless the environment variable USDEED_UI_TESTS is
// true.

#include "usdeed/core/action/transform.h"
#include "usdeed/core/context/selection.h"
#include "usdeed/core/context/stage.h"
#include "usdeed/core/context/tool.h"
#include "usdeed/core/context/ui.h"
#include "usdeed/core/context/viewport.h"
#include "usdeed/core/panel/numbers.h"
#include "usdeed/core/tool/gizmo.h"
#include "usdeed/core/tool/measurement.h"

#include "usdeed/ed.h"
#include <usdeed/base/context/context.h>
#include <usdeed/base/context/manager.h>
#include <usdeed/base/system/registry.h>
#include <usdeed/base/system/system.h>
#include <usdeed/base/tool/base.h>
#include <usdeed/base/tool/registry.h>

#include <pxr/base/gf/frustum.h>
#include <pxr/base/gf/matrix4d.h>
#include <pxr/base/gf/plane.h>
#include <pxr/base/gf/ray.h>
#include <pxr/base/gf/vec2d.h>
#include <pxr/base/gf/vec2i.h>
#include <pxr/base/tf/diagnostic.h>
#include <pxr/base/tf/getenv.h>
#include <pxr/base/tf/registryManager.h>
#include <pxr/imaging/garch/glApi.h>
#include <pxr/pxr.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/timeCode.h>
// TraverseAll returns a UsdPrimRange by value: misc-include-cleaner does not
// see this use.
#include <pxr/usd/sdf/types.h>
#include <pxr/usd/usd/inherits.h>
#include <pxr/usd/usd/primRange.h> // IWYU pragma: keep
#include <pxr/usd/usdGeom/cylinder_1.h>
#include <pxr/usd/usdGeom/metrics.h>
#include <pxr/usd/usdGeom/pointInstancer.h>
#include <pxr/usd/usdGeom/tokens.h>
#include <pxr/usd/usdGeom/xform.h>
#include <pxr/usd/usdGeom/xformCommonAPI.h>

#include "usdeed/core/context/action.h"
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_internal.h>
#include <imgui_te_context.h>
#include <imgui_te_engine.h>
#include <imgui_te_exporters.h>
#include <imgui_te_internal.h>
#include <pxr/base/arch/fileSystem.h>
#include <pxr/base/gf/vec3d.h>
#include <pxr/base/gf/vec3f.h>
#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/fileUtils.h>
#include <pxr/base/tf/stringUtils.h>
#include <pxr/base/tf/token.h>
#include <pxr/base/tf/type.h>
#include <pxr/base/vt/value.h>
#include <pxr/usd/usdGeom/sphere.h>
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/command/stack.h>

#include <GLFW/glfw3.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <memory>
#include <numbers>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

namespace {

// NeedsInput for the first of these parameters that has no value, or nothing.
[[nodiscard]] std::optional<ActionResult>
NeedsInputFor(const ActionBase &action, std::initializer_list<TfToken> names) {
  const auto *unset = std::ranges::find_if(names, [&](const TfToken &name) {
    return action.FindParameter(name)->GetValue().IsEmpty();
  });
  if (unset == names.end()) {
    return std::nullopt;
  }
  return ActionResult{.status = ActionStatus::NeedsInput,
                      .message = "there is no value for " + unset->GetString()};
}

} // namespace

// What no action of the app has: an adjustable action that needs a value, with
// one parameter of each type. Only the UI tests declare its type. It writes its
// values in the comment of the root layer, and fails when "Fail" is checked.
class UiTestAction final : public ActionBase {
public:
  UiTestAction() {
    AddParameter({.name = TfToken("name"),
                  .text = "Name",
                  .type = TfType::Find<std::string>()});
    AddParameter({.name = TfToken("fail"),
                  .text = "Fail",
                  .defaultValue = VtValue(false)});
    AddParameter(
        {.name = TfToken("count"),
         .text = "Count",
         .defaultValue = VtValue(1),
         // NOLINTNEXTLINE(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
         .hard = {.min = 0, .max = 10}});
    AddParameter({.name = TfToken("offset"),
                  .text = "Offset",
                  .defaultValue = VtValue(GfVec3d(0.0))});
    AddParameter({.name = TfToken("other"),
                  .text = "Other",
                  .defaultValue = VtValue(1.0F)});
  }
  [[nodiscard]] static bool CanExecute(Context & /*ctx*/) { return true; }

  ActionResult Execute(Context &ctx) override {
    if (auto needs = NeedsInputFor(*this, {TfToken("name")})) {
      return *needs;
    }
    GetValidStage(ctx)->GetRootLayer()->SetComment(
        Get<std::string>(TfToken("name")) + " " +
        std::to_string(Get<int>(TfToken("count"))) + " " +
        TfStringify(Get<GfVec3d>(TfToken("offset"))));
    return Get<bool>(TfToken("fail"))
               ? ActionResult{.status = ActionStatus::Failed,
                              .message = "the test fails"}
               : ActionResult{.status = ActionStatus::Adjustable};
  }
};

// A value of a type without a widget, that the action needs.
class UiNoWidgetAction final : public ActionBase {
public:
  UiNoWidgetAction() {
    AddParameter({.name = TfToken("other"),
                  .text = "Other",
                  .type = TfType::Find<float>()});
  }
  [[nodiscard]] static bool CanExecute(Context & /*ctx*/) { return true; }

  ActionResult Execute(Context &ctx) override {
    if (auto needs = NeedsInputFor(*this, {TfToken("other")})) {
      return *needs;
    }
    GetValidStage(ctx)->GetRootLayer()->SetComment("ran");
    return {.status = ActionStatus::Done};
  }
};

// A value of each type with a widget, without a default: the panel shows the
// zero of the type, inside the hard limits.
class UiUnsetAction final : public ActionBase {
public:
  UiUnsetAction() {
    AddParameter({.name = TfToken("flag"),
                  .text = "Flag",
                  .type = TfType::Find<bool>()});
    AddParameter({.name = TfToken("least"),
                  .text = "Least",
                  .type = TfType::Find<int>(),
                  .hard = {.min = 2}});
    AddParameter({.name = TfToken("most"),
                  .text = "Most",
                  .type = TfType::Find<double>(),
                  .hard = {.max = -1}});
    AddParameter({.name = TfToken("point"),
                  .text = "Point",
                  .type = TfType::Find<GfVec3d>()});
  }
  [[nodiscard]] static bool CanExecute(Context & /*ctx*/) { return true; }

  ActionResult Execute(Context &ctx) override {
    if (auto needs =
            NeedsInputFor(*this, {TfToken("flag"), TfToken("least"),
                                  TfToken("most"), TfToken("point")})) {
      return *needs;
    }
    GetValidStage(ctx)->GetRootLayer()->SetComment(
        TfStringify(Get<bool>(TfToken("flag"))) + " " +
        std::to_string(Get<int>(TfToken("least"))) + " " +
        TfStringify(Get<double>(TfToken("most"))) + " " +
        TfStringify(Get<GfVec3d>(TfToken("point"))));
    return {.status = ActionStatus::Done};
  }
};

// What UiTestTool does, and what it saw.
struct ToolProbe final {
  int updates = 0;
  // The mouse of the viewport.
  int presses = 0;
  int holds = 0;
  int releases = 0;
  // The pick of the scene at the last press.
  std::optional<SceneHit> hit;

  // The tool keeps each press.
  bool usePress = false;
  // The tool draws it over the scene.
  std::optional<ToolMesh> mesh;
  // The pixels of the last frame, the scene and the meshes of the tool without
  // the panels: RGB, from the bottom row.
  std::vector<std::uint8_t> pixels;
};

namespace {

[[nodiscard]] ToolProbe &Probe() {
  static ToolProbe probe;
  return probe;
}

// ImGui calls it while it draws, before its first panel.
void ReadPixels(const ImDrawList * /*list*/, const ImDrawCmd * /*command*/) {
  const GfVec2i size = ContextManager::GetInstance()
                           .GetCurrentContext()
                           .Get<UiState>()
                           .GetFramebufferSize();
  Probe().pixels.resize(static_cast<std::size_t>(size[0]) *
                        static_cast<std::size_t>(size[1]) * 3);
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  glReadPixels(0, 0, size[0], size[1], GL_RGB, GL_UNSIGNED_BYTE,
               Probe().pixels.data());
}

// The red, green and blue of a pixel that ReadPixels() read, with row 0 at the
// bottom.
[[nodiscard]] std::array<int, 3> PixelAt(int column, int row) {
  const int width = ContextManager::GetInstance()
                        .GetCurrentContext()
                        .Get<UiState>()
                        .GetFramebufferSize()[0];
  const auto first = 3 * static_cast<std::size_t>((row * width) + column);
  return {Probe().pixels[first], Probe().pixels[first + 1],
          Probe().pixels[first + 2]};
}

} // namespace

// A tool that records what it gets. Only the UI tests declare its type.
class UiTestTool final : public ToolBase {
public:
  void Update(Context &ctx) override {
    auto &probe = Probe();
    ++probe.updates;
    auto &viewport = ctx.Get<ViewportState>();
    const auto &mouse = viewport.GetMouse();
    probe.holds += mouse.held ? 1 : 0;
    probe.releases += mouse.released ? 1 : 0;
    if (mouse.pressed) {
      ++probe.presses;
      probe.hit = viewport.PickScene();
      if (probe.usePress) {
        viewport.UsePress();
      }
    }
    if (probe.mesh) {
      viewport.SetMesh(SdfPath("/UiTool"), *probe.mesh);
      ImGui::GetBackgroundDrawList()->AddCallback(&ReadPixels, nullptr);
    }
  }
};

namespace {

[[nodiscard]] Context &CurrentContext() {
  return ContextManager::GetInstance().GetCurrentContext();
}

// The GuiFunc of each test. It runs before the panels draw. FrameText sets
// Bool1. SkipViewport, and the test of an empty framebuffer, set Bool2. The
// test of the Measure tool sets Int1 to read the pixels. The engine clears them
// for each test.
void BeforePanels(ImGuiTestContext *test) {
  if (test->GenericVars.Bool2) {
    CurrentContext().Get<UiState>().GetFramebufferSize() = GfVec2i(0, 0);
  }
  if (std::exchange(test->GenericVars.Bool1, false)) {
    ImGui::LogToClipboard();
  }
  if (test->GenericVars.Int1 != 0) {
    ImGui::GetBackgroundDrawList()->AddCallback(&ReadPixels, nullptr);
  }
}

// All the text that the panels draw in one frame. The text of a panel has no
// item that the engine can find, so ImGui logs it to the clipboard, which is
// one of the engine while a test runs.
[[nodiscard]] std::string FrameText(ImGuiTestContext *test) {
  ImGui::SetClipboardText("");
  test->GenericVars.Bool1 = true;
  // A test resumes just before the end of a frame: the next frame is logged,
  // and the clipboard is set at its end.
  test->Yield(2);
  // Null if the window closed during the test: the engine then has no
  // clipboard.
  const char *text = ImGui::GetClipboardText();
  return text != nullptr ? text : "";
}

// The first line of `text` that contains `part`, or nothing.
// The parameters read as in the name of the function.
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
[[nodiscard]] std::string LineWith(const std::string &text,
                                   const std::string &part) {
  std::istringstream lines(text);
  for (std::string line; std::getline(lines, line);) {
    if (line.find(part) != std::string::npos) {
      return line;
    }
  }
  return {};
}

[[nodiscard]] std::vector<std::string> CylinderPaths() {
  std::vector<std::string> paths;
  for (const auto &prim : GetValidStage(CurrentContext())->TraverseAll()) {
    if (prim.IsA<UsdGeomCylinder_1>()) {
      paths.push_back(prim.GetPath().GetString());
    }
  }
  return paths;
}

[[nodiscard]] std::string RootLayerText() {
  std::string text;
  GetValidStage(CurrentContext())->GetRootLayer()->ExportToString(&text);
  return text;
}

[[nodiscard]] ActionState &Actions() {
  return CurrentContext().Get<ActionState>();
}

// The number of spheres of the stage with this radius.
[[nodiscard]] int Spheres(double radius) {
  int count = 0;
  for (const auto &prim : GetValidStage(CurrentContext())->TraverseAll()) {
    double value = 0;
    if (prim.IsA<UsdGeomSphere>() &&
        UsdGeomSphere(prim).GetRadiusAttr().Get(&value) && value == radius) {
      ++count;
    }
  }
  return count;
}

// Undoes until the root layer is `text` again, so that a test leaves nothing on
// the stage.
void UndoTo(const std::string &text) {
  while (RootLayerText() != text && Actions().GetCommandStack().CanUndo()) {
    static_cast<void>(Actions().Undo());
  }
}

// Without a click: a click takes frames, which are slow with ASan.
void Undo(int count) {
  for (int i = 0; i < count; ++i) {
    static_cast<void>(Actions().Undo());
  }
}

[[nodiscard]] bool IsDisabled(ImGuiTestContext *test, const char *ref) {
  return (test->ItemInfo(ref).ItemFlags & ImGuiItemFlags_Disabled) != 0;
}

// Not ItemExists(): the engine keeps an item for some frames after its last
// one.
[[nodiscard]] bool DialogShown(ImGuiTestContext *test) {
  test->Yield(2);
  const ImGuiWindow *window = ImGui::FindWindowByName("###Parameters");
  return window != nullptr && window->WasActive;
}

// The viewport draws nothing in the rest of this test: it is most of the time
// of a frame with ASan. For the tests that check only the state: the others
// draw what the actions make.
void SkipViewport(ImGuiTestContext *test) { test->GenericVars.Bool2 = true; }

// The checks of the Test Engine are macros that return from the test, and the
// numbers are the values of the tests.
// NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,readability-function-cognitive-complexity,cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

void RegisterDialogTests(ImGuiTestEngine *engine) {
  // First: it empties the stage, so that the frames of the next tests are
  // cheap.
  ImGuiTest *test = IM_REGISTER_TEST(engine, "dialog", "disabled_actions");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    SkipViewport(ctx);
    while (Actions().GetCommandStack().CanUndo()) {
      static_cast<void>(Actions().Undo());
    }
    ctx->Yield(2);
    IM_CHECK(IsDisabled(ctx, "//Actions/Undo"));
    IM_CHECK(IsDisabled(ctx, "//Demo/Undo"));
    IM_CHECK(!IsDisabled(ctx, "//Actions/Redo"));
    ctx->ItemClick("//Actions/Redo");
    IM_CHECK(!IsDisabled(ctx, "//Actions/Undo"));

    // A disabled button does nothing: the active action stays.
    ctx->ItemClick("//Actions/Add Sphere");
    ctx->ItemClick("//Actions/Redo");
    IM_CHECK(DialogShown(ctx));
    ctx->ItemClick("//Actions/Undo");
  };

  test = IM_REGISTER_TEST(engine, "dialog", "updates_radius");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    SkipViewport(ctx);
    const auto before = RootLayerText();
    ctx->ItemClick("//Actions/Add Sphere");
    // A typed value, then a drag: the release of the mouse does not end the
    // run.
    ctx->ItemInputValue("//###Parameters/Radius", 1.5F);
    IM_CHECK_EQ(Spheres(1.5), 1);
    const auto typed = RootLayerText();
    ctx->ItemDragWithDelta("//###Parameters/Radius", ImVec2(40.0F, 0.0F));
    IM_CHECK(RootLayerText() != typed);
    ctx->ItemInputValue("//###Parameters/Radius", 2.5F);
    IM_CHECK_EQ(Spheres(2.5), 1);
    // One entry holds all of them.
    ctx->ItemClick("//Actions/Undo");
    IM_CHECK(RootLayerText() == before);
  };

  test = IM_REGISTER_TEST(engine, "dialog", "ends_with_its_run");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    SkipViewport(ctx);
    const auto before = RootLayerText();
    const char *radius = "//###Parameters/Radius";

    // Close.
    ctx->ItemClick("//Actions/Add Sphere");
    IM_CHECK(ctx->ItemExists(radius));
    ctx->WindowClose("//###Parameters");
    IM_CHECK(!DialogShown(ctx));
    IM_CHECK(Actions().GetActive() == nullptr);

    // Undo removes all, and Redo restores the last version, without the
    // dialog.
    ctx->ItemClick("//Actions/Add Sphere");
    const auto added = RootLayerText();
    ctx->ItemInputValue(radius, 1.5F);
    const auto updated = RootLayerText();
    IM_CHECK(updated != added);
    ctx->ItemClick("//Actions/Undo");
    IM_CHECK(!DialogShown(ctx));
    ctx->ItemClick("//Actions/Redo");
    IM_CHECK(RootLayerText() == updated);
    IM_CHECK(!DialogShown(ctx));

    // An other action.
    ctx->ItemClick("//Actions/Add Sphere");
    ctx->ItemClick("//Actions/Add cylinders");
    IM_CHECK(!DialogShown(ctx));

    // Also without a button.
    ctx->ItemClick("//Actions/Add Sphere");
    IM_CHECK(Actions().Undo() == ActionStatus::Done);
    IM_CHECK(!DialogShown(ctx));

    // An edit from outside of what it edited.
    ctx->ItemClick("//Actions/Add Sphere");
    IM_CHECK(DialogShown(ctx));
    const auto stage = GetValidStage(CurrentContext());
    const SdfPath outside("/UiOutside");
    IM_CHECK(static_cast<bool>(stage->DefinePrim(outside)));
    IM_CHECK(!DialogShown(ctx));
    IM_CHECK(stage->RemovePrim(outside));

    UndoTo(before);
    IM_CHECK(RootLayerText() == before);
  };

  test = IM_REGISTER_TEST(engine, "demo", "creates_spheres");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    SkipViewport(ctx);
    const auto before = RootLayerText();
    const int twos = Spheres(2.0);
    ctx->ItemClick("//Demo/Create Sphere");
    IM_CHECK(DialogShown(ctx));
    // An other action: its panel, with its values.
    ctx->ItemClick("//Demo/Create Sphere (2m)");
    IM_CHECK(DialogShown(ctx));
    IM_CHECK_EQ(Spheres(2.0), twos + 1);
    ctx->ItemClick("//Demo/Undo");
    IM_CHECK_EQ(Spheres(2.0), twos);
    ctx->ItemClick("//Demo/Redo");
    IM_CHECK_EQ(Spheres(2.0), twos + 1);
    UndoTo(before);
    IM_CHECK(RootLayerText() == before);
  };

  test = IM_REGISTER_TEST(engine, "dialog", "runs_after_input");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    SkipViewport(ctx);
    const auto before = RootLayerText();
    const auto comment = [] {
      return GetValidStage(CurrentContext())->GetRootLayer()->GetComment();
    };
    const char *action = "//Actions/ed::UiTestAction";

    // Nothing is edited before the input, and the message says what it needs.
    ctx->ItemClick(action);
    IM_CHECK(ctx->ItemExists("//###Parameters/Name"));
    IM_CHECK(ctx->ItemExists("//###Parameters/Count"));
    IM_CHECK(!LineWith(FrameText(ctx), "there is no value for name").empty());
    ctx->ItemClick("//###Parameters/Cancel");
    IM_CHECK(!DialogShown(ctx));
    IM_CHECK(RootLayerText() == before);

    // Only "Run" executes, not a change.
    ctx->ItemClick(action);
    ctx->ItemInputValue("//###Parameters/Name", "n");
    IM_CHECK(RootLayerText() == before);
    ctx->ItemClick("//###Parameters/Run");
    IM_CHECK_STR_EQ(comment().c_str(), "n 1 (0, 0, 0)");

    // Then it is adjustable, with a widget for each type. A typed value goes to
    // the hard limits.
    // The engine keeps the button for some frames.
    ctx->Yield(5);
    IM_CHECK(!ctx->ItemExists("//###Parameters/Run"));
    ctx->ItemInputValue("//###Parameters/Count", 100);
    IM_CHECK_STR_EQ(comment().c_str(), "n 10 (0, 0, 0)");
    ctx->ItemInputValue("//###Parameters/Offset/$$0", 2);
    IM_CHECK_STR_EQ(comment().c_str(), "n 10 (2, 0, 0)");
    ctx->ItemInputValue("//###Parameters/Name", "m");
    IM_CHECK_STR_EQ(comment().c_str(), "m 10 (2, 0, 0)");
    IM_CHECK(!LineWith(FrameText(ctx), "Other: no widget").empty());

    // A failure keeps the value of the user, and shows the message.
    ctx->ItemClick("//###Parameters/Fail");
    IM_CHECK_STR_EQ(comment().c_str(), "m 10 (2, 0, 0)");
    IM_CHECK((ctx->ItemInfo("//###Parameters/Fail").StatusFlags &
              ImGuiItemStatusFlags_Checked) != 0);
    IM_CHECK(!LineWith(FrameText(ctx), "the test fails").empty());

    ctx->WindowClose("//###Parameters");
    IM_CHECK(!DialogShown(ctx));
    UndoTo(before);
    IM_CHECK(RootLayerText() == before);

    // Without a widget, a value stays empty: "Run" asks again.
    ctx->ItemClick("//Actions/ed::UiNoWidgetAction");
    ctx->ItemClick("//###Parameters/Run");
    IM_CHECK(DialogShown(ctx));
    IM_CHECK(RootLayerText() == before);
    ctx->ItemClick("//###Parameters/Cancel");

    // "Run" gives the values as the panel shows them.
    ctx->ItemClick("//Actions/ed::UiUnsetAction");
    ctx->ItemClick("//###Parameters/Run");
    IM_CHECK_STR_EQ(comment().c_str(), "false 2 -1 (0, 0, 0)");
    IM_CHECK(!DialogShown(ctx));
    UndoTo(before);
  };
}

// The row of the hierarchy of a root prim. Its label has a "/", which the
// engine takes for a separator without the "\\".
[[nodiscard]] std::string Row(const std::string &name) {
  return "//Hierarchy/Hierarchy/\\/" + name;
}

[[nodiscard]] SdfPathSet Selected() {
  return CurrentContext().Get<SelectionState>().GetIncludedPathSet();
}

// Ctrl+click on the row of a prim in the hierarchy.
void CtrlClickRow(ImGuiTestContext *test, const std::string &name) {
  test->KeyDown(ImGuiMod_Ctrl);
  test->ItemClick(Row(name).c_str());
  test->KeyUp(ImGuiMod_Ctrl);
}

void RegisterSelectionTests(ImGuiTestEngine *engine) {
  ImGuiTest *test = IM_REGISTER_TEST(engine, "hierarchy", "selects");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    SkipViewport(ctx);
    const auto before = RootLayerText();
    const auto stage = GetValidStage(CurrentContext());
    // Not actions: they are not in the undo stack.
    const SdfPath first("/UiFirst");
    const SdfPath second("/UiSecond");
    IM_CHECK(static_cast<bool>(stage->DefinePrim(first)));
    IM_CHECK(static_cast<bool>(stage->DefinePrim(second)));
    ctx->Yield(2);

    // A selection closes the dialog of the last run.
    ctx->ItemClick("//Actions/Add Sphere");
    IM_CHECK(DialogShown(ctx));
    ctx->ItemClick(Row("UiFirst").c_str());
    IM_CHECK(!DialogShown(ctx));
    IM_CHECK(Selected() == SdfPathSet{first});

    ctx->KeyDown(ImGuiMod_Ctrl);
    ctx->ItemClick(Row("UiSecond").c_str());
    IM_CHECK(Selected() == (SdfPathSet{first, second}));
    ctx->ItemClick(Row("UiFirst").c_str());
    IM_CHECK(Selected() == SdfPathSet{second});
    ctx->KeyUp(ImGuiMod_Ctrl);
    ctx->ItemClick(Row("UiFirst").c_str());
    IM_CHECK(Selected() == SdfPathSet{first});

    ctx->ItemClick("//Actions/Undo");
    IM_CHECK(Selected() == SdfPathSet{second});
    ctx->ItemClick("//Actions/Redo");
    IM_CHECK(Selected() == SdfPathSet{first});

    // The four selections, and the sphere.
    Undo(5);
    IM_CHECK(Selected().empty());
    IM_CHECK(stage->RemovePrim(first));
    IM_CHECK(stage->RemovePrim(second));
    IM_CHECK(RootLayerText() == before);
  };
}

// Clicks in the viewport, away from all the panels.
void ClickViewport(ImGuiTestContext *test, const ImVec2 &position) {
  test->MouseMoveToPos(position);
  test->MouseClick();
  test->Yield(2);
}

void RegisterActivateTests(ImGuiTestEngine *engine) {
  ImGuiTest *test = IM_REGISTER_TEST(engine, "hierarchy", "activates");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    SkipViewport(ctx);
    const auto before = RootLayerText();
    const auto stage = GetValidStage(CurrentContext());
    const SdfPath first("/UiFirst");
    const SdfPath second("/UiSecond");
    IM_CHECK(static_cast<bool>(stage->DefinePrim(first)));
    IM_CHECK(static_cast<bool>(stage->DefinePrim(second)));
    const auto active = [&](const SdfPath &path) {
      return stage->GetPrimAtPath(path).IsActive();
    };
    ctx->Yield(2);
    ctx->ItemClick(Row("UiFirst").c_str());

    // The control of an other row: the selection does not change.
    const auto toggle = Row("UiSecond") + "/##active";
    ctx->ItemClick(toggle.c_str());
    IM_CHECK(!active(second));
    IM_CHECK(active(first));
    IM_CHECK(Selected() == SdfPathSet{first});
    // The row of the inactive prim stays.
    ctx->ItemClick(toggle.c_str());
    IM_CHECK(active(second));

    // All the selected prims at once, from the demo panel.
    CtrlClickRow(ctx, "UiSecond");
    ctx->ItemClick("//Demo/Toggle Active");
    IM_CHECK(!active(first) && !active(second));
    ctx->ItemClick("//Demo/Toggle Active");
    IM_CHECK(active(first) && active(second));

    // The four toggles, and the two selections.
    Undo(6);
    IM_CHECK(stage->RemovePrim(first));
    IM_CHECK(stage->RemovePrim(second));
    IM_CHECK(RootLayerText() == before);
  };
}

void RegisterViewportTests(ImGuiTestEngine *engine) {
  ImGuiTest *test = IM_REGISTER_TEST(engine, "viewport", "selects");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    // Nothing left of the earlier tests is in front.
    while (Actions().GetCommandStack().CanUndo()) {
      static_cast<void>(Actions().Undo());
    }
    const auto before = RootLayerText();
    const auto stage = GetValidStage(CurrentContext());
    // The camera looks at the origin, which is at the center of the window. A
    // click on nothing: high above it.
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    const ImVec2 center(size.x * 0.5F, size.y * 0.5F);
    const ImVec2 nothing(size.x * 0.5F, size.y * 0.05F);
    const SdfPath sphere("/UiSphere");
    IM_CHECK(static_cast<bool>(UsdGeomSphere::Define(stage, sphere)));
    ctx->Yield(2);

    ClickViewport(ctx, center);
    IM_CHECK(Selected() == SdfPathSet{sphere});
    ctx->KeyDown(ImGuiMod_Ctrl);
    ClickViewport(ctx, nothing);
    IM_CHECK(Selected() == SdfPathSet{sphere});
    ClickViewport(ctx, center);
    IM_CHECK(Selected().empty());
    ClickViewport(ctx, center);
    IM_CHECK(Selected() == SdfPathSet{sphere});
    ctx->KeyUp(ImGuiMod_Ctrl);
    ClickViewport(ctx, nothing);
    IM_CHECK(Selected().empty());

    // Not a click: a drag.
    ctx->MouseMoveToPos(center);
    ctx->MouseDragWithDelta(ImVec2(40.0F, 0.0F));
    ctx->Yield(2);
    IM_CHECK(Selected().empty());
    // Nor a drag whose last move is in the frame of the release, after a
    // selection.
    ClickViewport(ctx, center);
    ctx->MouseMoveToPos(center);
    ctx->MouseDown();
    ctx->Inputs->MousePosValue = nothing;
    ctx->Inputs->MouseButtonsValue = 0;
    ctx->Yield(2);
    IM_CHECK(Selected() == SdfPathSet{sphere});
    ClickViewport(ctx, nothing);
    // Nor a press on a panel that is released in the viewport.
    ctx->MouseMove("//Actions/Undo");
    ctx->MouseDown();
    ctx->MouseMoveToPos(center);
    ctx->MouseUp();
    ctx->Yield(2);
    IM_CHECK(Selected().empty());

    // The six selections.
    Undo(6);
    IM_CHECK(stage->RemovePrim(sphere));
    IM_CHECK(RootLayerText() == before);
  };

  // An instance selects a path of the instance or the instancer, not one in a
  // prototype.
  test = IM_REGISTER_TEST(engine, "viewport", "selects_instances");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    const auto before = RootLayerText();
    const auto stage = GetValidStage(CurrentContext());
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    const ImVec2 center(size.x * 0.5F, size.y * 0.5F);

    const SdfPath source("/_UiClass");
    IM_CHECK(static_cast<bool>(stage->CreateClassPrim(source)));
    IM_CHECK(static_cast<bool>(
        UsdGeomSphere::Define(stage, source.AppendChild(TfToken("Ball")))));
    const UsdPrim instance =
        UsdGeomXform::Define(stage, SdfPath("/UiI")).GetPrim();
    IM_CHECK(instance.GetInherits().AddInherit(source));
    IM_CHECK(instance.SetInstanceable(true));
    ctx->Yield(2);
    ClickViewport(ctx, center);
    IM_CHECK(Selected() == SdfPathSet{instance.GetPath()});
    Undo(1);
    IM_CHECK(stage->RemovePrim(instance.GetPath()));
    IM_CHECK(stage->RemovePrim(source));

    const SdfPath instancerPath("/UiP");
    auto instancer = UsdGeomPointInstancer::Define(stage, instancerPath);
    const SdfPath ball = instancerPath.AppendChild(TfToken("Ball"));
    IM_CHECK(static_cast<bool>(UsdGeomSphere::Define(stage, ball)));
    IM_CHECK(instancer.CreatePrototypesRel().AddTarget(ball));
    instancer.CreateProtoIndicesAttr().Set(VtIntArray{0});
    instancer.CreatePositionsAttr().Set(VtVec3fArray{GfVec3f(0.0F)});
    ctx->Yield(2);
    ClickViewport(ctx, center);
    IM_CHECK(Selected() == SdfPathSet{instancerPath});
    Undo(1);
    IM_CHECK(stage->RemovePrim(instancerPath));
    IM_CHECK(RootLayerText() == before);
  };
}

void RegisterStageTests(ImGuiTestEngine *engine) {
  // With the viewport: its engine holds the old stage until its next draw.
  ImGuiTest *test = IM_REGISTER_TEST(engine, "stage", "new");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    const auto current = [] { return CurrentContext().GetId(); };
    ctx->ItemClick("//Actions/Add Sphere");
    const auto old = current();
    const auto before = RootLayerText();

    ctx->ItemClick("//Actions/New Stage");
    IM_CHECK(!LineWith(FrameText(ctx), "unsaved changes").empty());
    ctx->ItemClick("//###Parameters/Cancel");
    IM_CHECK(!DialogShown(ctx));
    IM_CHECK_EQ(current(), old);
    IM_CHECK(RootLayerText() == before);

    // A box that is not checked does not discard: "Run" asks again.
    ctx->ItemClick("//Actions/New Stage");
    ctx->ItemClick("//###Parameters/Run");
    IM_CHECK(DialogShown(ctx));
    IM_CHECK_EQ(current(), old);
    ctx->ItemClick("//###Parameters/Discard unsaved changes");
    IM_CHECK_EQ(current(), old);
    ctx->ItemClick("//###Parameters/Run");
    ctx->Yield(2);
    IM_CHECK(current() != old);
    IM_CHECK(!DialogShown(ctx));
    IM_CHECK(CylinderPaths().empty());
    IM_CHECK_EQ(Spheres(0.5), 0);
    IM_CHECK(!Actions().GetCommandStack().CanUndo());
    IM_CHECK(IsDisabled(ctx, "//Actions/Undo"));
    IM_CHECK(LineWith(FrameText(ctx), "/Sphere1").empty());
  };

  test = IM_REGISTER_TEST(engine, "stage", "save");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    SkipViewport(ctx);
    const std::string dir = ArchMakeTmpSubdir(ArchGetTmpDir(), "uiTests");
    IM_CHECK(!dir.empty());
    const std::string file = dir + "/stage.usda";
    const auto root = [] {
      return GetValidStage(CurrentContext())->GetRootLayer();
    };
    ctx->ItemClick("//Actions/Add Sphere");

    // The first save asks for the path, and keeps it after a failure.
    ctx->ItemClick("//Actions/Save Stage");
    ctx->ItemInputValue("//###Parameters/Path (.usda)",
                        (file + ".txt").c_str());
    ctx->ItemClick("//###Parameters/Run");
    IM_CHECK(DialogShown(ctx));
    IM_CHECK(root()->IsAnonymous());
    ctx->ItemInputValue("//###Parameters/Path (.usda)", file.c_str());
    ctx->ItemClick("//###Parameters/Run");
    IM_CHECK(!DialogShown(ctx));
    IM_CHECK(TfPathExists(file));
    IM_CHECK(!root()->IsDirty());

    // The next one asks nothing, nor does New Stage after it.
    ctx->ItemClick("//Actions/Undo");
    IM_CHECK(root()->IsDirty());
    ctx->ItemClick("//Actions/Save Stage");
    IM_CHECK(!DialogShown(ctx));
    IM_CHECK(!root()->IsDirty());
    const auto saved = CurrentContext().GetId();
    ctx->ItemClick("//Actions/New Stage");
    ctx->Yield(2);
    IM_CHECK(CurrentContext().GetId() != saved);
    TfRmTree(dir);
  };
}

void RegisterToolTests(ImGuiTestEngine *engine) {
  ImGuiTest *test = IM_REGISTER_TEST(engine, "tools", "activates");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    SkipViewport(ctx);
    const char *button = "//Tools/ed::UiTestTool";
    const auto active = [] {
      return CurrentContext().Get<ToolState>().GetActiveType();
    };
    IM_CHECK(active().IsUnknown());

    ctx->ItemClick(button);
    IM_CHECK(active() == TfType::Find<UiTestTool>());
    // Once in each frame.
    const int updates = Probe().updates;
    const int frame = ImGui::GetFrameCount();
    ctx->Yield(3);
    IM_CHECK_EQ(Probe().updates - updates, ImGui::GetFrameCount() - frame);

    // A click on the active tool turns it off.
    ctx->ItemClick(button);
    IM_CHECK(active().IsUnknown());
  };

  // ImGui gets the mouse first, then the active tool, then the selection.
  test = IM_REGISTER_TEST(engine, "tools", "gets_the_mouse");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    const auto stage = GetValidStage(CurrentContext());
    const SdfPath sphere("/UiSphere");
    IM_CHECK(static_cast<bool>(UsdGeomSphere::Define(stage, sphere)));
    const auto before = RootLayerText();
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    const ImVec2 center(size.x * 0.5F, size.y * 0.5F);
    const ImVec2 nothing(size.x * 0.5F, size.y * 0.05F);
    Probe() = {};
    ctx->ItemClick("//Tools/ed::UiTestTool");
    // The press on the panel was not for the tool.
    IM_CHECK_EQ(Probe().presses, 0);
    IM_CHECK_EQ(Probe().releases, 0);

    // A press that the tool does not use: the click selects.
    ClickViewport(ctx, center);
    IM_CHECK_EQ(Probe().presses, 1);
    IM_CHECK_EQ(Probe().releases, 1);
    IM_CHECK(Selected() == SdfPathSet{sphere});
    // The tool got the pick of the scene, on the surface of the sphere.
    IM_CHECK(Probe().hit && Probe().hit->path == sphere);
    IM_CHECK(std::abs(Probe().hit->point.GetLength() - 1.0) < 0.05);

    // One that it uses: no selection.
    Probe().usePress = true;
    ClickViewport(ctx, nothing);
    IM_CHECK_EQ(Probe().presses, 2);
    IM_CHECK(!Probe().hit);
    IM_CHECK(Selected() == SdfPathSet{sphere});

    // A drag: one press, held over some frames, then the release, also over a
    // panel.
    const int holds = Probe().holds;
    // Not MouseMove(ref): the engine then loses the button that is down.
    const ImVec2 panel = ctx->ItemInfo("//Actions/Undo").RectFull.GetCenter();
    ctx->MouseMoveToPos(center);
    ctx->MouseDown();
    ctx->MouseMoveToPos(panel);
    IM_CHECK_GT(Probe().holds - holds, 1);
    ctx->MouseUp();
    ctx->Yield(2);
    IM_CHECK_EQ(Probe().presses, 3);
    IM_CHECK_EQ(Probe().releases, 3);

    // Without a tool, the click selects again.
    IM_CHECK(CurrentContext().Get<ToolState>().SetActive(TfToken()));
    ClickViewport(ctx, nothing);
    IM_CHECK(Selected().empty());

    UndoTo(before);
    IM_CHECK(stage->RemovePrim(sphere));
  };

  // The meshes of a tool are over the scene, at their place.
  test = IM_REGISTER_TEST(engine, "tools", "draws_over_the_scene");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    const SdfPath sphere("/UiSphere");
    Probe() = {};

    // A new context: the tool gets an engine of its own again.
    for (int context = 0; context < 2; ++context) {
      const auto stage = GetValidStage(CurrentContext());
      IM_CHECK(static_cast<bool>(UsdGeomSphere::Define(stage, sphere)));
      ctx->Yield(2);
      const auto &viewport = CurrentContext().Get<ViewportState>();
      const GfVec2i size = viewport.GetSize();
      const GfFrustum camera = viewport.GetCamera();
      const GfMatrix4d toWorld = camera.ComputeViewInverse();
      const GfVec3d right = toWorld.TransformDir(GfVec3d(1, 0, 0));
      const GfVec3d upward = toWorld.TransformDir(GfVec3d(0, 1, 0));
      const double distance = camera.GetPosition().GetLength();

      // A green square that faces the camera, around a pixel, at the distance
      // of the origin. 0.2 units are some 20 pixels.
      const auto square = [&](const GfVec2i &pixel) {
        const GfVec2d position((2.0 * pixel[0] / size[0]) - 1.0,
                               (2.0 * pixel[1] / size[1]) - 1.0);
        const GfVec3d center =
            camera.ComputePickRay(position).GetPoint(distance);
        ToolMesh mesh;
        for (const auto &corner : {right + upward, upward - right,
                                   -right - upward, right - upward}) {
          mesh.points.push_back(GfVec3f(center + (corner * 0.2)));
        }
        mesh.faceVertexCounts = {4};
        mesh.faceVertexIndices = {0, 1, 2, 3};
        mesh.color = GfVec3f(0, 1, 0);
        Probe().mesh = mesh;
        ctx->Yield(3);
      };
      const auto green = [&](int column, int row) {
        const auto [r, g, b] = PixelAt(column, row);
        return r < 5 && g > 250 && b < 5;
      };

      IM_CHECK(CurrentContext().Get<ToolState>().SetActive(
          TfToken(TfType::Find<UiTestTool>().GetTypeName())));
      // The center of the sphere: the scene would hide the square.
      const GfVec2i middle = size / 2;
      square(middle);
      IM_CHECK(green(middle[0], middle[1]));
      IM_CHECK(green(middle[0] + 10, middle[1] + 10));
      IM_CHECK(!green(middle[0] + 50, middle[1]));
      // The corners of the window: the rectangle stops at its border.
      square(GfVec2i(0, 0));
      IM_CHECK(green(0, 0));
      IM_CHECK(green(10, 10));
      IM_CHECK(!green(50, 50));
      IM_CHECK(!green(middle[0], middle[1]));
      square(size);
      IM_CHECK(green(size[0] - 1, size[1] - 1));
      IM_CHECK(!green(size[0] - 50, size[1] - 50));

      // Out of the window: nothing to draw.
      square(size * 3);
      IM_CHECK(!green(size[0] - 1, size[1] - 1));

      if (context == 0) {
        const auto old = CurrentContext().GetId();
        ctx->ItemClick("//Actions/New Stage");
        ctx->ItemClick("//###Parameters/Discard unsaved changes");
        ctx->ItemClick("//###Parameters/Run");
        ctx->Yield(2);
        IM_CHECK(CurrentContext().GetId() != old);
      }
    }
    Probe().mesh.reset();
    IM_CHECK(CurrentContext().Get<ToolState>().SetActive(TfToken()));
    IM_CHECK(GetValidStage(CurrentContext())->RemovePrim(sphere));
  };
}

[[nodiscard]] GfVec2d ImVec2ToDouble(const ImVec2 &vec) {
  return {static_cast<double>(vec.x), static_cast<double>(vec.y)};
}

// The Measure tool: a line drawn with the mouse, and its values in its panel.
void RegisterMeasureTests(ImGuiTestEngine *engine) {
  ImGuiTest *test = IM_REGISTER_TEST(engine, "tools", "measures");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    const auto stage = GetValidStage(CurrentContext());
    const SdfPath sphere("/UiSphere");
    IM_CHECK(static_cast<bool>(UsdGeomSphere::Define(stage, sphere)));
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    // Whole pixels, as those of a mouse.
    const auto onDisplay = [&](float alongX, float alongY) {
      return ImVec2(std::floor(size.x * alongX), std::floor(size.y * alongY));
    };
    const ImVec2 center = onDisplay(0.5F, 0.5F);
    const ImVec2 from = onDisplay(0.55F, 0.2F);
    const ImVec2 until = onDisplay(0.7F, 0.3F);
    ctx->ItemClick("//Tools/Measure");
    const auto &viewport = CurrentContext().Get<ViewportState>();
    IM_CHECK(!LineWith(FrameText(ctx), "Drag in the viewport").empty());
    IM_CHECK(!viewport.HasMeshes());

    // A click never selects. It draws a line without length, here on the
    // sphere.
    ClickViewport(ctx, center);
    IM_CHECK(Selected().empty());
    auto text = FrameText(ctx);
    IM_CHECK(!LineWith(text, "Distance: 0.0000").empty());
    IM_CHECK(!LineWith(text, "Rotation: none").empty());

    // A drag over empty space: both points are on the plane through the origin
    // that faces the camera.
    ctx->MouseMoveToPos(from);
    ctx->MouseDown();
    ctx->MouseMoveToPos(until);
    ctx->MouseUp();
    ctx->Yield(2);
    const GfFrustum camera = viewport.GetCamera();
    const GfPlane plane(camera.ComputeViewDirection(), GfVec3d(0.0));
    const auto onPlane = [&](const ImVec2 &mouse) {
      const GfVec2d position(ImVec2ToDouble(mouse));
      const GfVec2d display(ImVec2ToDouble(size));
      const GfRay ray = camera.ComputePickRay(
          GfVec2d((2.0 * position[0] / display[0]) - 1.0,
                  1.0 - (2.0 * position[1] / display[1])));
      double distance = 0;
      static_cast<void>(ray.Intersect(plane, &distance));
      return ray.GetPoint(distance);
    };
    const GfVec3d first = onPlane(from);
    const GfVec3d second = onPlane(until);
    const std::string distance = NumbersText({(second - first).GetLength()});
    // The values stay after the release, without the mouse.
    ctx->MouseMoveToPos(center);
    text = FrameText(ctx);
    IM_CHECK(!LineWith(text, "First point: " + NumbersText(first)).empty());
    IM_CHECK(!LineWith(text, "Second point: " + NumbersText(second)).empty());
    IM_CHECK(!LineWith(text, "Distance: " + distance).empty());
    // Without a unit in the stage, no "m".
    IM_CHECK(LineWith(text, "Distance: " + distance + " m").empty());
    // The stage is Y up.
    const LineRotation turn = RotationFromX(second - first, GfVec3d::YAxis())
                                  .value_or(LineRotation{});
    const GfVec3d &degrees = turn.degrees;
    const GfVec3d &imaginary = turn.quat.GetImaginary();
    IM_CHECK(
        !LineWith(text, "Degrees (X Y Z): " + NumbersText(degrees)).empty());
    IM_CHECK(
        !LineWith(text, "Radians (X Y Z): " +
                            NumbersText(degrees * (std::numbers::pi / 180.0)))
             .empty());
    IM_CHECK(!LineWith(text, "Quaternion (W X Y Z): " +
                                 NumbersText({turn.quat.GetReal(), imaginary[0],
                                              imaginary[1], imaginary[2]}))
                  .empty());
    IM_CHECK(viewport.HasMeshes());
    IM_CHECK(Selected().empty());
    // No undo entry.
    IM_CHECK(!Actions().GetCommandStack().CanUndo());

    // The line is drawn: yellow pixels at its middle, over empty space.
    ctx->GenericVars.Int1 = 1;
    ctx->Yield(2);
    const GfVec2i pixels = CurrentContext().Get<UiState>().GetFramebufferSize();
    const int middleX = static_cast<int>((from.x + until.x) / 2);
    const int middleY = pixels[1] - static_cast<int>((from.y + until.y) / 2);
    bool yellow = false;
    for (int row = middleY - 2; row <= middleY + 2; ++row) {
      const auto [r, g, b] = PixelAt(middleX, row);
      yellow = yellow || (r > 200 && g > 200 && b < 100);
    }
    IM_CHECK(yellow);
    ctx->GenericVars.Int1 = 0;

    // A unit, and Z up.
    IM_CHECK(UsdGeomSetStageMetersPerUnit(stage, 1.0));
    IM_CHECK(UsdGeomSetStageUpAxis(stage, UsdGeomTokens->z));
    IM_CHECK(!LineWith(FrameText(ctx), "Distance: " + distance + " m").empty());
    IM_CHECK(stage->ClearMetadata(UsdGeomTokens->metersPerUnit));
    IM_CHECK(stage->ClearMetadata(UsdGeomTokens->upAxis));

    // A drag that starts on the surface of the sphere. Outside of the window,
    // ImGui has no position of the mouse: the line stays.
    ctx->MouseMoveToPos(center);
    ctx->MouseDown();
    ctx->MouseMoveToPos(until);
    const auto held = LineWith(FrameText(ctx), "Second point: ");
    ctx->Inputs->MousePosValue = ImVec2(-FLT_MAX, -FLT_MAX);
    ctx->Yield(2);
    IM_CHECK_STR_EQ(LineWith(FrameText(ctx), "Second point: ").c_str(),
                    held.c_str());
    ctx->MouseUp();
    ctx->Yield(2);

    // Turned off, the line and the panel go.
    ctx->ItemClick("//Tools/Measure");
    ctx->Yield(2);
    IM_CHECK(!viewport.HasMeshes());
    IM_CHECK(LineWith(FrameText(ctx), "Distance: ").empty());
    IM_CHECK(stage->RemovePrim(sphere));
  };
}

// The position of the mouse over a point of the world.
[[nodiscard]] ImVec2 OnScreen(const GfVec3d &point) {
  const GfFrustum camera = CurrentContext().Get<ViewportState>().GetCamera();
  const GfVec3d ndc =
      (camera.ComputeViewMatrix() * camera.ComputeProjectionMatrix())
          .Transform(point);
  const ImVec2 size = ImGui::GetIO().DisplaySize;
  return {std::floor(static_cast<float>((ndc[0] + 1.0) * 0.5) * size.x),
          std::floor(static_cast<float>((1.0 - ndc[1]) * 0.5) * size.y)};
}

// The gizmo of the selected prims, as the Transform tool makes it.
[[nodiscard]] Gizmo CurrentGizmo() {
  const auto &viewport = CurrentContext().Get<ViewportState>();
  const auto target = ReadTransformTarget(GetValidStage(CurrentContext()));
  TF_AXIOM(target);
  const auto gizmo = MakeGizmo(target.value_or(TransformTarget{}).center,
                               target.value_or(TransformTarget{}).axes,
                               viewport.GetCamera(), viewport.GetSize());
  TF_AXIOM(gizmo);
  return gizmo.value_or(Gizmo{});
}

// The point of the gizmo at `along` units on an axis.
[[nodiscard]] ImVec2 OnAxis(const Gizmo &gizmo, std::size_t axis,
                            double along) {
  return OnScreen(gizmo.center + gizmo.axes.at(axis) * (along * gizmo.unit));
}

// The values of a prim, as UsdGeomXformCommonAPI reads them.
struct XformValues final {
  GfVec3d translate{0.0};
  GfVec3f rotate{0.0F};
  GfVec3f scale{1.0F};
};

[[nodiscard]] XformValues ValuesOf(const SdfPath &path) {
  const UsdGeomXformCommonAPI api(
      GetValidStage(CurrentContext())->GetPrimAtPath(path));
  XformValues values;
  GfVec3f pivot(0.0F);
  UsdGeomXformCommonAPI::RotationOrder order{};
  api.GetXformVectorsByAccumulation(&values.translate, &values.rotate,
                                    &values.scale, &pivot, &order,
                                    UsdTimeCode::Default());
  return values;
}

// The position of the mouse over a point of a ring of the gizmo.
[[nodiscard]] ImVec2 OnRing(const Gizmo &gizmo, Handle ring, double angle) {
  return OnScreen(RingPoint(gizmo, ring, angle));
}

// A second sphere at (2, 0, 0), added to the selection.
void AddSelectedSphere(ImGuiTestContext *test, const SdfPath &path) {
  const auto stage = GetValidStage(CurrentContext());
  IM_CHECK(static_cast<bool>(UsdGeomSphere::Define(stage, path)));
  IM_CHECK(UsdGeomXformCommonAPI(stage->GetPrimAtPath(path))
               .SetTranslate(GfVec3d(2, 0, 0)));
  test->Yield(2);
  CtrlClickRow(test, path.GetName());
  test->Yield(2);
}

// The rotate handles of the Transform tool.
void RegisterRotateTests(ImGuiTestEngine *engine) {
  ImGuiTest *test = IM_REGISTER_TEST(engine, "tools", "rotates");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    const auto before = RootLayerText();
    const auto stage = GetValidStage(CurrentContext());
    const SdfPath sphere("/UiSphere");
    IM_CHECK(static_cast<bool>(UsdGeomSphere::Define(stage, sphere)));
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    const ImVec2 center(size.x * 0.5F, size.y * 0.5F);
    const auto entries = [] { return Actions().GetCommandStack().GetSize(); };
    ctx->ItemClick("//Tools/Transform");
    ClickViewport(ctx, center);
    IM_CHECK(Selected() == SdfPathSet{sphere});

    // A drag along the ring of Y: the prim turns around this axis only, and its
    // front follows the mouse.
    const auto start = RootLayerText();
    const auto count = entries();
    const Gizmo gizmo = CurrentGizmo();
    ctx->MouseMoveToPos(OnRing(gizmo, Handle::RotateY, 0.6));
    ctx->MouseDown();
    ctx->MouseMoveToPos(OnRing(gizmo, Handle::RotateY, -0.3));
    IM_CHECK(!DialogShown(ctx));
    ctx->MouseUp();
    ctx->Yield(2);
    IM_CHECK_EQ(ValuesOf(sphere).rotate[0], 0.0F);
    IM_CHECK_LT(ValuesOf(sphere).rotate[1], -10.0F);
    IM_CHECK_EQ(ValuesOf(sphere).rotate[2], 0.0F);
    IM_CHECK(ValuesOf(sphere).translate == GfVec3d(0.0));
    IM_CHECK_EQ(entries(), count + 1);
    Undo(1);
    IM_CHECK(RootLayerText() == start);

    // Two prims rotate around their middle with the outer ring, here by more
    // than one turn. The panel shows the angle.
    const SdfPath second("/UiSecond");
    AddSelectedSphere(ctx, second);
    IM_CHECK(ValuesOf(second).translate == GfVec3d(2, 0, 0));
    const auto two = RootLayerText();
    const auto pair = entries();
    const Gizmo both = CurrentGizmo();
    ctx->MouseMoveToPos(OnRing(both, Handle::RotateView, 0.0));
    ctx->MouseDown();
    // Quarters of a turn: a step of half a turn or more has no direction.
    for (int quarter = 1; quarter <= 5; ++quarter) {
      ctx->MouseMoveToPos(
          OnRing(both, Handle::RotateView, quarter * std::numbers::pi / 2.0));
      ctx->Yield();
    }
    // The length of the vector of the panel is the angle.
    const auto line = LineWith(FrameText(ctx), "Rotate: ");
    std::istringstream numbers(line.substr(line.find(':') + 1));
    GfVec3d shown(0.0);
    numbers >> shown[0] >> shown[1] >> shown[2];
    IM_CHECK(!numbers.fail());
    IM_CHECK_GT(shown.GetLength(), 440.0);
    IM_CHECK_LT(shown.GetLength(), 460.0);
    ctx->MouseUp();
    ctx->Yield(2);
    IM_CHECK(GfIsClose(ValuesOf(sphere).translate + ValuesOf(second).translate,
                       GfVec3d(2, 0, 0), 1e-4));
    IM_CHECK_GT((ValuesOf(second).translate - GfVec3d(2, 0, 0)).GetLength(),
                1.0);
    IM_CHECK_EQ(entries(), pair + 1);
    Undo(1);
    IM_CHECK(RootLayerText() == two);

    ctx->ItemClick("//Tools/Transform");
    IM_CHECK(stage->RemovePrim(second));
    IM_CHECK(stage->RemovePrim(sphere));
    UndoTo(before);
    IM_CHECK(RootLayerText() == before);
  };
}

// The scale handles of the Transform tool.
void RegisterScaleTests(ImGuiTestEngine *engine) {
  ImGuiTest *test = IM_REGISTER_TEST(engine, "tools", "scales");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    const auto before = RootLayerText();
    const auto stage = GetValidStage(CurrentContext());
    const SdfPath sphere("/UiSphere");
    IM_CHECK(static_cast<bool>(UsdGeomSphere::Define(stage, sphere)));
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    const ImVec2 center(size.x * 0.5F, size.y * 0.5F);
    const auto entries = [] { return Actions().GetCommandStack().GetSize(); };
    ctx->ItemClick("//Tools/Transform");
    ClickViewport(ctx, center);
    IM_CHECK(Selected() == SdfPathSet{sphere});

    // A drag of the box of X scales on this axis only.
    const auto start = RootLayerText();
    const auto count = entries();
    const Gizmo gizmo = CurrentGizmo();
    ctx->MouseMoveToPos(OnAxis(gizmo, 0, 0.725));
    ctx->MouseDown();
    ctx->MouseMoveToPos(OnAxis(gizmo, 0, 1.45));
    IM_CHECK(!DialogShown(ctx));
    IM_CHECK_GT(ValuesOf(sphere).scale[0], 1.8F);
    IM_CHECK_LT(ValuesOf(sphere).scale[0], 2.2F);
    ctx->MouseUp();
    ctx->Yield(2);
    IM_CHECK_EQ(ValuesOf(sphere).scale[1], 1.0F);
    IM_CHECK_EQ(ValuesOf(sphere).scale[2], 1.0F);
    IM_CHECK(ValuesOf(sphere).translate == GfVec3d(0.0));
    IM_CHECK_EQ(entries(), count + 1);
    // One undo takes all of the drag back.
    Undo(1);
    IM_CHECK(RootLayerText() == start);

    // Two prims: each one scales around its own pivot, and the panel shows the
    // factors. A drag through the center stops at a small positive value.
    const SdfPath second("/UiSecond");
    AddSelectedSphere(ctx, second);
    IM_CHECK(ValuesOf(second).translate == GfVec3d(2, 0, 0));
    const auto two = RootLayerText();
    const Gizmo both = CurrentGizmo();
    ctx->MouseMoveToPos(OnAxis(both, 1, 0.725));
    ctx->MouseDown();
    ctx->MouseMoveToPos(OnAxis(both, 1, -0.5));
    IM_CHECK(!LineWith(FrameText(ctx), "Scale: 1.0000 0.0010 1.0000").empty());
    ctx->MouseUp();
    ctx->Yield(2);
    IM_CHECK_EQ(ValuesOf(sphere).scale[1], 0.001F);
    IM_CHECK_EQ(ValuesOf(second).scale[1], 0.001F);
    IM_CHECK(ValuesOf(sphere).translate == GfVec3d(0.0));
    IM_CHECK(ValuesOf(second).translate == GfVec3d(2, 0, 0));
    Undo(1);
    IM_CHECK(RootLayerText() == two);

    ctx->ItemClick("//Tools/Transform");
    // The two selections: the next test starts without one.
    Undo(2);
    IM_CHECK(Selected().empty());
    IM_CHECK(stage->RemovePrim(second));
    IM_CHECK(stage->RemovePrim(sphere));
    UndoTo(before);
    IM_CHECK(RootLayerText() == before);
  };
}

// The Transform tool: the move handles of its gizmo, and its panel.
void RegisterTransformTests(ImGuiTestEngine *engine) {
  ImGuiTest *test = IM_REGISTER_TEST(engine, "tools", "transforms");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    const auto before = RootLayerText();
    const auto stage = GetValidStage(CurrentContext());
    const SdfPath sphere("/UiSphere");
    IM_CHECK(static_cast<bool>(UsdGeomSphere::Define(stage, sphere)));
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    const ImVec2 center(size.x * 0.5F, size.y * 0.5F);
    const ImVec2 nothing(size.x * 0.5F, size.y * 0.05F);
    const auto &viewport = CurrentContext().Get<ViewportState>();
    const auto entries = [] { return Actions().GetCommandStack().GetSize(); };
    ctx->ItemClick("//Tools/Transform");
    ctx->Yield(2);
    IM_CHECK(!viewport.HasMeshes());
    IM_CHECK(!LineWith(FrameText(ctx), "Select a prim").empty());

    // A press outside of the handles selects, and the gizmo comes.
    ClickViewport(ctx, center);
    IM_CHECK(Selected() == SdfPathSet{sphere});
    IM_CHECK(viewport.HasMeshes());
    IM_CHECK(!LineWith(FrameText(ctx), "Translation: 0.0000").empty());
    const Gizmo gizmo = CurrentGizmo();
    const ImVec2 handle = OnAxis(gizmo, 0, 1.54);
    const ImVec2 farther = OnAxis(gizmo, 0, 3.0);

    // The cone of X is drawn, in its color.
    ctx->MouseMoveToPos(nothing);
    ctx->GenericVars.Int1 = 1;
    ctx->Yield(3);
    const GfVec2i pixels = CurrentContext().Get<UiState>().GetFramebufferSize();
    const auto red = [&](const ImVec2 &position) {
      const auto [r, g, b] =
          PixelAt(static_cast<int>(position.x),
                  pixels[1] - 1 - static_cast<int>(position.y));
      return r > 240 && g < 90 && b < 120;
    };
    IM_CHECK(red(handle));
    ctx->GenericVars.Int1 = 0;

    // A press alone edits nothing, and does not select.
    const auto start = RootLayerText();
    const auto count = entries();
    ClickViewport(ctx, handle);
    IM_CHECK_EQ(entries(), count);
    IM_CHECK(RootLayerText() == start);
    IM_CHECK(Selected() == SdfPathSet{sphere});

    // A drag moves the prim on the axis, without the panel of the action.
    ctx->MouseMoveToPos(handle);
    ctx->MouseDown();
    ctx->MouseMoveToPos(farther);
    const GfVec3d half = ValuesOf(sphere).translate;
    IM_CHECK_GT(half[0], 0.1);
    IM_CHECK_EQ(half[1], 0.0);
    IM_CHECK_EQ(half[2], 0.0);
    IM_CHECK(Actions().GetActive() != nullptr);
    IM_CHECK(!DialogShown(ctx));
    // Outside of the window, ImGui has no position: the prim stays.
    ctx->Inputs->MousePosValue = ImVec2(-FLT_MAX, -FLT_MAX);
    ctx->Yield(2);
    IM_CHECK(ValuesOf(sphere).translate == half);
    // Past the point where the axis goes to on the screen: the same.
    ctx->MouseMoveToPos(farther);
    const GfVec4d axis =
        GfVec4d(-1, 0, 0, 0) * (viewport.GetCamera().ComputeViewMatrix() *
                                viewport.GetCamera().ComputeProjectionMatrix());
    const ImVec2 vanishing(
        static_cast<float>((axis[0] / axis[3] + 1.0) * 0.5) * size.x,
        static_cast<float>((1.0 - axis[1] / axis[3]) * 0.5) * size.y);
    ctx->Inputs->MousePosValue = ImVec2((2.0F * vanishing.x) - center.x,
                                        (2.0F * vanishing.y) - center.y);
    ctx->Yield(2);
    IM_CHECK(ValuesOf(sphere).translate == half);
    ctx->MouseMoveToPos(farther);
    ctx->MouseUp();
    ctx->Yield(2);
    IM_CHECK(Actions().GetActive() == nullptr);
    IM_CHECK_EQ(entries(), count + 1);
    IM_CHECK(Selected() == SdfPathSet{sphere});
    // One undo takes all of the drag back.
    Undo(1);
    IM_CHECK(RootLayerText() == start);

    // Two drags are two entries, the second one from the new place.
    for (int drag = 0; drag < 2; ++drag) {
      const Gizmo now = CurrentGizmo();
      ctx->MouseMoveToPos(OnAxis(now, 1, 1.54));
      ctx->MouseDown();
      ctx->MouseMoveToPos(OnAxis(now, 1, 2.0));
      ctx->MouseUp();
      ctx->Yield(2);
    }
    IM_CHECK_EQ(entries(), count + 2);
    IM_CHECK_GT(ValuesOf(sphere).translate[1], 0.1);
    Undo(2);
    IM_CHECK(RootLayerText() == start);

    // The gizmo goes away with the selection.
    ClickViewport(ctx, nothing);
    IM_CHECK(Selected().empty());
    IM_CHECK(!viewport.HasMeshes());
    Undo(1);

    // Several prims: the center moves them all in the plane of the screen, and
    // the panel shows the change.
    const SdfPath second("/UiSecond");
    IM_CHECK(static_cast<bool>(UsdGeomSphere::Define(stage, second)));
    ctx->Yield(2);
    CtrlClickRow(ctx, "UiSecond");
    ctx->Yield(2);
    IM_CHECK(!LineWith(FrameText(ctx), "Move: 0.0000 0.0000 0.0000").empty());
    ctx->MouseMoveToPos(center);
    ctx->MouseDown();
    ctx->MouseMoveToPos(ImVec2(center.x + 60.0F, center.y));
    const auto change = LineWith(FrameText(ctx), "Move: ");
    IM_CHECK(change.find("0.0000 0.0000 0.0000") == std::string::npos);
    ctx->MouseUp();
    ctx->Yield(2);
    IM_CHECK_GT(ValuesOf(sphere).translate.GetLength(), 0.1);
    IM_CHECK(ValuesOf(sphere).translate == ValuesOf(second).translate);
    Undo(2);
    IM_CHECK(stage->RemovePrim(second));
    ctx->Yield(2);

    // An animated transform refuses the drag: the panel says why.
    IM_CHECK(UsdGeomXform(stage->GetPrimAtPath(sphere))
                 .AddTranslateOp()
                 .Set(GfVec3d(0.0), UsdTimeCode(1)));
    ctx->Yield(2);
    const auto animated = RootLayerText();
    const Gizmo refused = CurrentGizmo();
    ctx->MouseMoveToPos(OnAxis(refused, 0, 1.54));
    ctx->MouseDown();
    ctx->MouseMoveToPos(OnAxis(refused, 0, 3.0));
    ctx->MouseUp();
    ctx->Yield(2);
    IM_CHECK(RootLayerText() == animated);
    IM_CHECK(!LineWith(FrameText(ctx), "animated").empty());
    IM_CHECK(Selected() == SdfPathSet{sphere});

    // Turned off, the gizmo goes. The selections.
    ctx->ItemClick("//Tools/Transform");
    ctx->Yield(2);
    IM_CHECK(!viewport.HasMeshes());
    Undo(1);
    IM_CHECK(stage->RemovePrim(sphere));
    UndoTo(before);
    IM_CHECK(RootLayerText() == before);
  };
}

void RegisterTests(ImGuiTestEngine *engine) {
  ImGuiTest *test = IM_REGISTER_TEST(engine, "actions", "add_cylinders");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    const auto before = CylinderPaths().size();
    ctx->ItemClick("//Actions/Add cylinders");
    IM_CHECK_GT(CylinderPaths().size(), before);
  };

  test = IM_REGISTER_TEST(engine, "actions", "undo_and_redo");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    SkipViewport(ctx);
    const auto before = CylinderPaths();
    ctx->ItemClick("//Actions/Add cylinders");
    const auto added = CylinderPaths();
    IM_CHECK_GT(added.size(), before.size());
    ctx->ItemClick("//Actions/Undo");
    IM_CHECK(CylinderPaths() == before);
    ctx->ItemClick("//Actions/Redo");
    IM_CHECK(CylinderPaths() == added);
  };

  test = IM_REGISTER_TEST(engine, "actions", "add_sphere");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    SkipViewport(ctx);
    const auto before = RootLayerText();
    ctx->ItemClick("//Actions/Add Sphere");
    const auto one = RootLayerText();
    ctx->ItemClick("//Actions/Add Sphere");
    const auto two = RootLayerText();
    IM_CHECK(one != before);
    IM_CHECK(two != one);
    ctx->ItemClick("//Actions/Undo");
    IM_CHECK(RootLayerText() == one);
    ctx->ItemClick("//Actions/Undo");
    IM_CHECK(RootLayerText() == before);
    ctx->ItemClick("//Actions/Redo");
    ctx->ItemClick("//Actions/Redo");
    IM_CHECK(RootLayerText() == two);
  };

  test = IM_REGISTER_TEST(engine, "actions", "add_many_spheres");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    SkipViewport(ctx);
    const auto before = RootLayerText();
    ctx->ItemClick("//Actions/Add Many Spheres");
    const auto added = RootLayerText();
    IM_CHECK(added != before);
    // All of them in one step.
    ctx->ItemClick("//Actions/Undo");
    IM_CHECK(RootLayerText() == before);
    ctx->ItemClick("//Actions/Redo");
    IM_CHECK(RootLayerText() == added);
    // Leave no spheres behind: each frame of the next tests would draw them,
    // which is very slow with ASan.
    ctx->ItemClick("//Actions/Undo");
    IM_CHECK(RootLayerText() == before);
  };

  test = IM_REGISTER_TEST(engine, "hierarchy", "shows_cylinders");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    SkipViewport(ctx);
    ctx->ItemClick("//Actions/Add cylinders");
    const auto paths = CylinderPaths();
    IM_CHECK(!paths.empty());
    const auto text = FrameText(ctx);
    for (const auto &path : paths) {
      ctx->LogInfo("Looking for %s", path.c_str());
      IM_CHECK(!LineWith(text, path + " ").empty());
    }
  };

  test = IM_REGISTER_TEST(engine, "undo", "shows_commands");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    SkipViewport(ctx);
    ctx->ItemClick("//Actions/Add cylinders");
    ctx->ItemClick("//Actions/Add Sphere");
    // Each FrameText draws 2 frames: read the text one time for each state.
    auto text = FrameText(ctx);
    // The row of an entry, the newest first. The buttons of the Actions panel
    // have no "|".
    const auto row = [&](const char *label) {
      return LineWith(text, std::string("| ") + label + " |");
    };
    IM_CHECK(row("Add Sphere").find('*') != std::string::npos);
    IM_CHECK(!row("Add cylinders").empty());
    IM_CHECK(row("Add cylinders").find('*') == std::string::npos);

    ctx->ItemClick("//Actions/Undo");
    text = FrameText(ctx);
    IM_CHECK(row("Add cylinders").find('*') != std::string::npos);
    // The undone entry stays, without the star.
    IM_CHECK(!row("Add Sphere").empty());
    IM_CHECK(row("Add Sphere").find('*') == std::string::npos);
  };

  test = IM_REGISTER_TEST(engine, "plugins", "opens");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    SkipViewport(ctx);
    IM_CHECK(LineWith(FrameText(ctx), "| usdeedCore |").empty());
    ctx->WindowCollapse("//Plugins", false);
    IM_CHECK(!LineWith(FrameText(ctx), "| usdeedCore |").empty());
    // Closed again: it covers the center of the viewport, and its rows make
    // each later frame slower.
    ctx->WindowCollapse("//Plugins", true);
  };

  test = IM_REGISTER_TEST(engine, "diagnostic", "shows_warning");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    SkipViewport(ctx);
    TF_WARN("A warning of the UI tests");
    const auto line = LineWith(FrameText(ctx), "A warning of the UI tests");
    IM_CHECK(line.find("Warning") != std::string::npos);
  };

  test = IM_REGISTER_TEST(engine, "diagnostic", "shows_error");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    SkipViewport(ctx);
    TF_RUNTIME_ERROR("An error of the UI tests");
    const auto line = LineWith(FrameText(ctx), "An error of the UI tests");
    IM_CHECK(line.find("Error") != std::string::npos);
  };

  test = IM_REGISTER_TEST(engine, "diagnostic", "shows_one_line_per_row");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    SkipViewport(ctx);
    TF_WARN("First line of the UI tests\nand second line");
    const auto line = LineWith(FrameText(ctx), "First line of the UI tests");
    IM_CHECK(line.find("and second line") != std::string::npos);
  };

  test = IM_REGISTER_TEST(engine, "diagnostic", "follows_new_rows_at_bottom");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    SkipViewport(ctx);
    constexpr int MoreThanThePanelShows = 200;
    for (int i = 0; i < MoreThanThePanelShows; ++i) {
      TF_STATUS("A row to scroll");
    }
    ctx->Yield(3);
    ImGuiWindow *window = ctx->GetWindowByRef("//Diagnostic");
    IM_CHECK(window != nullptr);
    IM_CHECK_GT(window->ScrollMax.y, 0.0F);
    IM_CHECK_EQ(window->Scroll.y, window->ScrollMax.y);

    // Scrolled up: the view stays.
    ImGui::SetScrollY(window, 0.0F);
    ctx->Yield(2);
    TF_STATUS("A row below the view");
    ctx->Yield(3);
    IM_CHECK_EQ(window->Scroll.y, 0.0F);

    // Back at the bottom: it follows again.
    ImGui::SetScrollY(window, window->ScrollMax.y);
    ctx->Yield(2);
    const float before = window->ScrollMax.y;
    TF_STATUS("A row that the view follows");
    ctx->Yield(3);
    IM_CHECK_GT(window->ScrollMax.y, before);
    IM_CHECK_EQ(window->Scroll.y, window->ScrollMax.y);
  };

  RegisterDialogTests(engine);
  RegisterSelectionTests(engine);
  RegisterActivateTests(engine);
  RegisterViewportTests(engine);
  RegisterStageTests(engine);
  RegisterToolTests(engine);
  RegisterMeasureTests(engine);
  RegisterTransformTests(engine);
  RegisterScaleTests(engine);
  RegisterRotateTests(engine);

  // Not with ASan: ctest gives the app fast_unwind_on_malloc=0, and with it a
  // million diagnostics take more than the 60 s of a test. The clang build runs
  // this test.
#if !__has_feature(address_sanitizer)
  // Do not use FrameText here: while ImGui logs, the panel draws all of its
  // rows, and a million rows take more than a minute. The height of the content
  // tells how many rows there are. Keep this test after all the tests that use
  // FrameText: it leaves a million rows.
  test = IM_REGISTER_TEST(engine, "diagnostic", "keeps_a_million");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    constexpr int Limit = 1'000'000;
    for (int i = 0; i < Limit; ++i) {
      TF_STATUS("A row of the limit test");
    }
    ctx->Yield(3);
    ImGuiWindow *window = ctx->GetWindowByRef("//Diagnostic");
    IM_CHECK(window != nullptr);
    const float full = window->ScrollMax.y;
    // A row of a table: its text, and the padding above and below it.
    const float rowHeight =
        ImGui::GetTextLineHeight() + (2 * ImGui::GetStyle().CellPadding.y);
    IM_CHECK_GT(full, (Limit - 100) * rowHeight);

    constexpr int More = 1'000;
    for (int i = 0; i < More; ++i) {
      TF_STATUS("A row past the limit");
    }
    ctx->Yield(3);
    IM_CHECK_EQ(window->ScrollMax.y, full);
  };
#endif

  // A minimized window can have an empty framebuffer. Without the guard of the
  // Hydra panel, UBSan stops the asan build on a division by zero.
  test = IM_REGISTER_TEST(engine, "window", "empty_framebuffer");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    ctx->GenericVars.Bool2 = true;
    ctx->Yield(2);
  };

  // The engine sends its events to ImGui only: call the GLFW callback of the
  // app. Not through the one of ImGui: without a keyboard, as here, GLFW
  // crashes when ImGui asks for the name of the key.
  test = IM_REGISTER_TEST(engine, "window", "escape_closes");
  test->TestFunc = [](ImGuiTestContext * /*ctx*/) {
    auto *window =
        static_cast<GLFWwindow *>(ImGui::GetMainViewport()->PlatformHandle);
    ImGui_ImplGlfw_RestoreCallbacks(window);
    const GLFWkeyfun onKey = glfwSetKeyCallback(window, nullptr);
    glfwSetKeyCallback(window, onKey);
    ImGui_ImplGlfw_InstallCallbacks(window);
    IM_CHECK(onKey != nullptr);

    onKey(window, GLFW_KEY_A, 0, GLFW_PRESS, 0);
    IM_CHECK_EQ(glfwWindowShouldClose(window), GLFW_FALSE);

    onKey(window, GLFW_KEY_ESCAPE, 0, GLFW_PRESS, 0);
    const int closes = glfwWindowShouldClose(window);
    // Before the next frame: the app must not exit here.
    glfwSetWindowShouldClose(window, GLFW_FALSE);
    IM_CHECK_EQ(closes, GLFW_TRUE);
  };
}

// NOLINTEND(cppcoreguidelines-pro-type-vararg,readability-function-cognitive-complexity,cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

// Runs the tests, then makes the app exit, with an error if one failed.
class UITestSystem final : public System {
public:
  UITestSystem() = default;
  ~UITestSystem() override;

  void Run(Context &ctx) override;

private:
  ED_DISABLE_COPY_AND_ASSIGN(UITestSystem);

  // The UISystem makes the ImGui context in its constructor, and the order of
  // the systems is not guaranteed: start in the first Run.
  void Start();
  void Finish();

  ImGuiTestEngine *_engine = nullptr;
  bool _passed = false;
};

UITestSystem::~UITestSystem() {
  if (_engine != nullptr) {
    // The two orders of destruction of the systems are equal only when no test
    // runs, as after Finish. If the window closes during a test and the ImGui
    // context goes first, the engine ends the test without frames: it fails.
    ImGuiTestEngine_AbortCurrentTest(_engine);
    ImGuiTestEngine_DestroyContext(_engine);
  }
  // RunSystems returns 0: exit here to fail the app, also if the window closed
  // before the end of the tests.
  if (!_passed) {
    // Only the main thread calls exit().
    // NOLINTNEXTLINE(concurrency-mt-unsafe)
    exit(EXIT_FAILURE);
  }
}

void UITestSystem::Run(Context & /*ctx*/) {
  if (_engine == nullptr) {
    Start();
    return;
  }
  // After the swap of the buffers, of this frame or of the previous one.
  ImGuiTestEngine_PostSwap(_engine);
  if (ImGuiTestEngine_IsTestQueueEmpty(_engine)) {
    Finish();
  }
}

void UITestSystem::Start() {
  _engine = ImGuiTestEngine_CreateContext();
  auto &testIo = ImGuiTestEngine_GetIO(_engine);
  testIo.ConfigLogToTTY = true;
  // No settings in imgui.ini, and the context of the engine can be destroyed
  // before the one of ImGui.
  testIo.ConfigSavedSettings = false;

  ImGuiTestEngine_Start(_engine, ImGui::GetCurrentContext());
  RegisterTests(_engine);
  ImVector<ImGuiTest *> tests;
  ImGuiTestEngine_GetTestList(_engine, &tests);
  for (auto *test : tests) {
    test->GuiFunc = BeforePanels;
  }
  ImGuiTestEngine_QueueTests(_engine, ImGuiTestGroup_Tests);
}

void UITestSystem::Finish() {
  ImGuiTestEngine_PrintResultSummary(_engine);
  ImGuiTestEngineResultSummary summary;
  ImGuiTestEngine_GetResultSummary(_engine, &summary);
  _passed =
      summary.CountTested > 0 && summary.CountSuccess == summary.CountTested;
  SystemRegistry::GetInstance().RequestExit();
}

} // namespace

ED_NAMESPACE_CLOSE_SCOPE

PXR_NAMESPACE_OPEN_SCOPE

TF_REGISTRY_FUNCTION(TfType) {
  // Not in a build with the UI tests that does not run them.
  if (TfGetenvBool("USDEED_UI_TESTS", false)) {
    TfType::Define<ED_NS::UiTestAction, TfType::Bases<ED_NS::ActionBase>>()
        .SetFactory<ED_NS::ActionFactory<ED_NS::UiTestAction>>();
    TfType::Define<ED_NS::UiNoWidgetAction, TfType::Bases<ED_NS::ActionBase>>()
        .SetFactory<ED_NS::ActionFactory<ED_NS::UiNoWidgetAction>>();
    TfType::Define<ED_NS::UiUnsetAction, TfType::Bases<ED_NS::ActionBase>>()
        .SetFactory<ED_NS::ActionFactory<ED_NS::UiUnsetAction>>();
    TfType::Define<ED_NS::UiTestTool, TfType::Bases<ED_NS::ToolBase>>()
        .SetFactory<ED_NS::ToolFactory<ED_NS::UiTestTool>>();
  }
}

TF_REGISTRY_FUNCTION(ED_NS::SystemRegistry) {
  if (TfGetenvBool("USDEED_UI_TESTS", false)) {
    ED_NS::SystemRegistry::GetInstance().AddSystem(
        std::make_unique<ED_NS::UITestSystem>());
  }
}

PXR_NAMESPACE_CLOSE_SCOPE
