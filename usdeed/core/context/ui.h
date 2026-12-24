#pragma once

#include "usdeed/ed.h"
#include <usdeed/base/context/state.h>

#include <pxr/base/gf/vec2i.h>
#include <pxr/pxr.h>

ED_NAMESPACE_OPEN_SCOPE

class UiState final : public ContextStateBase {
public:
  explicit UiState(Context &ctx);
  ~UiState() override = default;

  [[nodiscard]] auto GetFramebufferSize() -> PXR_NS::GfVec2i &;
  [[nodiscard]] auto GetFramebufferSize() const -> const PXR_NS::GfVec2i &;

  [[nodiscard]] auto GetFramebufferAspectRatio() const -> double;

private:
  ED_DISABLE_COPY_AND_ASSIGN(UiState);

  PXR_NS::GfVec2i _framebuffer_size{0, 0};
};

ED_NAMESPACE_CLOSE_SCOPE
