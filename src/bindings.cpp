#include <Rcpp.h>
#include "module.h"

namespace {
using rmlir::Context;
using rmlir::Module;
using rmlir::SharedContext;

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

SEXP module_tag() {
  return Rf_install("mlir::Module_v2");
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
  handle->verify(owner->get());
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
  return Rcpp::XPtr<Module>(handle)->assembly();
}
