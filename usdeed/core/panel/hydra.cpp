#include "usdeed/core/context/selection.h"
#include "usdeed/core/context/stage.h"
#include "usdeed/core/context/ui.h"
#include "usdeed/ed.h"

#include <pxr/usd/sdf/path.h>
#include <usdeed/base/context/context.h>
#include <usdeed/base/panel/base.h>
#include <usdeed/base/panel/type.h>

#include <pxr/base/gf/frustum.h>
#include <pxr/base/gf/matrix4d.h>
#include <pxr/base/gf/vec4d.h>
#include <pxr/base/gf/vec4f.h>
#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/pxr.h>
#include <pxr/usdImaging/usdImagingGL/engine.h>
#include <pxr/usdImaging/usdImagingGL/renderParams.h>

#include <cstdint>
#include <memory>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

class HydraPanel final : public PanelBase {
public:
  HydraPanel();
  ~HydraPanel() override = default;

  void Draw(Context &ctx) override;

private:
  ED_DISABLE_COPY_AND_ASSIGN(HydraPanel);

  [[nodiscard]] auto GetEngine(const Context &ctx) -> UsdImagingGLEngine &;

  std::unique_ptr<UsdImagingGLEngine> _engine;
  UsdImagingGLRenderParams _params;
  GfMatrix4d _view{1.0};
  uint64_t _lastContextId = 0;
};

HydraPanel::HydraPanel() {
  _params.frame = UsdTimeCode::Default();
  _params.drawMode = UsdImagingGLDrawMode::DRAW_SHADED_SMOOTH;
  _params.enableLighting = false;
  const GfVec4f clearColor(0.1F, 0.1F, 0.1F, 1.0F);
  _params.clearColor = clearColor;
  _params.highlight = true;

  const GfVec3d eye(5.0, 5.0, 5.0);
  _view.SetLookAt(eye, GfVec3d(0.0, 0.0, 0.0), GfVec3d(0.0, 1.0, 0.0));
}

void HydraPanel::Draw(Context &ctx) {
  const auto &paths = ctx.Get<SelectionState>().GetIncludedPathSet();

  auto &engine = GetEngine(ctx);

  engine.SetSelected(SdfPathVector(paths.cbegin(), paths.cend()));

  // TODO: GlFrustum to hold all those
  const double fov = 45.0;
  const double nearClip = 0.1;
  const double farClip = 1000.0;

  const auto &state = ctx.Get<UiState>();
  const auto &size = state.GetFramebufferSize();
  // A minimized window can have an empty framebuffer: no aspect ratio.
  if (size[0] <= 0 || size[1] <= 0) {
    return;
  }

  GfFrustum proj;
  proj.SetPerspective(fov, state.GetFramebufferAspectRatio(), nearClip,
                      farClip);

  engine.SetRenderViewport(GfVec4d(0, 0, size[0], size[1]));
  engine.SetCameraState(_view, proj.ComputeProjectionMatrix());
  engine.Render(ctx.Get<StageState>().GetStage()->GetPseudoRoot(), _params);
}

auto HydraPanel::GetEngine(const Context &ctx) -> UsdImagingGLEngine & {
  // Brute forcing engine recreation for now, we can probably be
  // way finer than that
  if (_lastContextId != ctx.GetId()) {
    _engine = std::make_unique<UsdImagingGLEngine>();

    _lastContextId = ctx.GetId();
  }

  TF_AXIOM(_engine);
  return *_engine;
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_PANEL(ED_NS::HydraPanel)
