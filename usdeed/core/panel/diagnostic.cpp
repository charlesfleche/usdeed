#include "usdeed/base/panel/base.h"
#include "usdeed/base/panel/type.h"
#include "usdeed/core/panel/layout.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/callContext.h>
#include <pxr/base/tf/diagnostic.h>
#include <pxr/base/tf/diagnosticBase.h>
#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/diagnosticMgr.h>
#include <pxr/base/tf/enum.h>
#include <pxr/base/tf/error.h>
#include <pxr/base/tf/registryManager.h>
#include <pxr/base/tf/status.h>
#include <pxr/base/tf/warning.h>
#include <pxr/pxr.h>

#include <imgui.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <iostream>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

namespace {

class DiagnosticDelegate final : public PXR_NS::TfDiagnosticMgr::Delegate {
public:
  // Unscoped: the values are bit flags, and the filter of Draw(), not enabled
  // yet, needs them as integers.
  // NOLINTNEXTLINE(cppcoreguidelines-use-enum-class)
  enum Severity : std::uint8_t {
    Status = 1 << 1,
    Warning = 1 << 2,
    Error = 1 << 3,
  };

  using Entry = std::pair<Severity, PXR_NS::TfDiagnosticBase>;

  void IssueError(PXR_NS::TfError const &err) override {
    AppendDiagnostic(Error, err);
  }

  void IssueFatalError(PXR_NS::TfCallContext const & /*context*/,
                       std::string const &msg) override {
    std::cerr << "Fatal: " << msg << '\n';
  }

  void IssueStatus(PXR_NS::TfStatus const &status) override {
    AppendDiagnostic(Status, status);
  }

  void IssueWarning(PXR_NS::TfWarning const &warning) override {
    AppendDiagnostic(Warning, warning);
  }

  static constexpr std::size_t MaxCount = 1'000'000;

  [[nodiscard]] std::size_t GetCount() {
    const std::scoped_lock lock(_mutex);
    return _diagnostics.size();
  }

  // Copies count rows, so that they are drawn without the lock: drawing can
  // emit a diagnostic, which would lock again on the same thread.
  void CopyRows(std::ptrdiff_t first, std::ptrdiff_t count,
                std::vector<Entry> &rows) {
    const std::scoped_lock lock(_mutex);
    // The list never gets shorter, so begin + count stays inside it.
    const auto begin = _diagnostics.begin() + first;
    rows.assign(begin, begin + count);
  }

private:
  void AppendDiagnostic(Severity severity,
                        const PXR_NS::TfDiagnosticBase &diagnostic) {
    const std::scoped_lock lock(_mutex);
    _diagnostics.emplace_back(severity, diagnostic);
    if (_diagnostics.size() > MaxCount) {
      _diagnostics.pop_front();
    }
  }

  std::mutex _mutex;
  std::deque<Entry> _diagnostics; // Guarded by _mutex, filled from any thread.
};

} // namespace

class Diagnostic final : public PanelBase {
public:
  Diagnostic();
  ~Diagnostic() override;

  void Draw(Context &ctx) override;

private:
  ED_DISABLE_COPY_AND_ASSIGN(Diagnostic);

  std::unique_ptr<DiagnosticDelegate> _delegate;
  // Copy of the rows being drawn. A member, to reuse its memory.
  std::vector<DiagnosticDelegate::Entry> _rows;
};

Diagnostic::Diagnostic() : _delegate(std::make_unique<DiagnosticDelegate>()) {
  TfDiagnosticMgr::GetInstance().AddDelegate(_delegate.get());
  TF_STATUS("Registered diagnostic delegate");
}

Diagnostic::~Diagnostic() {
  TfDiagnosticMgr::GetInstance().RemoveDelegate(_delegate.get());
}

void Diagnostic::Draw(Context & /*ctx*/) {
  // int severities = _severities;

  // auto cb = [&](DiagnosticDelegate::Severity s) {
  //   if (ImGui::CheckboxFlags(TfEnum::GetName(s).c_str(), &severities, s))
  //   {
  //     std::unique_ptr<Command> cmd =
  //     std::make_unique<SetSeverityCommand>(this, severities);
  //     stack.Push(std::move(cmd));
  //   }
  // };

  // ImGui::Begin("Logs");

  // cb(DiagnosticDelegate::Severity::Status);
  // ImGui::SameLine();
  // cb(DiagnosticDelegate::Severity::Warning);
  // ImGui::SameLine();
  // cb(DiagnosticDelegate::Severity::Error);

  constexpr PanelRect DefaultRect{
      .left = 0.0F, .top = 0.7F, .width = 1.0F, .height = 0.3F};
  SetNextWindowDefaultRect(DefaultRect);
  ImGui::Begin("Diagnostic");

  if (ImGui::BeginTable("Diagnostics", 3)) {
    TF_AXIOM(_delegate);

    // Read the position before the new rows make the content taller.
    const bool atBottom = ImGui::GetScrollY() >= ImGui::GetScrollMaxY();

    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(_delegate->GetCount()));
    while (clipper.Step()) {
      _delegate->CopyRows(clipper.DisplayStart,
                          clipper.DisplayEnd - clipper.DisplayStart, _rows);

      for (const auto &[severity, diagnostic] : _rows) {
        // if (_severities & severity) {
        ImGui::TableNextRow();

        int column = -1;

        ImGui::TableSetColumnIndex(++column);
        ImGui::TextUnformatted(TfEnum::GetDisplayName(severity).c_str());

        ImGui::TableSetColumnIndex(++column);
        ImGui::TextUnformatted(diagnostic.GetDiagnosticCodeAsString().c_str());

        // The clipper needs rows of the same height: keep one line.
        std::string commentary = diagnostic.GetCommentary();
        std::ranges::replace(commentary, '\n', ' ');

        ImGui::TableSetColumnIndex(++column);
        ImGui::TextUnformatted(commentary.c_str());
        // }
      }
    }

    if (atBottom) {
      ImGui::SetScrollY(ImGui::GetCursorPosY()); // Past the end: ImGui clamps.
    }

    ImGui::EndTable();
  }

  ImGui::End();
}

ED_NAMESPACE_CLOSE_SCOPE

TF_REGISTRY_FUNCTION(TfEnum) {
  TF_ADD_ENUM_NAME(ED_NS::DiagnosticDelegate::Severity::Status, "Status");
  TF_ADD_ENUM_NAME(ED_NS::DiagnosticDelegate::Severity::Warning, "Warning");
  TF_ADD_ENUM_NAME(ED_NS::DiagnosticDelegate::Severity::Error, "Error");
}

REGISTER_PANEL(ED_NS::Diagnostic)
