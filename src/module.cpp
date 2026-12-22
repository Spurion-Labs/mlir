#include "module.h"
#include <mlir/IR/BuiltinOps.h>
#include <mlir/IR/MLIRContext.h>
#include <mlir/IR/Verifier.h>
#include <mlir/Parser/Parser.h>
#include <llvm/Support/raw_ostream.h>

namespace rmlir {

Context::Context() : handle_(std::make_unique<mlir::MLIRContext>()) {}
Context::~Context() = default;

void Module::Destroy::operator()(mlir::Operation* op) const noexcept {
  op->destroy();
}

mlir::ModuleOp Module::root() const {
  return llvm::cast<mlir::ModuleOp>(module_.get());
}

Module::Module(const SharedContext& owner) : context_(owner) {
  if (!context_) throw std::invalid_argument("A module requires an MLIR context.");
  module_.reset(mlir::ModuleOp::create(mlir::UnknownLoc::get(context_->get())).getOperation());
}

Module::Module(const SharedContext& owner, const std::string& source)
    : context_(owner) {
  if (!context_) throw std::invalid_argument("A module requires an MLIR context.");
  auto parsed = mlir::parseSourceString<mlir::ModuleOp>(source, owner->get());
  if (!parsed) {
    throw Failure("parse", "MLIR parse failed");
  }
  module_.reset(parsed.release().getOperation());
}

std::unique_ptr<Module> Module::clone(Diagnostics& diagnostics) const {
  DiagnosticScope capture(context_->get(), diagnostics);
  std::unique_ptr<Module> copy(new Module(*this));
  copy->verify(context_->get());
  return copy;
}

Module::~Module() = default;

bool Module::belongs_to(mlir::MLIRContext* requested) const {
  return module_->getContext() == requested;
}

void Module::verify(mlir::MLIRContext* requested) const {
  if (!belongs_to(requested)) {
    throw Failure("context", "MLIR module does not belong to the requested context.", "mismatch");
  }
  if (mlir::failed(mlir::verify(module_.get()))) {
    throw Failure("verification", "MLIR failed to verify the module.");
  }
}

std::string Module::assembly() const {
  std::string text;
  llvm::raw_string_ostream stream(text);
  module_->print(stream);
  return text;
}

} // namespace rmlir
