#include "module.h"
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
} // namespace

Module::Module(const SharedContext& owner) : context_(owner) {
  if (!context_) throw std::invalid_argument("A module requires an MLIR context.");
  module_ = mlirModuleCreateEmpty(mlirLocationUnknownGet(context_->get()));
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
    throw std::runtime_error("MLIR failed to verify the empty module.");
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
