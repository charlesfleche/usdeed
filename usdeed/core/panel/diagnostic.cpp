#include "usdeed/base/panel/base.h"
#include "usdeed/base/panel/type.h"
#include "usdeed/core/panel/layout.h"

#include <pxr/base/plug/plugin.h>
#include <pxr/base/plug/registry.h>
#include <pxr/base/tf/diagnosticMgr.h>

#include <imgui.h>

#include <algorithm>
#include <deque>
#include <iostream>
#include <memory>
#include <mutex>
#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

class _DiagnosticDelegate : public PXR_NS::TfDiagnosticMgr::Delegate {
public:
  enum Severity {
    Status = 1 << 1,
    Warning = 1 << 2,
    Error = 1 << 3,
  };

  typedef std::pair<Severity, PXR_NS::TfDiagnosticBase> Entry;

  void IssueError(PXR_NS::TfError const &err) override {
    _AppendDiagnostic(Error, err);
  }

  void IssueFatalError(PXR_NS::TfCallContext const & /*context*/,
                       std::string const &msg) override {
    std::cerr << "Fatal: " << msg << std::endl;
  }

  void IssueStatus(PXR_NS::TfStatus const &status) override {
    _AppendDiagnostic(Status, status);
  }

  void IssueWarning(PXR_NS::TfWarning const &warning) override {
    _AppendDiagnostic(Warning, warning);
  }

  static constexpr size_t MaxCount = 1'000'000;

  size_t GetCount() {
    std::lock_guard lock(_mutex);
    return _diagnostics.size();
  }

  // Copies count rows, so that they are drawn without the lock: drawing can
  // emit a diagnostic, which would lock again on the same thread.
  void CopyRows(size_t first, size_t count, std::vector<Entry> &rows) {
    std::lock_guard lock(_mutex);
    // The list never gets shorter, so begin + count stays inside it.
    const auto begin = _diagnostics.begin() + first;
    rows.assign(begin, begin + count);
  }

private:
  void _AppendDiagnostic(Severity severity,
                         const PXR_NS::TfDiagnosticBase &diagnostic) {
    std::lock_guard lock(_mutex);
    _diagnostics.push_back({severity, diagnostic});
    if (_diagnostics.size() > MaxCount)
      _diagnostics.pop_front();
  }

  std::mutex _mutex;
  std::deque<Entry> _diagnostics; // Guarded by _mutex, filled from any thread.
};

class Diagnostic : public PanelBase {
public:
  Diagnostic();
  virtual ~Diagnostic();

  void Draw(Context &) override;

private:
  std::unique_ptr<_DiagnosticDelegate> _delegate;
  // Copy of the rows being drawn. A member, to reuse its memory.
  std::vector<_DiagnosticDelegate::Entry> _rows;
};

Diagnostic::Diagnostic() : _delegate(std::make_unique<_DiagnosticDelegate>()) {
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

  SetNextWindowDefaultRect(0.0f, 0.7f, 1.0f, 0.3f);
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
        ImGui::Text("%s", TfEnum::GetDisplayName(severity).c_str());

        ImGui::TableSetColumnIndex(++column);
        ImGui::Text("%s", diagnostic.GetDiagnosticCodeAsString().c_str());

        // The clipper needs rows of the same height: keep one line.
        std::string commentary = diagnostic.GetCommentary();
        std::replace(commentary.begin(), commentary.end(), '\n', ' ');

        ImGui::TableSetColumnIndex(++column);
        ImGui::Text("%s", commentary.c_str());
        // }
      }
    }

    if (atBottom)
      ImGui::SetScrollY(ImGui::GetCursorPosY()); // Past the end: ImGui clamps.

    ImGui::EndTable();
  }

  ImGui::End();
}

ED_NAMESPACE_CLOSE_SCOPE

TF_REGISTRY_FUNCTION(TfEnum) {
  TF_ADD_ENUM_NAME(ED_NS::_DiagnosticDelegate::Severity::Status, "Status");
  TF_ADD_ENUM_NAME(ED_NS::_DiagnosticDelegate::Severity::Warning, "Warning");
  TF_ADD_ENUM_NAME(ED_NS::_DiagnosticDelegate::Severity::Error, "Error");
}

REGISTER_PANEL(ED_NS::Diagnostic)
