#include "usdeed/core/panel/layout.h"

#include "usdeed/ed.h"
#include <usdeed/base/panel/base.h>
#include <usdeed/base/panel/type.h>

#include <pxr/base/plug/plugin.h>
#include <pxr/base/plug/registry.h>
#include <pxr/pxr.h>

#include <imgui.h>

#include <algorithm>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

class Plugin final : public PanelBase {
public:
  void Draw(Context &ctx) override;
};

void Plugin::Draw(Context & /*ctx*/) {
  constexpr PanelRect DefaultRect{
      .left = 0.25F, .top = 0.0F, .width = 0.5F, .height = 0.5F};
  SetNextWindowDefaultRect(DefaultRect);
  ImGui::SetNextWindowCollapsed(true, ImGuiCond_Once);

  if (ImGui::Begin("Plugins")) {
    if (ImGui::BeginTable("Plugins", 4)) {
      ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthFixed);
      ImGui::TableSetupColumn("Loaded", ImGuiTableColumnFlags_WidthFixed);
      ImGui::TableSetupColumn("Path", ImGuiTableColumnFlags_WidthStretch);
      ImGui::TableSetupColumn("Resource", ImGuiTableColumnFlags_WidthStretch);

      ImGui::TableHeadersRow();

      auto plugins = PlugRegistry::GetInstance().GetAllPlugins();
      std::ranges::sort(plugins, {}, &PlugPlugin::GetPath);

      for (const auto &plugin : plugins) {
        ImGui::TableNextRow();

        int column = -1;

        ImGui::TableSetColumnIndex(++column);
        ImGui::TextUnformatted(plugin->GetName().c_str());

        ImGui::TableSetColumnIndex(++column);
        ImGui::TextUnformatted(plugin->IsLoaded() ? "Loaded" : "");

        ImGui::TableSetColumnIndex(++column);
        ImGui::TextUnformatted(plugin->GetPath().c_str());

        ImGui::TableSetColumnIndex(++column);
        ImGui::TextUnformatted(plugin->GetResourcePath().c_str());
      }

      ImGui::EndTable();
    }
  }
  ImGui::End();
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_PANEL(ED_NS::Plugin)
