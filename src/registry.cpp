#include "registry.h"
#include <mlir/CAPI/IR.h>
#include <mlir/Dialect/Arith/IR/Arith.h>
#include <mlir/Dialect/Func/IR/FuncOps.h>
#include <mlir/IR/DialectRegistry.h>

namespace rmlir {

Registry::Registry() : registry_(std::make_unique<mlir::DialectRegistry>()) {}
Registry::~Registry() = default;

std::vector<std::string> Registry::insert(const std::vector<std::string>& names) {
  // Stage the entire batch so an unknown name leaves the registry unchanged.
  mlir::DialectRegistry pending;
  std::vector<std::string> unknown;
  for (const auto& name : names) {
    if (name == "arith") pending.insert<mlir::arith::ArithDialect>();
    else if (name == "func") pending.insert<mlir::func::FuncDialect>();
    else unknown.push_back(name);
  }
  if (unknown.empty()) pending.appendTo(*registry_);
  return unknown;
}

void Registry::append_to(MlirContext context) const {
  unwrap(context)->appendDialectRegistry(*registry_);
}

} // namespace rmlir
