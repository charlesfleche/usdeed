// The UI tests: Dear ImGui Test Engine clicks in the panels of the app, and the
// tests check the state of the editor. Only the ED_UI_TESTS build has this
// file. It does nothing unless the environment variable USDEED_UI_TESTS is
// true.

#include "usdeed/core/context/command.h"
#include "usdeed/core/context/stage.h"

#include "usdeed/ed.h"
#include <usdeed/base/command/base.h>
#include <usdeed/base/command/stack.h>
#include <usdeed/base/context/context.h>
#include <usdeed/base/context/manager.h>
#include <usdeed/base/system/registry.h>
#include <usdeed/base/system/system.h>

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
#include <imgui_te_context.h>
#include <imgui_te_engine.h>

#include <iostream>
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

// The GuiFunc of each test. It runs before the panels draw. FrameText sets the
// variable, which the engine clears for each test.
void StartLogIfAsked(ImGuiTestContext *test) {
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

class TestCommand final : public CommandBase {
public:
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
}

// NOLINTEND(cppcoreguidelines-pro-type-vararg,readability-function-cognitive-complexity)

// Runs the tests, then makes the app exit, with the status 1 if one failed.
class UITestSystem final : public System {
public:
  UITestSystem() {
    // Until all the tests pass, also if the window closes before the end.
    SystemRegistry::GetInstance().SetExitCode(1);
  }
  ~UITestSystem() override;

  void Run(Context &ctx) override;

private:
  ED_DISABLE_COPY_AND_ASSIGN(UITestSystem);

  // The UISystem makes the ImGui context in its constructor, and the order of
  // the systems is not guaranteed: start in the first Run.
  void Start();
  void Finish();

  ImGuiTestEngine *_engine = nullptr;
};

UITestSystem::~UITestSystem() {
  if (_engine != nullptr) {
    // The two orders of destruction of the systems are equal only when no test
    // runs, as after Finish. If the window closes during a test and the ImGui
    // context goes first, the engine ends the test without frames: it fails.
    ImGuiTestEngine_AbortCurrentTest(_engine);
    ImGuiTestEngine_DestroyContext(_engine);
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
    test->GuiFunc = StartLogIfAsked;
  }
  ImGuiTestEngine_QueueTests(_engine, ImGuiTestGroup_Tests);
}

void UITestSystem::Finish() {
  ImVector<ImGuiTest *> tests;
  ImGuiTestEngine_GetTestList(_engine, &tests);
  int failed = 0;
  for (const auto *test : tests) {
    if (test->Output.Status != ImGuiTestStatus_Success) {
      std::cout << "UI test FAILED: " << test->Category << '/' << test->Name
                << '\n';
      ++failed;
    }
  }
  std::cout << "UI tests: " << tests.Size << " run, " << failed << " failed"
            << '\n';

  auto &registry = SystemRegistry::GetInstance();
  if (failed == 0 && !tests.empty()) {
    registry.SetExitCode(0);
  }
  registry.RequestExit();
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
