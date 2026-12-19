#include "module.h"
#include "diagnostics.h"
#include <algorithm>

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

Module::Module(const SharedContext& owner, const std::string& source)
    : context_(owner) {
  if (!context_) throw std::invalid_argument("A module requires an MLIR context.");
  module_ = mlirModuleCreateParse(
      context_->get(), mlirStringRefCreate(source.c_str(), source.size()));
  if (mlirModuleIsNull(module_)) {
    throw Failure("parse", "MLIR parse failed");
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
    throw Failure("context", "MLIR module does not belong to the requested context.", "mismatch");
  }
  if (!mlirOperationVerify(mlirModuleGetOperation(module_))) {
    throw Failure("verification", "MLIR failed to verify the module.");
  }
}

std::string Module::assembly() const {
  Printer printer;
  // The operation is borrowed from the module for this synchronous call.
  mlirOperationPrint(mlirModuleGetOperation(module_), append_text, &printer);
  if (printer.failed) throw Failure("print", "Could not buffer MLIR assembly.");
  return printer.text;
}

Operations Module::operations() const {
  // All handles are borrowed from this module. Only copied values escape.
  struct Entry {
    MlirOperation op;
    int depth;
  };
  std::vector<Entry> pending{{mlirModuleGetOperation(module_), 0}};
  Operations result;
  while (!pending.empty()) {
    const auto [op, depth] = pending.back();
    pending.pop_back();
    auto name = mlirIdentifierStr(mlirOperationGetName(op));
    result.names.emplace_back(name.data, name.length);
    result.depths.push_back(depth);

    const auto start = pending.size();
    for (intptr_t i = 0; i < mlirOperationGetNumRegions(op); ++i) {
      auto region = mlirOperationGetRegion(op, i);
      for (auto block = mlirRegionGetFirstBlock(region); !mlirBlockIsNull(block);
           block = mlirBlockGetNextInRegion(block)) {
        for (auto child = mlirBlockGetFirstOperation(block);
             !mlirOperationIsNull(child); child = mlirOperationGetNextInBlock(child)) {
          pending.push_back({child, depth + 1});
        }
      }
    }
    // Pop the first child next, leaving earlier siblings' order intact.
    std::reverse(pending.begin() + start, pending.end());
  }
  return result;
}

} // namespace rmlir
