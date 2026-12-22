#include "module.h"
#include <mlir/CAPI/IR.h>
#include <mlir/IR/BuiltinTypes.h>
#include <llvm/Support/raw_ostream.h>
#include <algorithm>
#include <climits>
#include <limits>
#include <unordered_map>

namespace rmlir {
namespace {
template <typename Visit, typename VisitBlock>
void walk(mlir::Operation* root, Visit visit, VisitBlock visit_block) {
  // Visitors borrow handles for the duration of module inspection.
  struct Entry {
    mlir::Operation* op;
    int depth;
  };
  std::vector<Entry> pending{{root, 0}};
  while (!pending.empty()) {
    const auto [op, depth] = pending.back();
    pending.pop_back();
    visit(op, depth);
    size_t block_index = 0;

    const auto start = pending.size();
    for (auto& region : op->getRegions()) {
      for (auto& block : region) {
        visit_block(&block, block_index++);
        for (auto& child : block) pending.push_back({&child, depth + 1});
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

template <typename Define>
void walk_definitions(mlir::Operation* root, Define define) {
  int source = 0;
  // walk visits an operation and its blocks before descending into children.
  walk(root, [&](mlir::Operation* op, int) {
    source = position(source);
    const auto n = op->getNumResults();
    for (unsigned i = 0; i < n; ++i) {
      define(source, op->getResult(i), position(i), 0, 0);
    }
  }, [&](mlir::Block* block, size_t index) {
    const auto n = block->getNumArguments();
    for (unsigned i = 0; i < n; ++i) {
      define(source, block->getArgument(i), 0, position(index), position(i));
    }
  });
}

template <typename T>
std::string printed(T value) {
  std::string text;
  llvm::raw_string_ostream stream(text);
  value.print(stream);
  return text;
}

// Only copied metadata leaves the module. Element types borrow the context.
mlir::Type describe(mlir::Type type, TypeInfo& row) {
  row.type = printed(type);
  if (auto shaped = llvm::dyn_cast<mlir::ShapedType>(type)) {
    auto vector = llvm::dyn_cast<mlir::VectorType>(type);
    if (vector) row.kind = "vector";
    else if (llvm::isa<mlir::TensorType>(type)) row.kind = "tensor";
    else if (llvm::isa<mlir::BaseMemRefType>(type)) row.kind = "memref";
    if (shaped.hasRank()) {
      auto& shape = row.shape.emplace(shaped.getRank());
      for (int64_t i = 0; i < shaped.getRank(); ++i) {
        if (shaped.isDynamicDim(i) || (vector && vector.getScalableDims()[i])) continue;
        const auto size = shaped.getDimSize(i);
        if (size > (int64_t{1} << 53))
          throw Failure("native", "MLIR dimension exceeds R's exact numeric range.");
        shape[i] = size;
      }
    }
    return shaped.getElementType();
  }
  if (auto complex = llvm::dyn_cast<mlir::ComplexType>(type)) {
    row.kind = "complex";
    return complex.getElementType();
  }
  if (auto integer = llvm::dyn_cast<mlir::IntegerType>(type)) {
    row.kind = "integer";
    row.bit_width = integer.getWidth();
  } else if (auto floating = llvm::dyn_cast<mlir::FloatType>(type)) {
    row.kind = "float";
    row.bit_width = floating.getWidth();
  } else if (llvm::isa<mlir::IndexType>(type)) {
    row.kind = "index";
  } else if (llvm::isa<mlir::TupleType>(type)) {
    row.kind = "tuple";
  } else if (llvm::isa<mlir::FunctionType>(type)) {
    row.kind = "function";
  } else if (llvm::isa<mlir::NoneType>(type)) {
    row.kind = "none";
  }
  return {};
}
} // namespace

Operations Module::operations() const {
  Operations result;
  walk(unwrap(module_).getOperation(), [&](mlir::Operation* op, int depth) {
    result.names.push_back(op->getName().getStringRef().str());
    result.depths.push_back(depth);
  }, [](mlir::Block*, size_t) {});
  return result;
}

std::vector<Attribute> Module::attributes() const {
  std::vector<Attribute> rows;
  int operation = 0;
  walk(unwrap(module_).getOperation(), [&](mlir::Operation* op, int) {
    operation = position(operation);
    // Include both inherent and discardable attributes.
    for (auto attr : op->getAttrs()) {
      rows.push_back({operation, attr.getName().str(), printed(attr.getValue())});
    }
  }, [](mlir::Block*, size_t) {});
  return rows;
}

std::vector<std::string> Module::visit_values(
    const std::function<void(size_t)>& allocate,
    const std::function<void(const Definition&)>& emit) const {
  auto root = unwrap(module_).getOperation();
  size_t definitions = 0;
  auto count = [&](intptr_t n) {
    if (n < 0 || n > INT_MAX || static_cast<size_t>(n) >
        std::numeric_limits<size_t>::max() - definitions) {
      throw Failure("native", "SSA definition count exceeds supported range.");
    }
    definitions += static_cast<size_t>(n);
  };
  walk(root, [&](mlir::Operation* op, int) { count(op->getNumResults()); },
             [&](mlir::Block* block, size_t) { count(block->getNumArguments()); });
  allocate(definitions);

  // Types are shared within the context. Print each distinct type once.
  std::unordered_map<const void*, int> indices;
  std::vector<std::string> types;
  auto define = [&](int source, mlir::Value value, int result, int block, int argument) {
    auto type = value.getType();
    auto [it, inserted] = indices.try_emplace(type.getAsOpaquePointer(), position(types.size()));
    if (inserted) types.push_back(printed(type));
    emit({source, result, block, argument, it->second});
  };
  walk_definitions(root, define);
  return types;
}

std::vector<TypeInfo> Module::types() const {
  std::vector<TypeInfo> rows;
  std::unordered_map<const void*, int> indices;
  // Follow each element chain iteratively, stopping at an existing row.
  walk_definitions(unwrap(module_).getOperation(), [&](int, mlir::Value value, int, int, int) {
    auto type = value.getType();
    int parent = 0;
    while (type) {
      auto [it, inserted] = indices.try_emplace(type.getAsOpaquePointer(), position(rows.size()));
      if (parent) rows[parent - 1].element = it->second;
      if (!inserted) break;
      parent = it->second;
      type = describe(type, rows.emplace_back());
    }
  });
  return rows;
}

void Module::visit_uses(const std::function<void(size_t)>& allocate,
                        const std::function<void(const OperandUse&)>& emit) const {
  size_t count = 0;
  // Index the entire module first. Block order need not be dominance order.
  std::vector<mlir::Operation*> ordered;
  std::unordered_map<const void*, int> rows, blocks;
  walk(unwrap(module_).getOperation(), [&](mlir::Operation* op, int) {
    const auto n = static_cast<size_t>(op->getNumOperands());
    if (n > INT_MAX || n > std::numeric_limits<size_t>::max() - count) {
      throw Failure("native", "Operand count exceeds supported range.");
    }
    count += n;
    rows.emplace(op, position(ordered.size()));
    ordered.push_back(op);
  }, [&](mlir::Block* block, size_t index) {
    blocks.emplace(block, position(index));
  });

  allocate(count);
  for (size_t row = 0; row < ordered.size(); ++row) {
    auto op = ordered[row];
    const auto n = op->getNumOperands();
    for (unsigned i = 0; i < n; ++i) {
      auto value = op->getOperand(i);
      OperandUse use{position(row), position(i), 0, 0, 0, 0};
      if (auto result = llvm::dyn_cast<mlir::OpResult>(value)) {
        use.source = rows.at(result.getOwner());
        use.result = position(result.getResultNumber());
      } else {
        auto argument = llvm::cast<mlir::BlockArgument>(value);
        auto* block = argument.getOwner();
        use.source = rows.at(block->getParentOp());
        use.block = blocks.at(block);
        use.argument = position(argument.getArgNumber());
      }
      emit(use);
    }
  }
}

} // namespace rmlir
