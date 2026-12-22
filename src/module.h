#ifndef RMLIR_MODULE_H
#define RMLIR_MODULE_H

#include "context.h"
#include "diagnostics.h"
#include <cstdint>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace mlir { class Operation; class ModuleOp; }

namespace rmlir {


struct Operations {
  std::vector<std::string> names;
  std::vector<int> depths;
};

// One-based indices. Zero denotes a field that does not apply.
struct OperandUse {
  int consumer, operand, source, result, block, argument;
};

struct Definition {
  int source, result, block, argument, type_index;
};

struct Attribute {
  int operation;
  std::string name, value;
};

struct TypeInfo {
  std::string type;
  const char* kind = "other";
  int bit_width = 0;
  // A missing shape has no known rank. A missing dimension is dynamic.
  std::optional<std::vector<std::optional<int64_t>>> shape;
  int element = 0;
};

class Module {
 public:
  explicit Module(const SharedContext& owner);
  Module(const SharedContext& owner, int32_t value);
  Module(const SharedContext& owner, int32_t lhs, int32_t rhs);
  Module(const SharedContext& owner, const std::string& source);
  Module& operator=(const Module&) = delete;
  ~Module();

  std::unique_ptr<Module> clone(Diagnostics& diagnostics) const;
  bool belongs_to(mlir::MLIRContext* requested) const;
  void verify(mlir::MLIRContext* requested) const;
  std::string assembly() const;
  Operations operations() const;
  std::vector<Attribute> attributes() const;
  std::vector<TypeInfo> types() const;
  // Type indices refer to the returned dictionary of printed types.
  std::vector<std::string> visit_values(
      const std::function<void(size_t)>& allocate,
      const std::function<void(const Definition&)>& emit) const;
  // Both callbacks are synchronous. Allocate once, even for zero rows.
  void visit_uses(const std::function<void(size_t)>& allocate,
                  const std::function<void(const OperandUse&)>& emit) const;

 private:
  // Only the standalone native test mutates a clone directly.
  friend void check_clone_independence();
  explicit Module(const Module& source);

  // Keep the context alive through destruction of the module.
  SharedContext context_;
  struct Destroy { void operator()(mlir::Operation* op) const noexcept; };
  std::unique_ptr<mlir::Operation, Destroy> module_;
  mlir::ModuleOp root() const;
};

} // namespace rmlir

#endif
