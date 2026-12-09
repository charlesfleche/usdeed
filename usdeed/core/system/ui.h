#pragma once

#include <usdeed/base/system/system.h>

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
};

ED_NAMESPACE_CLOSE_SCOPE
