#include "module.h"
#include <mlir/CAPI/IR.h>
#include <mlir/Dialect/Arith/IR/Arith.h>
#include <mlir/IR/Builders.h>

namespace rmlir {
namespace {
// Keep registration explicit. Loading by type would bypass the user's registry.
mlir::OpBuilder arithmetic_builder(mlir::ModuleOp module) {
  if (!module.getContext()->getOrLoadDialect("arith")) {
    throw Failure("dialect", "Register arith before creating the context.");
  }
  return mlir::OpBuilder::atBlockEnd(module.getBody());
}

mlir::Value constant(mlir::OpBuilder& builder, int32_t value) {
  return builder.create<mlir::arith::ConstantIntOp>(builder.getUnknownLoc(), value, 32);
}
} // namespace

Module::Module(const SharedContext& owner, int32_t value) : Module(owner) {
  auto builder = arithmetic_builder(unwrap(module_));
  constant(builder, value);
}

Module::Module(const SharedContext& owner, int32_t lhs, int32_t rhs) : Module(owner) {
  auto builder = arithmetic_builder(unwrap(module_));
  auto left = constant(builder, lhs);
  auto right = constant(builder, rhs);
  builder.create<mlir::arith::AddIOp>(builder.getUnknownLoc(), left, right);
}

// The wrapped clone belongs to this Module. Both modules retain the context.
Module::Module(const Module& source)
    : context_(source.context_), module_(wrap(unwrap(source.module_).clone())) {}

} // namespace rmlir
