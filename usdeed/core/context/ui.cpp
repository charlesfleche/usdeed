#include "usdeed/core/context/ui.h"
#include "usdeed/ed.h"
#include <usdeed/base/context/state.h>

#include <usdeed/base/context/stateregistry.h>

#include <pxr/base/gf/vec2i.h>
#include <pxr/pxr.h>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

UiState::UiState(Context &ctx) : ContextStateBase(ctx) {}

auto UiState::GetFramebufferSize() -> GfVec2i & { return _framebuffer_size; }

auto UiState::GetFramebufferSize() const -> const GfVec2i & {
  return _framebuffer_size;
}

auto UiState::GetFramebufferAspectRatio() const -> double {
  return static_cast<double>(_framebuffer_size[0]) /
         static_cast<double>(_framebuffer_size[1]);
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_CONTEXT_STATE(ED_NS::UiState);
