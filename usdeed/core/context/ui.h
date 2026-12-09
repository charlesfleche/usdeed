#pragma once

#include <usdeed/base/context/state.h>

#include <pxr/base/gf/vec2i.h>

ED_NAMESPACE_OPEN_SCOPE

class UiState : public ContextStateBase {
public:
  UiState(Context &);
  virtual ~UiState() = default;

  PXR_NS::GfVec2i &GetFramebufferSize();
  const PXR_NS::GfVec2i &GetFramebufferSize() const;

  double GetFramebufferAspectRatio() const;

private:
  PXR_NS::GfVec2i _framebuffer_size;
};

ED_NAMESPACE_CLOSE_SCOPE
