#ifndef RMLIR_DIAGNOSTICS_H
#define RMLIR_DIAGNOSTICS_H

#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace mlir { class MLIRContext; class ScopedDiagnosticHandler; }

namespace rmlir {

// MLIR owns diagnostic handles only for the duration of its callback.
struct Diagnostic {
  std::string message, severity, location;
  unsigned line = 0, column = 0;
  std::vector<Diagnostic> notes;
};

using Diagnostics = std::vector<Diagnostic>;

struct Failure : std::runtime_error {
  Failure(const char* kind, const char* message, const char* reason = "")
      : std::runtime_error(message), kind(kind), reason(reason) {}
  const char* kind;
  const char* reason;
};

// One synchronous operation. Never leave a pointer to a stack buffer on a context.
class DiagnosticScope {
 public:
  DiagnosticScope(mlir::MLIRContext* context, Diagnostics& output);
  ~DiagnosticScope();
  DiagnosticScope(const DiagnosticScope&) = delete;
  DiagnosticScope& operator=(const DiagnosticScope&) = delete;

 private:
  std::unique_ptr<mlir::ScopedDiagnosticHandler> handler_;
};

} // namespace rmlir
#endif
