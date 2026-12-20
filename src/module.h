#ifndef RMLIR_MODULE_H
#define RMLIR_MODULE_H

#include "context.h"
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

namespace rmlir {


struct Operations {
  std::vector<std::string> names;
  std::vector<int> depths;
};

// One-based indices. Zero denotes a field that does not apply.
struct OperandUse {
  int consumer, operand, source, result, block, argument;
};

class Module {
 public:
  explicit Module(const SharedContext& owner);
  Module(const SharedContext& owner, const std::string& source);
  Module(const Module&) = delete;
  Module& operator=(const Module&) = delete;
  ~Module();

  bool belongs_to(MlirContext requested) const;
  void verify(MlirContext requested) const;
  std::string assembly() const;
  Operations operations() const;
  // Both callbacks are synchronous. Allocate once, even for zero rows.
  void visit_uses(const std::function<void(size_t)>& allocate,
                  const std::function<void(const OperandUse&)>& emit) const;

 private:
  // Keep the context alive through destruction of the module.
  SharedContext context_;
  MlirModule module_;
};

} // namespace rmlir

#endif
