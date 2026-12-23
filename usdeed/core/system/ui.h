#pragma once

#include "usdeed/ed.h"
#include <usdeed/base/system/system.h>

struct GLFWwindow;

ED_NAMESPACE_OPEN_SCOPE

class Context;

class UISystem final : public System {
public:
  UISystem();
  ~UISystem() override;

  void Run(Context &ctx) override;

private:
  ED_DISABLE_COPY_AND_ASSIGN(UISystem);

  GLFWwindow *window = nullptr;
};

ED_NAMESPACE_CLOSE_SCOPE
