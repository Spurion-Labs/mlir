#ifndef RMLIR_CONTEXT_H
#define RMLIR_CONTEXT_H

#include <mlir-c/IR.h>
#include <memory>

namespace rmlir {

// The last shared owner releases the context, including its types and attributes.
class Context {
 public:
  Context() = default;
  Context(const Context&) = delete;
  Context& operator=(const Context&) = delete;
  ~Context() { mlirContextDestroy(handle_); }

  // Borrowed for the lifetime of this context.
  MlirContext get() const { return handle_; }

 private:
  MlirContext handle_ = mlirContextCreate();
};

using SharedContext = std::shared_ptr<Context>;

} // namespace rmlir

#endif
