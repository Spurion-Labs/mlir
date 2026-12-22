#include "module.h"
#include "diagnostics.h"
#include <mlir/CAPI/IR.h>
#include <mlir/IR/Verifier.h>
#include <mlir/Parser/Parser.h>
#include <llvm/Support/raw_ostream.h>
#include <mlir/IR/BuiltinTypes.h>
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

template <typename Define>
void walk_definitions(MlirOperation root, Define define) {
  int source = 0;
  // walk visits an operation and its blocks before descending into children.
  walk(root, [&](MlirOperation op, int) {
    source = position(source);
    const auto n = mlirOperationGetNumResults(op);
    for (intptr_t i = 0; i < n; ++i) {
      define(source, mlirOperationGetResult(op, i), position(i), 0, 0);
    }
  }, [&](MlirBlock block, size_t index) {
    const auto n = mlirBlockGetNumArguments(block);
    for (intptr_t i = 0; i < n; ++i) {
      define(source, mlirBlockGetArgument(block, i), 0, position(index), position(i));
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
  walk(mlirModuleGetOperation(module_), [&](MlirOperation op, int depth) {
    auto name = mlirIdentifierStr(mlirOperationGetName(op));
    result.names.emplace_back(name.data, name.length);
    result.depths.push_back(depth);
  }, [](MlirBlock, size_t) {});
  return result;
}

std::vector<Attribute> Module::attributes() const {
  std::vector<Attribute> rows;
  int operation = 0;
  walk(mlirModuleGetOperation(module_), [&](MlirOperation op, int) {
    operation = position(operation);
    // MLIR 18 has no separate C API to enumerate inherent attributes.
    // The combined list also includes user-supplied discardable attributes.
    const auto count = mlirOperationGetNumAttributes(op);
    for (intptr_t i = 0; i < count; ++i) {
      auto attr = mlirOperationGetAttribute(op, i);
      auto name = mlirIdentifierStr(attr.name);
      Printer printer;
      mlirAttributePrint(attr.attribute, append_text, &printer);
      if (printer.failed) throw Failure("print", "Could not buffer MLIR attribute.");
      rows.push_back({operation, std::string(name.data, name.length),
                      std::move(printer.text)});
    }
  }, [](MlirBlock, size_t) {});
  return rows;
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
  auto define = [&](int source, MlirValue value, int result, int block, int argument) {
    auto type = unwrap(value).getType();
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
  walk_definitions(mlirModuleGetOperation(module_), [&](int, MlirValue value, int, int, int) {
    auto type = unwrap(value).getType();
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
