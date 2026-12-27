// The UI tests: Dear ImGui Test Engine clicks in the panels of the app, and the
// tests check the state of the editor. Only the ED_UI_TESTS build has this
// file. It does nothing unless the environment variable USDEED_UI_TESTS is
// true.

#include "usdeed/core/context/command.h"
#include "usdeed/core/context/stage.h"
#include "usdeed/core/context/ui.h"

#include "usdeed/ed.h"
#include <usdeed/base/command/base.h>
#include <usdeed/base/command/stack.h>
#include <usdeed/base/context/context.h>
#include <usdeed/base/context/manager.h>
#include <usdeed/base/system/registry.h>
#include <usdeed/base/system/system.h>

#include <pxr/base/gf/vec2i.h>
#include <pxr/base/tf/diagnostic.h>
#include <pxr/base/tf/getenv.h>
#include <pxr/base/tf/registryManager.h>
#include <pxr/pxr.h>
#include <pxr/usd/usd/prim.h>
// TraverseAll returns a UsdPrimRange by value: misc-include-cleaner does not
// see this use.
#include <pxr/usd/usd/primRange.h> // IWYU pragma: keep
#include <pxr/usd/usdGeom/cylinder_1.h>

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_internal.h>
#include <imgui_te_context.h>
#include <imgui_te_engine.h>
#include <imgui_te_exporters.h>

#include <GLFW/glfw3.h>

#include <cstdlib>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

namespace {

[[nodiscard]] Context &CurrentContext() {
  return ContextManager::GetInstance().GetCurrentContext();
}

// The GuiFunc of each test. It runs before the panels draw. FrameText sets
// Bool1, and a test of an empty framebuffer sets Bool2. The engine clears them
// for each test.
void BeforePanels(ImGuiTestContext *test) {
  if (test->GenericVars.Bool2) {
    CurrentContext().Get<UiState>().GetFramebufferSize() = GfVec2i(0, 0);
  }
  if (std::exchange(test->GenericVars.Bool1, false)) {
    ImGui::LogToClipboard();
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

// A command that does nothing, for the Undo panel.
class TestCommand final : public CommandBase {
public:
  TestCommand() = default;
  explicit TestCommand(std::string text) { SetText(std::move(text)); }
  void Redo() override {}
  void Undo() override {}
};

// The checks of the Test Engine are macros that return from the test.
// NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,readability-function-cognitive-complexity)
void RegisterTests(ImGuiTestEngine *engine) {
  ImGuiTest *test = IM_REGISTER_TEST(engine, "actions", "add_cylinders");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    const auto before = CylinderPaths().size();
    ctx->ItemClick("//Actions/Add cylinders");
    IM_CHECK_GT(CylinderPaths().size(), before);
  };

  test = IM_REGISTER_TEST(engine, "actions", "undo_and_redo");
  test->TestFunc = [](ImGuiTestContext *ctx) {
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
    const auto before = RootLayerText();
    ctx->ItemClick("//Actions/Add Many Spheres");
    const auto added = RootLayerText();
    IM_CHECK(added != before);
    // All of them in one step.
    ctx->ItemClick("//Actions/Undo");
    IM_CHECK(RootLayerText() == before);
    ctx->ItemClick("//Actions/Redo");
    IM_CHECK(RootLayerText() == added);
  };

  test = IM_REGISTER_TEST(engine, "hierarchy", "shows_cylinders");
  test->TestFunc = [](ImGuiTestContext *ctx) {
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
    auto &stack = CurrentContext().Get<CommandState>().GetCommandStack();
    stack.PushCommand(std::make_shared<TestCommand>("first command"));
    stack.PushCommand(std::make_shared<TestCommand>("second command"));

    auto text = FrameText(ctx);
    IM_CHECK(!LineWith(text, "first command").empty());
    IM_CHECK(LineWith(text, "first command").find('*') == std::string::npos);
    IM_CHECK(LineWith(text, "second command").find('*') != std::string::npos);

    stack.Undo();
    text = FrameText(ctx);
    IM_CHECK(LineWith(text, "first command").find('*') != std::string::npos);
    IM_CHECK(!LineWith(text, "second command").empty());
    IM_CHECK(LineWith(text, "second command").find('*') == std::string::npos);
  };

  test = IM_REGISTER_TEST(engine, "plugins", "opens");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    IM_CHECK(LineWith(FrameText(ctx), "| usdeedCore |").empty());
    ctx->WindowCollapse("//Plugins", false);
    IM_CHECK(!LineWith(FrameText(ctx), "| usdeedCore |").empty());
  };

  test = IM_REGISTER_TEST(engine, "diagnostic", "shows_warning");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    TF_WARN("A warning of the UI tests");
    const auto line = LineWith(FrameText(ctx), "A warning of the UI tests");
    IM_CHECK(line.find("Warning") != std::string::npos);
  };

  test = IM_REGISTER_TEST(engine, "diagnostic", "shows_error");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    TF_RUNTIME_ERROR("An error of the UI tests");
    const auto line = LineWith(FrameText(ctx), "An error of the UI tests");
    IM_CHECK(line.find("Error") != std::string::npos);
  };

  test = IM_REGISTER_TEST(engine, "diagnostic", "shows_one_line_per_row");
  test->TestFunc = [](ImGuiTestContext *ctx) {
    TF_WARN("First line of the UI tests\nand second line");
    const auto line = LineWith(FrameText(ctx), "First line of the UI tests");
    IM_CHECK(line.find("and second line") != std::string::npos);
  };

  test = IM_REGISTER_TEST(engine, "diagnostic", "follows_new_rows_at_bottom");
  test->TestFunc = [](ImGuiTestContext *ctx) {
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

// NOLINTEND(cppcoreguidelines-pro-type-vararg,readability-function-cognitive-complexity)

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

TF_REGISTRY_FUNCTION(ED_NS::SystemRegistry) {
  if (TfGetenvBool("USDEED_UI_TESTS", false)) {
    ED_NS::SystemRegistry::GetInstance().AddSystem(
        std::make_unique<ED_NS::UITestSystem>());
  }
}

PXR_NAMESPACE_CLOSE_SCOPE
