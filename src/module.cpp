#include "module.h"
#include "diagnostics.h"
#include <mlir/CAPI/IR.h>
#include <mlir/IR/Verifier.h>
#include <mlir/Parser/Parser.h>
#include <llvm/Support/raw_ostream.h>

namespace rmlir {

Module::Module(const SharedContext& owner) : context_(owner) {
  if (!context_) throw std::invalid_argument("A module requires an MLIR context.");
  module_ = mlirModuleCreateEmpty(mlirLocationUnknownGet(context_->get()));
}

Module::Module(const SharedContext& owner, const std::string& source)
    : context_(owner) {
  if (!context_) throw std::invalid_argument("A module requires an MLIR context.");
  auto parsed = mlir::parseSourceString<mlir::ModuleOp>(source, unwrap(owner->get()));
  if (!parsed) {
    throw Failure("parse", "MLIR parse failed");
  }
  module_ = wrap(parsed.release());
}

std::unique_ptr<Module> Module::clone(Diagnostics& diagnostics) const {
  DiagnosticScope capture(context_->get(), diagnostics);
  std::unique_ptr<Module> copy(new Module(*this));
  copy->verify(context_->get());
  return copy;
}

Module::~Module() {
  mlirModuleDestroy(module_);
}

bool Module::belongs_to(MlirContext requested) const {
  return mlirContextEqual(mlirModuleGetContext(module_), requested);
}

void Module::verify(MlirContext requested) const {
  if (!belongs_to(requested)) {
    throw Failure("context", "MLIR module does not belong to the requested context.", "mismatch");
  }
  if (mlir::failed(mlir::verify(unwrap(module_)))) {
    throw Failure("verification", "MLIR failed to verify the module.");
  }
}

std::string Module::assembly() const {
  std::string text;
  llvm::raw_string_ostream stream(text);
  unwrap(module_).print(stream);
  return text;
}

} // namespace rmlir
