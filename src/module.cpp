#include "module.h"
#include "diagnostics.h"
#include <algorithm>
#include <climits>
#include <limits>
#include <unordered_map>
#include <utility>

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

namespace {
template <typename Visit, typename VisitBlock>
void walk(MlirOperation root, Visit visit, VisitBlock visit_block) {
  // Visitors borrow handles for the duration of module inspection.
  struct Entry {
    MlirOperation op;
    int depth;
  };
  std::vector<Entry> pending{{root, 0}};
  while (!pending.empty()) {
    const auto [op, depth] = pending.back();
    pending.pop_back();
    visit(op, depth);
    size_t block_index = 0;

    const auto start = pending.size();
    for (intptr_t i = 0; i < mlirOperationGetNumRegions(op); ++i) {
      auto region = mlirOperationGetRegion(op, i);
      for (auto block = mlirRegionGetFirstBlock(region); !mlirBlockIsNull(block);
           block = mlirBlockGetNextInRegion(block)) {
        visit_block(block, block_index++);
        for (auto child = mlirBlockGetFirstOperation(block);
             !mlirOperationIsNull(child); child = mlirOperationGetNextInBlock(child)) {
          pending.push_back({child, depth + 1});
        }
      }
    }
    // Pop the first child next, leaving earlier siblings' order intact.
    std::reverse(pending.begin() + start, pending.end());
  }
}

int position(size_t index) {
  if (index >= INT_MAX) throw Failure("native", "SSA index exceeds R integer range.");
  return static_cast<int>(index + 1);
}
} // namespace

Operations Module::operations() const {
  Operations result;
  walk(mlirModuleGetOperation(module_), [&](MlirOperation op, int depth) {
    auto name = mlirIdentifierStr(mlirOperationGetName(op));
    result.names.emplace_back(name.data, name.length);
    result.depths.push_back(depth);
  }, [](MlirBlock, size_t) {});
  return result;
}

std::vector<std::string> Module::visit_values(
    const std::function<void(size_t)>& allocate,
    const std::function<void(const Definition&)>& emit) const {
  auto root = mlirModuleGetOperation(module_);
  size_t definitions = 0;
  auto count = [&](intptr_t n) {
    if (n < 0 || n > INT_MAX || static_cast<size_t>(n) >
        std::numeric_limits<size_t>::max() - definitions) {
      throw Failure("native", "SSA definition count exceeds supported range.");
    }
    definitions += static_cast<size_t>(n);
  };
  walk(root, [&](MlirOperation op, int) { count(mlirOperationGetNumResults(op)); },
             [&](MlirBlock block, size_t) { count(mlirBlockGetNumArguments(block)); });
  allocate(definitions);

  // Types are shared within the context. Print each distinct type once.
  std::unordered_map<const void*, int> indices;
  std::vector<std::string> types;
  int source = 0;
  auto define = [&](MlirValue value, int result, int block, int argument) {
    auto type = mlirValueGetType(value);
    auto [it, inserted] = indices.try_emplace(type.ptr, position(types.size()));
    if (inserted) {
      Printer printer;
      mlirTypePrint(type, append_text, &printer);
      if (printer.failed) throw Failure("print", "Could not buffer MLIR type.");
      types.push_back(std::move(printer.text));
    }
    emit({source, result, block, argument, it->second});
  };
  // walk visits an operation and its blocks before descending into children.
  walk(root, [&](MlirOperation op, int) {
    source = position(source);
    const auto n = mlirOperationGetNumResults(op);
    for (intptr_t i = 0; i < n; ++i) {
      define(mlirOperationGetResult(op, i), position(i), 0, 0);
    }
  }, [&](MlirBlock block, size_t index) {
    const auto n = mlirBlockGetNumArguments(block);
    for (intptr_t i = 0; i < n; ++i) {
      define(mlirBlockGetArgument(block, i), 0, position(index), position(i));
    }
  });
  return types;
}

void Module::visit_uses(const std::function<void(size_t)>& allocate,
                        const std::function<void(const OperandUse&)>& emit) const {
  size_t count = 0;
  // Index the entire module first. Block order need not be dominance order.
  std::vector<MlirOperation> ordered;
  std::unordered_map<const void*, int> rows, blocks;
  walk(mlirModuleGetOperation(module_), [&](MlirOperation op, int) {
    const auto n = static_cast<size_t>(mlirOperationGetNumOperands(op));
    if (n > INT_MAX || n > std::numeric_limits<size_t>::max() - count) {
      throw Failure("native", "Operand count exceeds supported range.");
    }
    count += n;
    rows.emplace(op.ptr, position(ordered.size()));
    ordered.push_back(op);
  }, [&](MlirBlock block, size_t index) {
    blocks.emplace(block.ptr, position(index));
  });

  allocate(count);
  for (size_t row = 0; row < ordered.size(); ++row) {
    auto op = ordered[row];
    const auto n = mlirOperationGetNumOperands(op);
    for (intptr_t i = 0; i < n; ++i) {
      auto value = mlirOperationGetOperand(op, i);
      OperandUse use{position(row), position(i), 0, 0, 0, 0};
      if (mlirValueIsAOpResult(value)) {
        use.source = rows.at(mlirOpResultGetOwner(value).ptr);
        use.result = position(mlirOpResultGetResultNumber(value));
      } else {
        auto block = mlirBlockArgumentGetOwner(value);
        use.source = rows.at(mlirBlockGetParentOperation(block).ptr);
        use.block = blocks.at(block.ptr);
        use.argument = position(mlirBlockArgumentGetArgNumber(value));
      }
      emit(use);
    }
  }
}

} // namespace rmlir
