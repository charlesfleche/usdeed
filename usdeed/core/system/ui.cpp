#include "usdeed/core/system/ui.h"

#include "usdeed/core/context/ui.h"

#include "usdeed/ed.h"
#include <usdeed/base/context/context.h>
#include <usdeed/base/panel/registry.h>
#include <usdeed/base/system/registry.h>

#include <pxr/base/tf/diagnostic.h>
#include <pxr/base/tf/enum.h>
#include <pxr/base/tf/getenv.h>
#include <pxr/base/tf/registryManager.h>
#include <pxr/imaging/garch/glApi.h>
#include <pxr/pxr.h>

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <GLFW/glfw3.h>

#include <atomic>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#include <system_error>

// Where SIGALRM exists, alarm() does too.
#ifdef SIGALRM
#include <unistd.h>
#endif

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

namespace {

enum class UsdeedErrorCodes : std::uint8_t { GenericError };

enum class GlfwErrorCodes {
  GlfwNoError = GLFW_NO_ERROR,
  GlfwNotIinitialized = GLFW_NOT_INITIALIZED,
  GlfwNoCurrentContext = GLFW_NO_CURRENT_CONTEXT,
  GlfwInvalidEnum = GLFW_INVALID_ENUM,
  GlfwInvalidValue = GLFW_INVALID_VALUE,
  GlfwOutOfMemory = GLFW_OUT_OF_MEMORY,
  GlfwApiUnavailable = GLFW_API_UNAVAILABLE,
  GlfwVersionUnavaible = GLFW_VERSION_UNAVAILABLE,
  GlfwPlatformError = GLFW_PLATFORM_ERROR,
  GlfwFormatUnavailable = GLFW_FORMAT_UNAVAILABLE,
  GlfwNoWindowContext = GLFW_NO_WINDOW_CONTEXT,
  GlfwCursorUnavailable = GLFW_CURSOR_UNAVAILABLE,
  GlfwFeatureUnavailable = GLFW_FEATURE_UNAVAILABLE,
  GlfwFeatureUnimplemented = GLFW_FEATURE_UNIMPLEMENTED,
  GlfwPlatformUnavailable = GLFW_PLATFORM_UNAVAILABLE
};

void GlfwErrorCallback(int error, const char *description) {
  TF_ERROR(static_cast<GlfwErrorCodes>(error), "%s", description);
}

void GlfwKeyCallback(GLFWwindow *window, int key, int /*scancode*/, int action,
                     int /*mods*/) {
  if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS) {
    glfwSetWindowShouldClose(window, GLFW_TRUE);
  }
}

// A signal handler can only use a lock-free atomic.
static_assert(std::atomic<bool>::is_always_lock_free);
// A signal handler has no argument for its data: a global is the only way.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
std::atomic<bool> quitSignal{false};

// Only records the signal: UISystem::Run quits. A second signal of the same
// kind kills the app: an app that is stuck never gets to quit.
// SIGALRM kills an app whose iteration of the main loop takes more than 2 s
// after the signal: UISystem::Run has not read it. For example, glfwSwapBuffers
// blocks while a window is not visible on Wayland.
void QuitSignalHandler(int signal) {
#ifdef SIGALRM
  // Before the flag: the handler can run on an other thread, and Run must not
  // call alarm(0) before this.
  alarm(2);
#endif
  quitSignal = true;
  static_cast<void>(std::signal(signal, SIG_DFL));
}

// Returns an empty string if there is no usable user configuration folder.
[[nodiscard]] std::string GetImGuiIniPath() {
  namespace fs = std::filesystem;

  // The XDG specification says to ignore relative paths.
  fs::path config = TfGetenv("XDG_CONFIG_HOME");
  if (!config.is_absolute()) {
    config = fs::path(TfGetenv("HOME")) / ".config";
  }
  if (!config.is_absolute()) {
    return {};
  }

  const fs::path dir = config / "usdeed";
  std::error_code error; // Ignored: ImGui skips a file that it cannot open.
  fs::create_directories(dir, error);
  return (dir / "imgui.ini").string();
}

} // namespace

UISystem::UISystem() {
  GarchGLApiLoad();

  glfwSetErrorCallback(GlfwErrorCallback);

  // No GTK title bar: a faster start, without libdecor, GTK, and librsvg.
  glfwInitHint(GLFW_WAYLAND_LIBDECOR, GLFW_WAYLAND_DISABLE_LIBDECOR);

  if (glfwInit() == GLFW_FALSE) {
    // Only the main thread calls exit().
    // NOLINTNEXTLINE(concurrency-mt-unsafe)
    exit(EXIT_FAILURE);
  }

  const int width = 1280;
  const int height = 720;
  window = glfwCreateWindow(width, height, "usdeed", nullptr, nullptr);
  if (window == nullptr) {
    glfwTerminate();
    // Same as above: main thread only.
    // NOLINTNEXTLINE(concurrency-mt-unsafe)
    exit(EXIT_FAILURE);
  }
  glfwMakeContextCurrent(window);

  glfwSetKeyCallback(window, GlfwKeyCallback);

  glEnable(GL_DEPTH_TEST);

  IMGUI_CHECKVERSION();
  // ImGui::SetCurrentContext(ContextFactory<ImGuiContext>::Create(nullptr));
  ImGui::CreateContext();
  ImGuiIO &imguiIo = ImGui::GetIO();
  imguiIo.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
  // nullptr disables saving: never fall back to the current directory.
  iniPath = GetImGuiIniPath();
  imguiIo.IniFilename = iniPath.empty() ? nullptr : iniPath.c_str();

  ImGui::StyleColorsDark();

  ImGui_ImplGlfw_InitForOpenGL(window, true);
  ImGui_ImplOpenGL3_Init("#version 460");

  // Without a handler, Ctrl-C (SIGINT) and SIGTERM kill the app: no destructor
  // runs, and ImGui does not save its last changes. Set at the end: before,
  // there is nothing to save.
  static_cast<void>(std::signal(SIGINT, QuitSignalHandler));
  static_cast<void>(std::signal(SIGTERM, QuitSignalHandler));
}

UISystem::~UISystem() {
  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplGlfw_Shutdown();

  ImGui::DestroyContext();

  glfwDestroyWindow(window);
  glfwTerminate();
}

void UISystem::Run(Context &ctx) {
  if (glfwWindowShouldClose(window) != GLFW_FALSE || quitSignal) {
#ifdef SIGALRM
    alarm(0); // The loop quits: saving can take longer.
#endif
    SystemRegistry::GetInstance().RequestExit();
    return;
  }

  glfwPollEvents();

  // Start the Dear ImGui frame
  ImGui_ImplOpenGL3_NewFrame();
  ImGui_ImplGlfw_NewFrame();

  auto &fbsize = ctx.Get<UiState>().GetFramebufferSize();
  glfwGetFramebufferSize(window, fbsize.data(), &fbsize[1]);

  glViewport(0, 0, fbsize[0], fbsize[1]);

  glEnable(GL_DEPTH_TEST);
  glDepthFunc(GL_LESS);
  glEnable(GL_BLEND);
  const float gray = 0.18F;
  glClearColor(gray, gray, gray, 1.0F);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

  ImGui::NewFrame();

  PanelRegistry::GetInstance().Draw(ctx);

  ImGui::Render();

  ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

  glfwSwapBuffers(window);
}

ED_NAMESPACE_CLOSE_SCOPE

PXR_NAMESPACE_OPEN_SCOPE

TF_REGISTRY_FUNCTION(TfEnum) {
  TF_ADD_ENUM_NAME(ED_NS::GlfwErrorCodes::GlfwNoError);
  TF_ADD_ENUM_NAME(ED_NS::GlfwErrorCodes::GlfwNotIinitialized);
  TF_ADD_ENUM_NAME(ED_NS::GlfwErrorCodes::GlfwNoCurrentContext);
  TF_ADD_ENUM_NAME(ED_NS::GlfwErrorCodes::GlfwInvalidEnum);
  TF_ADD_ENUM_NAME(ED_NS::GlfwErrorCodes::GlfwInvalidValue);
  TF_ADD_ENUM_NAME(ED_NS::GlfwErrorCodes::GlfwOutOfMemory);
  TF_ADD_ENUM_NAME(ED_NS::GlfwErrorCodes::GlfwApiUnavailable);
  TF_ADD_ENUM_NAME(ED_NS::GlfwErrorCodes::GlfwPlatformError);
  TF_ADD_ENUM_NAME(ED_NS::GlfwErrorCodes::GlfwFormatUnavailable);
  TF_ADD_ENUM_NAME(ED_NS::GlfwErrorCodes::GlfwNoWindowContext);
  TF_ADD_ENUM_NAME(ED_NS::GlfwErrorCodes::GlfwCursorUnavailable);
  TF_ADD_ENUM_NAME(ED_NS::GlfwErrorCodes::GlfwFeatureUnavailable);
  TF_ADD_ENUM_NAME(ED_NS::GlfwErrorCodes::GlfwFeatureUnimplemented);
  TF_ADD_ENUM_NAME(ED_NS::GlfwErrorCodes::GlfwPlatformUnavailable);
};

TF_REGISTRY_FUNCTION(TfEnum) {
  TF_ADD_ENUM_NAME(ED_NS::UsdeedErrorCodes::GenericError,
                   "Usdeed generic error");
};

TF_REGISTRY_FUNCTION(ED_NS::SystemRegistry) {
  ED_NS::SystemRegistry::GetInstance().AddSystem(
      std::make_unique<ED_NS::UISystem>());
}

PXR_NAMESPACE_CLOSE_SCOPE
