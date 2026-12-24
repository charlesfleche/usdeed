#pragma once

#include "usdeed/ed.h"

#include <imgui.h>

ED_NAMESPACE_OPEN_SCOPE

// A rectangle in fractions of the main viewport.
struct PanelRect final {
  float left;
  float top;
  float width;
  float height;
};

// Default place of the next window. ImGui ignores it for a window that
// imgui.ini already knows.
inline void SetNextWindowDefaultRect(const PanelRect &rect) {
  const ImGuiViewport *viewport = ImGui::GetMainViewport();
  const ImVec2 &origin = viewport->WorkPos;
  const ImVec2 &size = viewport->WorkSize;

  ImGui::SetNextWindowPos(
      ImVec2(origin.x + (rect.left * size.x), origin.y + (rect.top * size.y)),
      ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowSize(ImVec2(rect.width * size.x, rect.height * size.y),
                           ImGuiCond_FirstUseEver);
}

ED_NAMESPACE_CLOSE_SCOPE
