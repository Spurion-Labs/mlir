#ifndef RMLIR_REGISTRY_H
#define RMLIR_REGISTRY_H

#include <mlir-c/Dialect/Arith.h>
#include <mlir-c/Dialect/Func.h>
#include <mlir-c/IR.h>
#include <string>
#include <vector>

namespace rmlir {

class Registry {
 public:
  Registry() = default;
  Registry(const Registry&) = delete;
  Registry& operator=(const Registry&) = delete;
  ~Registry() { mlirDialectRegistryDestroy(handle_); }

  // Resolve the entire batch before making any changes.
  std::vector<std::string> insert(const std::vector<std::string>& names) {
    std::vector<MlirDialectHandle> pending;
    std::vector<std::string> unknown;
    for (const auto& name : names) {
      if (name == "arith") {
        pending.push_back(mlirGetDialectHandle__arith__());
      } else if (name == "func") {
        pending.push_back(mlirGetDialectHandle__func__());
      } else {
        unknown.push_back(name);
      }
    }
    if (unknown.empty()) {
      for (auto dialect : pending) mlirDialectHandleInsertDialect(dialect, handle_);
    }
    return unknown;
  }

  // MLIR copies registrations. No registry pointer escapes this call.
  void append_to(MlirContext context) const {
    mlirContextAppendDialectRegistry(context, handle_);
  }

 private:
  MlirDialectRegistry handle_ = mlirDialectRegistryCreate();
};

} // namespace rmlir

#endif
