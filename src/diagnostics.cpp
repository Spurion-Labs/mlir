#include "diagnostics.h"
#include <mlir/CAPI/IR.h>
#include <mlir/IR/Diagnostics.h>
#include <llvm/Support/raw_ostream.h>

namespace rmlir {
namespace {
const char* severity(mlir::DiagnosticSeverity value) {
  switch (value) {
    case mlir::DiagnosticSeverity::Error: return "error";
    case mlir::DiagnosticSeverity::Warning: return "warning";
    case mlir::DiagnosticSeverity::Note: return "note";
    case mlir::DiagnosticSeverity::Remark: return "remark";
  }
  return "unknown";
}

Diagnostic copy_diagnostic(const mlir::Diagnostic& diagnostic) {
  Diagnostic result;
  result.message = diagnostic.str();
  result.severity = severity(diagnostic.getSeverity());
  auto loc = diagnostic.getLocation();
  llvm::raw_string_ostream(result.location) << loc;
  if (auto file = llvm::dyn_cast<mlir::FileLineColLoc>(loc)) {
    result.line = file.getLine();
    result.column = file.getColumn();
  }
  for (const auto& note : diagnostic.getNotes()) {
    result.notes.push_back(copy_diagnostic(note));
  }
  return result;
}
} // namespace

DiagnosticScope::DiagnosticScope(MlirContext context, Diagnostics& output)
    : handler_(std::make_unique<mlir::ScopedDiagnosticHandler>(
          unwrap(context), [&output](mlir::Diagnostic& diagnostic) noexcept {
            try {
              output.push_back(copy_diagnostic(diagnostic));
              return mlir::success();
            } catch (...) {
              // Fall back to the next handler without throwing through MLIR.
              return mlir::failure();
            }
          })) {}

DiagnosticScope::~DiagnosticScope() = default;
} // namespace rmlir
