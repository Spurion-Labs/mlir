#include "module.h"
#include "diagnostics.h"
#include <mlir-c/BuiltinAttributes.h>
#include <mlir-c/BuiltinTypes.h>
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

namespace {
MlirType arithmetic_i32(MlirContext ctx) {
  auto arith = mlirContextGetOrLoadDialect(ctx, mlirStringRefCreateFromCString("arith"));
  if (mlirDialectIsNull(arith)) {
    throw Failure("dialect", "Register arith before creating the context.");
  }
  return mlirIntegerTypeGet(ctx, 32);
}

// All operations built here have one result. Borrow it only while the block lives.
MlirValue append_result(MlirBlock block, MlirOperationState& state) {
  auto op = mlirOperationCreate(&state);
  if (mlirOperationIsNull(op)) {
    throw Failure("native", "Could not create arithmetic operation.");
  }
  mlirBlockAppendOwnedOperation(block, op);
  return mlirOperationGetResult(op, 0);
}

MlirValue append_constant(MlirBlock block, MlirType type, int32_t value) {
  auto ctx = mlirTypeGetContext(type);
  auto name = mlirIdentifierGet(ctx, mlirStringRefCreateFromCString("value"));
  auto attr = mlirNamedAttributeGet(name, mlirIntegerAttrGet(type, value));
  auto state = mlirOperationStateGet(mlirStringRefCreateFromCString("arith.constant"),
                                     mlirLocationUnknownGet(ctx));
  mlirOperationStateAddResults(&state, 1, &type);
  mlirOperationStateAddAttributes(&state, 1, &attr);
  return append_result(block, state);
}
} // namespace

Module::Module(const SharedContext& owner, int32_t value) : Module(owner) {
  append_constant(mlirModuleGetBody(module_), arithmetic_i32(context_->get()), value);
}

Module::Module(const SharedContext& owner, int32_t lhs, int32_t rhs) : Module(owner) {
  auto type = arithmetic_i32(context_->get());
  auto block = mlirModuleGetBody(module_);
  MlirValue operands[] = {append_constant(block, type, lhs),
                          append_constant(block, type, rhs)};
  auto state = mlirOperationStateGet(mlirStringRefCreateFromCString("arith.addi"),
                                     mlirLocationUnknownGet(context_->get()));
  mlirOperationStateAddOperands(&state, 2, operands);
  mlirOperationStateAddResults(&state, 1, &type);
  append_result(block, state);
}

Module::Module(const Module& source) : context_(source.context_) {
  auto op = mlirOperationClone(mlirModuleGetOperation(source.module_));
  if (mlirOperationIsNull(op)) {
    throw Failure("native", "Could not clone MLIR module.");
  }
  // The module is a view of the same owned operation. Destroy it only once.
  module_ = mlirModuleFromOperation(op);
  if (mlirModuleIsNull(module_)) {
    mlirOperationDestroy(op);
    throw Failure("native", "Cloned operation is not a module.");
  }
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

std::string print_type(MlirType type) {
  Printer printer;
  mlirTypePrint(type, append_text, &printer);
  if (printer.failed) throw Failure("print", "Could not buffer MLIR type.");
  return std::move(printer.text);
}

// MLIR 18 exposes individual float predicates through its C API.
int float_width(MlirType type) {
  if (mlirTypeIsAF64(type)) return 64;
  if (mlirTypeIsAF32(type) || mlirTypeIsATF32(type)) return 32;
  if (mlirTypeIsAF16(type) || mlirTypeIsABF16(type)) return 16;
  if (mlirTypeIsAFloat8E5M2(type) || mlirTypeIsAFloat8E4M3FN(type) ||
      mlirTypeIsAFloat8E5M2FNUZ(type) || mlirTypeIsAFloat8E4M3FNUZ(type) ||
      mlirTypeIsAFloat8E4M3B11FNUZ(type)) return 8;
  // MLIR 18 has no C predicates for these two builtins. Compare against
  // canonical types in the same context without interpreting printed keys.
  auto ctx = mlirTypeGetContext(type);
  if (mlirTypeEqual(type, mlirTypeParseGet(ctx, mlirStringRefCreateFromCString("f80"))))
    return 80;
  if (mlirTypeEqual(type, mlirTypeParseGet(ctx, mlirStringRefCreateFromCString("f128"))))
    return 128;
  return 0;
}

// Return the borrowed element type, if any. Only copied metadata leaves Module.
MlirType describe(MlirType type, TypeInfo& row) {
  row.type = print_type(type);
  if (mlirTypeIsAShaped(type)) {
    const bool vector = mlirTypeIsAVector(type);
    if (vector) row.kind = "vector";
    else if (mlirTypeIsATensor(type)) row.kind = "tensor";
    else if (mlirTypeIsAMemRef(type) || mlirTypeIsAUnrankedMemRef(type))
      row.kind = "memref";
    if (mlirShapedTypeHasRank(type)) {
      const auto rank = mlirShapedTypeGetRank(type);
      auto& shape = row.shape.emplace(rank);
      for (int64_t i = 0; i < rank; ++i) {
        if (mlirShapedTypeIsDynamicDim(type, i) ||
            (vector && mlirVectorTypeIsDimScalable(type, i))) continue;
        const auto size = mlirShapedTypeGetDimSize(type, i);
        if (size > (int64_t{1} << 53))
          throw Failure("native", "MLIR dimension exceeds R's exact numeric range.");
        shape[i] = size;
      }
    }
    return mlirShapedTypeGetElementType(type);
  }
  if (mlirTypeIsAComplex(type)) {
    row.kind = "complex";
    return mlirComplexTypeGetElementType(type);
  }
  if (mlirTypeIsAInteger(type)) {
    row.kind = "integer";
    row.bit_width = mlirIntegerTypeGetWidth(type);
  } else if (mlirTypeIsAIndex(type)) {
    row.kind = "index";
  } else if (mlirTypeIsATuple(type)) {
    row.kind = "tuple";
  } else if (mlirTypeIsAFunction(type)) {
    row.kind = "function";
  } else if (mlirTypeIsANone(type)) {
    row.kind = "none";
  } else if (int width = float_width(type)) {
    row.kind = "float";
    row.bit_width = width;
  }
  return {nullptr};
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
    auto type = mlirValueGetType(value);
    auto [it, inserted] = indices.try_emplace(type.ptr, position(types.size()));
    if (inserted) types.push_back(print_type(type));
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
    auto type = mlirValueGetType(value);
    int parent = 0;
    while (!mlirTypeIsNull(type)) {
      auto [it, inserted] = indices.try_emplace(type.ptr, position(rows.size()));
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
