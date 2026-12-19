#include <Rcpp.h>
#include <mlir-c/IR.h>
#include <memory>
#include <string>

namespace {
struct Context {
  MlirContext handle = mlirContextCreate();

  Context() = default;
  Context(const Context&) = delete;
  Context& operator=(const Context&) = delete;
  ~Context() { mlirContextDestroy(handle); }
};

using SharedContext = std::shared_ptr<Context>;

SEXP context_tag() {
  return Rf_install("mlir::Context_v1");
}

SharedContext resolve_context(SEXP handle) {
  if (Rf_isNull(handle)) return std::make_shared<Context>();
  if (TYPEOF(handle) != EXTPTRSXP || R_ExternalPtrTag(handle) != context_tag()) {
    Rcpp::stop("Invalid MLIR context. Supply an mlir_context or NULL.");
  }
  if (!R_ExternalPtrAddr(handle)) {
    Rcpp::stop("MLIR context is no longer live. Create a new context in this session.");
  }
  return *Rcpp::XPtr<SharedContext>(handle);
}

struct Module {
  SharedContext context;
  MlirModule module;

  explicit Module(const SharedContext& owner)
      : context(owner),
        module(mlirModuleCreateEmpty(mlirLocationUnknownGet(context->handle))) {}

  Module(const Module&) = delete;
  Module& operator=(const Module&) = delete;

  ~Module() {
    // The shared context is released after the destructor body runs.
    mlirModuleDestroy(module);
  }

  void verify(MlirContext requested) const {
    // A valid empty module can still belong to the wrong context.
    if (!mlirContextEqual(mlirModuleGetContext(module), requested)) {
      Rcpp::stop("MLIR module does not belong to the requested context.");
    }
    if (!mlirOperationVerify(mlirModuleGetOperation(module))) {
      Rcpp::stop("MLIR failed to verify the empty module.");
    }
  }
};

SEXP module_tag() {
  return Rf_install("mlir::Module_v2");
}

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

std::string assembly(const Module& owner) {
  Printer printer;
  mlirOperationPrint(mlirModuleGetOperation(owner.module), append_text, &printer);
  if (printer.failed) Rcpp::stop("Could not buffer MLIR assembly.");
  return printer.text;
}
} // namespace

// [[Rcpp::export(rng = false)]]
SEXP cpp_context_create() {
  Rcpp::XPtr<SharedContext> handle(static_cast<SharedContext*>(nullptr),
                                  true, context_tag());
  R_SetExternalPtrAddr(handle, new SharedContext(std::make_shared<Context>()));
  return handle;
}

// [[Rcpp::export(rng = false)]]
SEXP cpp_module_create(SEXP context) {
  // Register the finalizer before allocating the native owner.
  Rcpp::XPtr<Module> handle(static_cast<Module*>(nullptr), true, module_tag());
  const auto owner = resolve_context(context);
  R_SetExternalPtrAddr(handle, new Module(owner));
  handle->verify(owner->handle);
  return handle;
}

// [[Rcpp::export(rng = false)]]
std::string cpp_module_text(SEXP handle) {
  if (TYPEOF(handle) != EXTPTRSXP || R_ExternalPtrTag(handle) != module_tag()) {
    Rcpp::stop("Invalid MLIR module handle.");
  }
  if (!R_ExternalPtrAddr(handle)) {
    Rcpp::stop("MLIR module is no longer live. Create a new module in this session.");
  }
  return assembly(*Rcpp::XPtr<Module>(handle));
}
