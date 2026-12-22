#ifndef RMLIR_CONTEXT_H
#define RMLIR_CONTEXT_H

#include <memory>

namespace mlir { class MLIRContext; }

namespace rmlir {

// The last shared owner releases the context, including its types and attributes.
class Context {
 public:
  Context();
  Context(const Context&) = delete;
  Context& operator=(const Context&) = delete;
  ~Context();

  // Borrowed for the lifetime of this context.
  mlir::MLIRContext* get() const { return handle_.get(); }

 private:
  std::unique_ptr<mlir::MLIRContext> handle_;
};

using SharedContext = std::shared_ptr<Context>;

} // namespace rmlir

#endif
