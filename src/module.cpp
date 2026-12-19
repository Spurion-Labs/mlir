#include <Rcpp.h>
#include <mlir-c/IR.h>
#include <string>

namespace {
struct Module {
  MlirContext context = mlirContextCreate();
  MlirModule module = mlirModuleCreateEmpty(mlirLocationUnknownGet(context));

  Module() = default;
  Module(const Module&) = delete;
  Module& operator=(const Module&) = delete;

  ~Module() {
    // Operations in the module borrow resources from the context.
    mlirModuleDestroy(module);
    mlirContextDestroy(context);
  }

  void verify() const {
    if (!mlirOperationVerify(mlirModuleGetOperation(module))) {
      Rcpp::stop("MLIR failed to verify the empty module.");
    }
  }
};

SEXP module_tag() {
  return Rf_install("mlir::Module_v1");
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

// [[Rcpp::export]]
SEXP cpp_module_create() {
  // Register the finalizer before allocating the native owner.
  Rcpp::XPtr<Module> handle(static_cast<Module*>(nullptr), true, module_tag());
  R_SetExternalPtrAddr(handle, new Module());
  handle->verify();
  return handle;
}

// [[Rcpp::export]]
std::string cpp_module_text(SEXP handle) {
  if (TYPEOF(handle) != EXTPTRSXP || R_ExternalPtrTag(handle) != module_tag()) {
    Rcpp::stop("Invalid MLIR module handle.");
  }
  if (!R_ExternalPtrAddr(handle)) {
    Rcpp::stop("MLIR module is no longer live. Create a new module in this session.");
  }
  return assembly(*Rcpp::XPtr<Module>(handle));
}

// [[Rcpp::export]]
std::string cpp_empty_module() {
  Module owner;
  owner.verify();
  return assembly(owner);
}
