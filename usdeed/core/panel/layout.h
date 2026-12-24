#pragma once

#include "usdeed/ed.h"

#include <imgui.h>

ED_NAMESPACE_OPEN_SCOPE

// Default place of the next window, in fractions of the main viewport. ImGui
// ignores it for a window that imgui.ini already knows.
inline void SetNextWindowDefaultRect(float x, float y, float width,
                                     float height) {
  const ImGuiViewport *viewport = ImGui::GetMainViewport();
  const ImVec2 &origin = viewport->WorkPos;
  const ImVec2 &size = viewport->WorkSize;

  ImGui::SetNextWindowPos(ImVec2(origin.x + x * size.x, origin.y + y * size.y),
                          ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowSize(ImVec2(width * size.x, height * size.y),
                           ImGuiCond_FirstUseEver);
}

ED_NAMESPACE_CLOSE_SCOPE
