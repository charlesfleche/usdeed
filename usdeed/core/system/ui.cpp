#include "usdeed/core/system/ui.h"

#include "usdeed/core/context/ui.h"

#include <usdeed/base/context/context.h>
#include <usdeed/base/panel/registry.h>
#include <usdeed/base/system/registry.h>

#include <pxr/base/tf/diagnostic.h>
#include <pxr/base/tf/enum.h>
#include <pxr/base/tf/getenv.h>
#include <pxr/imaging/garch/gl.h>

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <GLFW/glfw3.h>

#include <filesystem>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

enum UsdeedErrorCodes { GenericError };

enum GlfwErrorCodes {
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

static void _GlfwErrorCallback(int error, const char *description) {
  TF_ERROR(static_cast<GlfwErrorCodes>(error), "%s", description);
}

static void _GlfwKeyCallback(GLFWwindow *window, int key, int /*scancode*/,
                             int action, int /*mods*/) {
  if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS)
    glfwSetWindowShouldClose(window, GLFW_TRUE);
}

// Returns an empty string if there is no usable user configuration folder.
static std::string _GetImGuiIniPath() {
  namespace fs = std::filesystem;

  // The XDG specification says to ignore relative paths.
  fs::path config = TfGetenv("XDG_CONFIG_HOME");
  if (!config.is_absolute()) {
    const fs::path home = TfGetenv("HOME");
    if (!home.is_absolute())
      return {};
    config = home / ".config";
  }

  const fs::path dir = config / "usdeed";
  std::error_code error;
  fs::create_directories(dir, error);
  if (error) {
    TF_WARN("The window layout is not saved: cannot create %s: %s", dir.c_str(),
            error.message().c_str());
    return {};
  }
  return (dir / "imgui.ini").string();
}

UISystem::UISystem() {
  GarchGLApiLoad();

  glfwSetErrorCallback(_GlfwErrorCallback);

  if (!glfwInit()) {
    exit(EXIT_FAILURE);
  }

  window = glfwCreateWindow(640, 480, "usdeed", NULL, NULL);
  if (!window) {
    glfwTerminate();
    exit(EXIT_FAILURE);
  }
  glfwMakeContextCurrent(window);

  glfwSetKeyCallback(window, _GlfwKeyCallback);

  glEnable(GL_DEPTH_TEST);

  IMGUI_CHECKVERSION();
  // ImGui::SetCurrentContext(ContextFactory<ImGuiContext>::Create(nullptr));
  ImGui::CreateContext();
  ImGuiIO &io = ImGui::GetIO();
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
  // nullptr disables saving: never fall back to the current directory.
  iniPath = _GetImGuiIniPath();
  io.IniFilename = iniPath.empty() ? nullptr : iniPath.c_str();

  ImGui::StyleColorsDark();

  ImGui_ImplGlfw_InitForOpenGL(window, true);
  ImGui_ImplOpenGL3_Init("#version 460");
}

UISystem::~UISystem() {
  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplGlfw_Shutdown();

  ImGui::DestroyContext();

  glfwDestroyWindow(window);
  glfwTerminate();
}

void UISystem::Run(Context &ctx) {
  if (glfwWindowShouldClose(window)) {
    SystemRegistry::GetInstance().RequestExit();
    return;
  }

  glfwPollEvents();

  // Start the Dear ImGui frame
  ImGui_ImplOpenGL3_NewFrame();
  ImGui_ImplGlfw_NewFrame();

  auto &fbsize = ctx.Get<UiState>().GetFramebufferSize();
  glfwGetFramebufferSize(window, &fbsize[0], &fbsize[1]);

  glViewport(0, 0, fbsize[0], fbsize[1]);

  glEnable(GL_DEPTH_TEST);
  glDepthFunc(GL_LESS);
  glEnable(GL_BLEND);
  glClearColor(0.18f, 0.18f, 0.18f, 1.0f);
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
