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

// Assign consecutive IDs to each group of results or block arguments.
// Visiting empty groups preserves operation and block numbering.
struct Group {
  int source, block, offset, size;
};

template <typename Results, typename Arguments>
int walk_groups(MlirOperation root, Results results, Arguments arguments) {
  int total = 0, source = 0;
  auto group = [&](int block, intptr_t size) {
    if (size < 0 || size > INT_MAX - total) {
      throw Failure("native", "SSA value count exceeds R integer range.");
    }
    Group range{source, block, total, static_cast<int>(size)};
    total += range.size;
    return range;
  };
  walk(root, [&](MlirOperation op, int) {
    source = position(source);
    results(op, group(0, mlirOperationGetNumResults(op)));
  }, [&](MlirBlock block, size_t index) {
    arguments(block, group(position(index), mlirBlockGetNumArguments(block)));
  });
  return total;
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
  auto skip = [](auto, Group) {};
  allocate(walk_groups(root, skip, skip));

  // Types are shared within the context. Print each distinct type once.
  std::unordered_map<const void*, int> indices;
  std::vector<std::string> types;
  auto define = [&](MlirValue value, Group group, int slot) {
    auto type = mlirValueGetType(value);
    auto [it, inserted] = indices.try_emplace(type.ptr, position(types.size()));
    if (inserted) {
      Printer printer;
      mlirTypePrint(type, append_text, &printer);
      if (printer.failed) throw Failure("print", "Could not buffer MLIR type.");
      types.push_back(std::move(printer.text));
    }
    emit({group.offset + slot, group.source, group.block ? 0 : slot,
          group.block, group.block ? slot : 0, it->second});
  };
  walk_groups(root, [&](MlirOperation op, Group group) {
    for (int i = 0; i < group.size; ++i) {
      define(mlirOperationGetResult(op, i), group, i + 1);
    }
  }, [&](MlirBlock block, Group group) {
    for (int i = 0; i < group.size; ++i) {
      define(mlirBlockGetArgument(block, i), group, i + 1);
    }
  });
  return types;
}

void Module::visit_uses(const std::function<void(size_t)>& allocate,
                        const std::function<void(const OperandUse&)>& emit) const {
  size_t count = 0;
  // Index the entire module first. Block order need not be dominance order.
  std::vector<MlirOperation> ordered;
  struct Results { int source, offset; };
  std::unordered_map<const void*, Results> rows;
  std::unordered_map<const void*, Group> blocks;
  walk_groups(mlirModuleGetOperation(module_), [&](MlirOperation op, Group group) {
    const auto n = static_cast<size_t>(mlirOperationGetNumOperands(op));
    if (n > INT_MAX || n > std::numeric_limits<size_t>::max() - count) {
      throw Failure("native", "Operand count exceeds supported range.");
    }
    count += n;
    // Unused definitions still consume IDs but need no lookup entry.
    for (int i = 0; i < group.size; ++i) {
      auto result = mlirOperationGetResult(op, i);
      if (!mlirOpOperandIsNull(mlirValueGetFirstUse(result))) {
        rows.emplace(op.ptr, Results{group.source, group.offset});
        break;
      }
    }
    ordered.push_back(op);
  }, [&](MlirBlock block, Group group) {
    blocks.emplace(block.ptr, group);
  });

  allocate(count);
  for (size_t row = 0; row < ordered.size(); ++row) {
    auto op = ordered[row];
    const auto n = mlirOperationGetNumOperands(op);
    for (intptr_t i = 0; i < n; ++i) {
      auto value = mlirOperationGetOperand(op, i);
      OperandUse use{position(row), position(i), 0, 0, 0, 0, 0};
      if (mlirValueIsAOpResult(value)) {
        const auto& group = rows.at(mlirOpResultGetOwner(value).ptr);
        use.source = group.source;
        use.result = position(mlirOpResultGetResultNumber(value));
        use.value_id = group.offset + use.result;
      } else {
        const auto& group = blocks.at(mlirBlockArgumentGetOwner(value).ptr);
        use.source = group.source;
        use.block = group.block;
        use.argument = position(mlirBlockArgumentGetArgNumber(value));
        use.value_id = group.offset + use.argument;
      }
      emit(use);
    }
  }
}

} // namespace rmlir
