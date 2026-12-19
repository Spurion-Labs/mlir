#include "module.h"
#include <mlir-c/Diagnostics.h>
#include <mlir/IR/Location.h>

namespace rmlir {
namespace {
struct Printer {
  std::string text;
  bool failed = false;
};

void append_text(MlirStringRef part, void* data) noexcept {
  auto& printer = *static_cast<Printer*>(data);
  if (printer.failed || !part.length) return;
  // Never propagate a C++ exception through the MLIR callback.
  try {
    printer.text.append(part.data, part.length);
  } catch (...) {
    printer.failed = true;
  }
}

struct Diagnostic {
  Printer message;
  unsigned line = 0;
  unsigned column = 0;
};

MlirLogicalResult capture_error(MlirDiagnostic diagnostic, void* data) noexcept {
  if (mlirDiagnosticGetSeverity(diagnostic) != MlirDiagnosticError)
    return mlirLogicalResultFailure();
  auto& error = *static_cast<Diagnostic*>(data);
  if (error.message.text.empty()) {
    // MLIR 18 exposes the location through C but its coordinates through C++.
    const auto loc = mlirDiagnosticGetLocation(diagnostic);
    const auto location = mlir::Location::getFromOpaquePointer(loc.ptr);
    if (auto file = llvm::dyn_cast<mlir::FileLineColLoc>(location)) {
      error.line = file.getLine();
      error.column = file.getColumn();
    }
    mlirDiagnosticPrint(diagnostic, append_text, &error.message);
  }
  return mlirLogicalResultSuccess();
}

// A shared context may outlive this call. Detach before the buffer expires.
class ParseDiagnostics {
 public:
  explicit ParseDiagnostics(MlirContext context)
      : context_(context),
        id_(mlirContextAttachDiagnosticHandler(context_, capture_error,
                                               &error_, nullptr)) {}
  ParseDiagnostics(const ParseDiagnostics&) = delete;
  ParseDiagnostics& operator=(const ParseDiagnostics&) = delete;
  ~ParseDiagnostics() { mlirContextDetachDiagnosticHandler(context_, id_); }

  ParseError failure() const {
    const auto& message = error_.message;
    return ParseError(message.failed || message.text.empty() ? "invalid assembly" : message.text,
                      error_.line, error_.column);
  }

 private:
  Diagnostic error_;
  MlirContext context_;
  MlirDiagnosticHandlerID id_;
};
} // namespace

Module::Module(const SharedContext& owner) : context_(owner) {
  if (!context_) throw std::invalid_argument("A module requires an MLIR context.");
  module_ = mlirModuleCreateEmpty(mlirLocationUnknownGet(context_->get()));
}

Module::Module(const SharedContext& owner, const std::string& source)
    : context_(owner) {
  if (!context_) throw std::invalid_argument("A module requires an MLIR context.");
  ParseDiagnostics diagnostics(context_->get());
  module_ = mlirModuleCreateParse(
      context_->get(), mlirStringRefCreate(source.c_str(), source.size()));
  if (mlirModuleIsNull(module_)) {
    throw diagnostics.failure();
  }
}

Module::~Module() {
  mlirModuleDestroy(module_);
}

bool Module::belongs_to(MlirContext requested) const {
  return mlirContextEqual(mlirModuleGetContext(module_), requested);
}

void Module::verify(MlirContext requested) const {
  if (!belongs_to(requested)) {
    throw std::runtime_error("MLIR module does not belong to the requested context.");
  }
  if (!mlirOperationVerify(mlirModuleGetOperation(module_))) {
    throw std::runtime_error("MLIR failed to verify the module.");
  }
}

std::string Module::assembly() const {
  Printer printer;
  // The operation is borrowed from the module for this synchronous call.
  mlirOperationPrint(mlirModuleGetOperation(module_), append_text, &printer);
  if (printer.failed) throw std::runtime_error("Could not buffer MLIR assembly.");
  return printer.text;
}

} // namespace rmlir
