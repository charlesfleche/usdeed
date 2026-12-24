#include "usdeed/core/panel/layout.h"

#include <usdeed/base/panel/base.h>
#include <usdeed/base/panel/type.h>

#include <pxr/base/plug/plugin.h>
#include <pxr/base/plug/registry.h>

#include <imgui.h>

#include <algorithm>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

class Plugin : public PanelBase {
public:
  void Draw(Context &) override;
};

void Plugin::Draw(Context & /*ctx*/) {
  SetNextWindowDefaultRect(0.25f, 0.0f, 0.5f, 0.5f);
  ImGui::SetNextWindowCollapsed(true, ImGuiCond_Once);

  if (ImGui::Begin("Plugins")) {
    if (ImGui::BeginTable("Plugins", 4)) {
      ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthFixed);
      ImGui::TableSetupColumn("Loaded", ImGuiTableColumnFlags_WidthFixed);
      ImGui::TableSetupColumn("Path", ImGuiTableColumnFlags_WidthStretch);
      ImGui::TableSetupColumn("Resource", ImGuiTableColumnFlags_WidthStretch);

      ImGui::TableHeadersRow();

      struct {
        bool operator()(const PlugPluginPtrVector::value_type &a,
                        const PlugPluginPtrVector::value_type &b) {
          return std::less()(a->GetPath(), b->GetPath());
        }
      } key;

      auto plugins = PlugRegistry::GetInstance().GetAllPlugins();
      sort(plugins.begin(), plugins.end(), key);

      for (const auto &plugin : plugins) {
        ImGui::TableNextRow();

        int column = -1;

        ImGui::TableSetColumnIndex(++column);
        ImGui::Text("%s", plugin->GetName().c_str());

        ImGui::TableSetColumnIndex(++column);
        ImGui::Text("%s", plugin->IsLoaded() ? "Loaded" : "");

        ImGui::TableSetColumnIndex(++column);
        ImGui::Text("%s", plugin->GetPath().c_str());

        ImGui::TableSetColumnIndex(++column);
        ImGui::Text("%s", plugin->GetResourcePath().c_str());
      }

      ImGui::EndTable();
    }
  }
  ImGui::End();
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_PANEL(ED_NS::Plugin)
