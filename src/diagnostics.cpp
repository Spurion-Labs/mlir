#include "diagnostics.h"
#include <mlir/IR/Location.h>
#include <utility>

namespace rmlir {
namespace {
struct Buffer {
  std::string text;
  bool failed = false;
};

void append(MlirStringRef part, void* data) noexcept {
  auto& buffer = *static_cast<Buffer*>(data);
  if (!part.length || buffer.failed) return;
  try {
    buffer.text.append(part.data, part.length);
  } catch (...) {
    buffer.failed = true;
  }
}

const char* severity(MlirDiagnosticSeverity value) {
  switch (value) {
    case MlirDiagnosticError: return "error";
    case MlirDiagnosticWarning: return "warning";
    case MlirDiagnosticNote: return "note";
    case MlirDiagnosticRemark: return "remark";
  }
  return "unknown";
}

Diagnostic copy_diagnostic(MlirDiagnostic diagnostic) {
  Diagnostic result;
  result.severity = severity(mlirDiagnosticGetSeverity(diagnostic));
  const auto loc = mlirDiagnosticGetLocation(diagnostic);
  Buffer message, location;
  mlirDiagnosticPrint(diagnostic, append, &message);
  mlirLocationPrint(loc, append, &location);
  if (message.failed || location.failed) throw std::bad_alloc();
  result.message = std::move(message.text);
  result.location = std::move(location.text);

  // MLIR 18 exposes the location through C but its coordinates through C++.
  auto native = mlir::Location::getFromOpaquePointer(loc.ptr);
  if (auto file = llvm::dyn_cast<mlir::FileLineColLoc>(native)) {
    result.line = file.getLine();
    result.column = file.getColumn();
  }
  const auto count = mlirDiagnosticGetNumNotes(diagnostic);
  for (intptr_t i = 0; i < count; ++i) {
    result.notes.push_back(copy_diagnostic(mlirDiagnosticGetNote(diagnostic, i)));
  }
  return result;
}

MlirLogicalResult capture(MlirDiagnostic diagnostic, void* data) noexcept {
  try {
    static_cast<Diagnostics*>(data)->push_back(copy_diagnostic(diagnostic));
    return mlirLogicalResultSuccess();
  } catch (...) {
    // Let MLIR's next handler report it. Never throw across the C callback.
    return mlirLogicalResultFailure();
  }
}
} // namespace

DiagnosticScope::DiagnosticScope(MlirContext context, Diagnostics& output)
    : context_(context),
      id_(mlirContextAttachDiagnosticHandler(context_, capture, &output, nullptr)) {}

DiagnosticScope::~DiagnosticScope() {
  mlirContextDetachDiagnosticHandler(context_, id_);
}
} // namespace rmlir
