#include "module.h"
#include <mlir-c/Diagnostics.h>
#include <stdexcept>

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

MlirLogicalResult capture_error(MlirDiagnostic diagnostic, void* data) noexcept {
  if (mlirDiagnosticGetSeverity(diagnostic) != MlirDiagnosticError)
    return mlirLogicalResultFailure();
  auto& error = *static_cast<Printer*>(data);
  if (error.text.empty()) {
    mlirLocationPrint(mlirDiagnosticGetLocation(diagnostic), append_text, data);
    append_text(mlirStringRefCreate(": ", 2), data);
    mlirDiagnosticPrint(diagnostic, append_text, data);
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

  std::string message() const {
    if (error_.failed || error_.text.empty()) return "invalid assembly";
    return error_.text;
  }

 private:
  Printer error_;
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
    throw std::runtime_error("MLIR parse failed: " + diagnostics.message());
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
