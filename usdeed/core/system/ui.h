#pragma once

#include <usdeed/base/system/system.h>

#include <string>

struct GLFWwindow;

ED_NAMESPACE_OPEN_SCOPE

struct Context;

class UISystem : public System {
public:
  UISystem();
  virtual ~UISystem();

  virtual void Run(Context &) override;

private:
  GLFWwindow *window = nullptr;
  std::string iniPath; // ImGuiIO::IniFilename points into it
};

ED_NAMESPACE_CLOSE_SCOPE
